// SPDX-License-Identifier: MIT
#include "midiexport.h"

#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace midi {
namespace {

constexpr int kDivision = 480;

void appendU16(QByteArray &out, uint16_t value)
{
    out.append(static_cast<char>((value >> 8) & 0xff));
    out.append(static_cast<char>(value & 0xff));
}

void appendU32(QByteArray &out, uint32_t value)
{
    out.append(static_cast<char>((value >> 24) & 0xff));
    out.append(static_cast<char>((value >> 16) & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
    out.append(static_cast<char>(value & 0xff));
}

void appendVarLen(QByteArray &out, uint32_t value)
{
    uint32_t buffer = value & 0x7f;
    while ((value >>= 7) != 0) {
        buffer <<= 8;
        buffer |= ((value & 0x7f) | 0x80);
    }
    for (;;) {
        out.append(static_cast<char>(buffer & 0xff));
        if (buffer & 0x80)
            buffer >>= 8;
        else
            break;
    }
}

} // namespace

QByteArray encode(const eop::Song &song)
{
    const uint32_t tempo = song.header.tempo > 0 ? song.header.tempo : 120;
    const uint32_t numerator = song.header.numerator > 0 ? song.header.numerator : 4;
    const uint32_t denominator = song.header.denominator > 0 ? song.header.denominator : 4;

    QByteArray track;
    // Tempo meta event.
    const uint32_t microsecondsPerQuarter = static_cast<uint32_t>(
        60000000.0 / static_cast<double>(tempo));
    track.append('\xFF');
    track.append('\x51');
    track.append('\x03');
    track.append(static_cast<char>((microsecondsPerQuarter >> 16) & 0xff));
    track.append(static_cast<char>((microsecondsPerQuarter >> 8) & 0xff));
    track.append(static_cast<char>(microsecondsPerQuarter & 0xff));

    // Time signature meta event.
    uint32_t denominatorPower = 0;
    while ((1u << denominatorPower) < denominator && denominatorPower < 8)
        ++denominatorPower;
    track.append('\xFF');
    track.append('\x58');
    track.append('\x04');
    track.append(static_cast<char>(numerator & 0xff));
    track.append(static_cast<char>(denominatorPower & 0xff));
    track.append('\x18');
    track.append('\x08');

    // Note events. The EOP event list is already sorted by timestamp.
    double previousMs = 0.0;
    const double ticksPerMs = static_cast<double>(kDivision) * tempo / 60000.0;
    for (const auto &event : song.events) {
        const double deltaMs = std::max(0.0, event.timeMs - previousMs);
        previousMs = event.timeMs;
        const uint32_t delta = static_cast<uint32_t>(
            std::llround(deltaMs * ticksPerMs));
        appendVarLen(track, delta);

        const uint8_t status = static_cast<uint8_t>(
            (event.isNoteOn() ? 0x90 : 0x80) | (event.channel & 0x0f));
        track.append(static_cast<char>(status));
        track.append(static_cast<char>(event.note & 0x7f));
        const uint8_t velocity = event.isNoteOn()
                                     ? static_cast<uint8_t>(std::clamp<int>(event.velocity, 1, 127))
                                     : 0;
        track.append(static_cast<char>(velocity));
    }

    // End of track.
    appendVarLen(track, 0);
    track.append('\xFF');
    track.append('\x2F');
    track.append('\x00');

    QByteArray out;
    out.append("MThd", 4);
    appendU32(out, 6);
    appendU16(out, 0); // format 0
    appendU16(out, 1); // one track
    appendU16(out, kDivision);
    out.append("MTrk", 4);
    appendU32(out, static_cast<uint32_t>(track.size()));
    out.append(track);
    return out;
}

bool writeFile(const QString &path, const eop::Song &song, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = encode(song);
    if (file.write(data) != data.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace midi
