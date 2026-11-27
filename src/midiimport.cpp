// SPDX-License-Identifier: MIT
#include "midiimport.h"

#include "keymap.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace midi {
namespace {

struct Reader {
    const uint8_t *data = nullptr;
    size_t size = 0;
    size_t pos = 0;

    bool eof() const { return pos >= size; }
    uint8_t peek() const { return pos < size ? data[pos] : 0; }
    uint8_t read() { return pos < size ? data[pos++] : 0; }

    bool readU16(uint16_t &out) {
        if (pos + 2 > size) return false;
        out = static_cast<uint16_t>((data[pos] << 8) | data[pos + 1]);
        pos += 2;
        return true;
    }
    bool readU32(uint32_t &out) {
        if (pos + 4 > size) return false;
        out = (static_cast<uint32_t>(data[pos]) << 24)
            | (static_cast<uint32_t>(data[pos + 1]) << 16)
            | (static_cast<uint32_t>(data[pos + 2]) << 8)
            | static_cast<uint32_t>(data[pos + 3]);
        pos += 4;
        return true;
    }
    bool readTag(char tag[4]) {
        if (pos + 4 > size) return false;
        for (int i = 0; i < 4; ++i) tag[i] = static_cast<char>(data[pos++]);
        return true;
    }
    bool readVarLen(uint32_t &out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos >= size) return false;
            const uint8_t byte = data[pos++];
            out = (out << 7) | (byte & 0x7f);
            if (!(byte & 0x80)) return true;
        }
        return false;
    }
    bool skip(uint32_t n) {
        if (pos + n > size) return false;
        pos += n;
        return true;
    }
};

struct RawEvent {
    uint64_t tick = 0;
    uint64_t order = 0;
    uint8_t status = 0;    // 0x80..0xEF, 0xFF tempo, 0x00 ignore
    uint8_t note = 0;
    uint8_t velocity = 0;
    uint32_t tempoUs = 0;  // only for tempo events
    bool isTempo = false;
};

bool readText(Reader &reader, int bytes, QString &out) {
    // Skip over metadata text; decoded below only for track name.
    (void)out;
    return reader.skip(static_cast<uint32_t>(bytes));
}

} // namespace

bool parseFile(const QString &path, eop::Song &song, QString *error)
{
    auto fail = [&](const QString &message) {
        song = eop::Song();
        song.kind = eop::Kind::InvalidEop;
        song.fromMidi = true;
        song.error = message;
        if (error) *error = message;
        return false;
    };

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("cannot open %1: %2").arg(path, file.errorString()));

    const QByteArray raw = file.readAll();
    if (raw.size() < 14)
        return fail(QStringLiteral("not a MIDI file (too small)"));

    Reader reader{reinterpret_cast<const uint8_t *>(raw.constData()), static_cast<size_t>(raw.size()), 0};
    char tag[4];
    if (!reader.readTag(tag) || QString::fromLatin1(tag, 4) != QStringLiteral("MThd"))
        return fail(QStringLiteral("not a MIDI file (missing MThd header)"));

    uint32_t headerLength = 0;
    if (!reader.readU32(headerLength) || headerLength < 6)
        return fail(QStringLiteral("corrupt MIDI header"));
    uint16_t format = 0, trackCount = 0, division = 0;
    if (!reader.readU16(format) || !reader.readU16(trackCount) || !reader.readU16(division))
        return fail(QStringLiteral("corrupt MIDI header"));
    if (format > 2)
        return fail(QStringLiteral("unsupported MIDI file type %1").arg(format));
    if (trackCount == 0 || trackCount > 64)
        return fail(QStringLiteral("corrupt MIDI track count"));
    if (headerLength > 6 && !reader.skip(headerLength - 6))
        return fail(QStringLiteral("corrupt MIDI header"));

    const bool smpte = (division & 0x8000) != 0;
    const double ppq = smpte ? 0.0 : static_cast<double>(division & 0x7fff);
    if (!smpte && ppq == 0.0)
        return fail(QStringLiteral("corrupt MIDI division"));
    double smpteTicksPerMs = 0.0;
    if (smpte) {
        // High 7 bits are -framesPerSecond, low byte is ticks per frame.
        const int framesPerSecond = 256 - ((division >> 8) & 0x7f);
        const int ticksPerFrame = division & 0xff;
        if (framesPerSecond <= 0 || ticksPerFrame <= 0)
            return fail(QStringLiteral("corrupt MIDI SMPTE division"));
        smpteTicksPerMs = static_cast<double>(framesPerSecond) * ticksPerFrame / 1000.0;
    }

    std::vector<RawEvent> events;
    uint64_t order = 0;
    QString trackName;
    uint32_t numerator = 4, denominator = 4;
    uint32_t initialTempoUs = 500000; // 120 BPM default
    bool haveTempo = false;

    for (int trackIndex = 0; trackIndex < trackCount; ++trackIndex) {
        if (!reader.readTag(tag) || QString::fromLatin1(tag, 4) != QStringLiteral("MTrk")) {
            if (reader.eof()) break;
            // Skip unknown chunks by their declared length.
            if (tag[0] != '\0') {
                uint32_t len = 0;
                if (reader.pos + 4 <= reader.size) {
                    len = (static_cast<uint32_t>(reader.data[reader.pos]) << 24)
                        | (static_cast<uint32_t>(reader.data[reader.pos + 1]) << 16)
                        | (static_cast<uint32_t>(reader.data[reader.pos + 2]) << 8)
                        | static_cast<uint32_t>(reader.data[reader.pos + 3]);
                    reader.pos += 4;
                    if (!reader.skip(len)) break;
                    --trackIndex; // not a track chunk; re-read next
                    continue;
                }
            }
            break;
        }
        uint32_t trackLength = 0;
        if (!reader.readU32(trackLength) || reader.pos + trackLength > reader.size)
            return fail(QStringLiteral("truncated MIDI track"));
        const size_t trackEnd = reader.pos + trackLength;

        uint64_t tick = 0;
        uint8_t runningStatus = 0;
        bool trackDone = false;
        while (reader.pos < trackEnd && !trackDone) {
            uint32_t delta = 0;
            if (!reader.readVarLen(delta))
                return fail(QStringLiteral("corrupt MIDI delta time"));
            tick += delta;

            uint8_t status = reader.peek();
            if (status & 0x80) {
                status = reader.read();
                runningStatus = (status >= 0x80 && status <= 0xEF) ? status : 0;
            } else if (runningStatus != 0) {
                status = runningStatus;
            } else {
                return fail(QStringLiteral("corrupt MIDI running status"));
            }

            if (status == 0xFF) {
                // Meta event.
                const uint8_t type = reader.read();
                uint32_t len = 0;
                if (!reader.readVarLen(len) || reader.pos + len > trackEnd)
                    return fail(QStringLiteral("corrupt MIDI meta event"));
                if (type == 0x51 && len == 3) {
                    const uint32_t us = (static_cast<uint32_t>(reader.read()) << 16)
                        | (static_cast<uint32_t>(reader.read()) << 8)
                        | static_cast<uint32_t>(reader.read());
                    events.push_back(RawEvent{tick, order++, 0xFF, 0, 0, us, true});
                    if (!haveTempo) { haveTempo = true; }
                    initialTempoUs = us;
                } else if (type == 0x03 && len > 0 && trackName.isEmpty()) {
                    QByteArray bytes(raw.constData() + reader.pos, static_cast<qsizetype>(len));
                    trackName = QString::fromUtf8(bytes).trimmed();
                    reader.skip(len);
                } else if (type == 0x58 && len >= 2) {
                    numerator = reader.data[reader.pos];
                    const uint8_t power = reader.data[reader.pos + 1];
                    denominator = 1u << (power & 0x7f);
                    reader.skip(len);
                } else if (type == 0x2F) {
                    trackDone = true;
                    reader.skip(len);
                } else {
                    reader.skip(len);
                }
            } else if (status == 0xF0 || status == 0xF7) {
                // SysEx: length-delimited, skip wholesale.
                uint32_t len = 0;
                if (!reader.readVarLen(len) || reader.pos + len > trackEnd)
                    return fail(QStringLiteral("corrupt MIDI system exclusive event"));
                reader.skip(len);
            } else if (status >= 0xF1 && status <= 0xF6) {
                // System common: only F1/F3 and F2 carry data.
                if (status == 0xF1 || status == 0xF3) {
                    if (!reader.skip(1)) return fail(QStringLiteral("corrupt MIDI system event"));
                } else if (status == 0xF2) {
                    if (!reader.skip(2)) return fail(QStringLiteral("corrupt MIDI system event"));
                }
            } else {
                const uint8_t command = status & 0xF0;
                const auto dataCount = (command == 0xC0 || command == 0xD0) ? 1 : 2;
                int dataBytes[2] = {0, 0};
                bool ok = true;
                for (int i = 0; i < dataCount; ++i) {
                    // Data bytes may be absent when running status shrank the event.
                    if (reader.pos >= trackEnd) { ok = false; break; }
                    dataBytes[i] = reader.read();
                    if (dataBytes[i] & 0x80) ok = false;
                }
                if (!ok)
                    return fail(QStringLiteral("corrupt MIDI channel event"));
                if (command == 0x90 && dataBytes[1] > 0) {
                    events.push_back(RawEvent{tick, order++, static_cast<uint8_t>(0x90),
                                              static_cast<uint8_t>(dataBytes[0]),
                                              static_cast<uint8_t>(dataBytes[1]), 0, false});
                } else if (command == 0x80 || (command == 0x90 && dataBytes[1] == 0)) {
                    events.push_back(RawEvent{tick, order++, 0x80,
                                              static_cast<uint8_t>(dataBytes[0]), 0, 0, false});
                }
                // Program change / pitch / pressure / control: ignored.
            }
        }
        // Advance to the declared end of this track chunk.
        reader.pos = trackEnd;
    }

    std::sort(events.begin(), events.end(), [](const RawEvent &a, const RawEvent &b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.order < b.order;
    });

    // Convert ticks -> milliseconds, walking tempo changes in time order.
    struct Timed {
        double timeMs = 0.0;
        uint8_t status = 0;
        uint8_t note = 0;
        uint8_t velocity = 0;
        uint8_t channel = 0;
    };
    std::vector<Timed> timed;
    timed.reserve(events.size());

    double currentMs = 0.0;
    uint64_t lastTick = 0;
    uint32_t currentTempoUs = haveTempo && !events.empty() ? initialTempoUs : 500000;
    // Re-estimate the initial tempo from the first tempo event if present.
    for (const auto &event : events) {
        if (event.isTempo) { currentTempoUs = event.tempoUs; break; }
    }
    for (const auto &event : events) {
        const uint64_t dticks = event.tick >= lastTick ? event.tick - lastTick : 0;
        if (dticks > 0) {
            if (smpte)
                currentMs += static_cast<double>(dticks) / smpteTicksPerMs;
            else
                currentMs += static_cast<double>(dticks) * static_cast<double>(currentTempoUs) / 1000.0 / ppq;
            lastTick = event.tick;
        }
        if (event.isTempo) {
            currentTempoUs = event.tempoUs;
        } else {
            timed.push_back(Timed{currentMs, event.status, event.note, event.velocity,
                                  static_cast<uint8_t>(event.status & 0x0f)});
        }
    }

    {
        int on=0, off=0; for (const auto &x : timed) { if (x.status==0x90) ++on; else if (x.status==0x80) ++off; }

    }
    // Pair note on/off per (channel, note), closing overlaps with an off.
    using Key = std::pair<int, int>;
    std::map<Key, std::vector<double>> open;
    std::vector<eop::NoteEvent> out;
    double lastTime = 0.0;
    int noteCount = 0;
    for (const auto &event : timed) {
        lastTime = std::max(lastTime, event.timeMs);
        const Key key{event.channel, event.note};
        if (event.status == 0x90) {
            // Close any still-hanging note on this key first.
            auto &stack = open[key];
            if (!stack.empty()) {
                eop::NoteEvent off;
                off.timeMs = event.timeMs;
                off.status = 0x80;
                off.note = event.note;
                off.velocity = 0;
                off.channel = event.channel;
                out.push_back(off);
                stack.clear();
            }
            eop::NoteEvent on;
            on.timeMs = event.timeMs;
            on.status = 0x90;
            on.note = event.note;
            on.velocity = event.velocity == 0 ? 64 : event.velocity;
            on.channel = event.channel;
            out.push_back(on);
            stack.push_back(event.timeMs);
            ++noteCount;
        } else if (event.status == 0x80) {
            auto it = open.find(key);
            if (it != open.end() && !it->second.empty()) {
                it->second.pop_back();
                if (it->second.empty()) open.erase(it);
                eop::NoteEvent off;
                off.timeMs = event.timeMs;
                off.status = 0x80;
                off.note = event.note;
                off.velocity = 0;
                off.channel = event.channel;
                out.push_back(off);
            }
            // Stray note-offs without a matching on are dropped.
        }
    }
    // Close anything still ringing at the end of the file.
    for (auto &[key, stack] : open) {
        for (size_t i = 0; i < stack.size(); ++i) {
            eop::NoteEvent off;
            off.timeMs = lastTime + 100.0;
            off.status = 0x80;
            off.note = static_cast<uint8_t>(key.second);
            off.velocity = 0;
            off.channel = static_cast<uint8_t>(key.first);
            out.push_back(off);
        }
    }
    std::sort(out.begin(), out.end(), [](const eop::NoteEvent &a, const eop::NoteEvent &b) {
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        return a.status < b.status; // off (0x80) before on (0x90) at same instant
    });

    // Give every note a computer-key scan code so the on-screen key map lights
    // up during playback.  Imported MIDI has none, which is why the keys stayed
    // dark; the key does not have to be unique, only stable per pitch.
    for (eop::NoteEvent &event : out) {
        uint8_t scan = keys::preferredScanCodeForNote(event.note);
        if (scan == 0)
            scan = keys::preferredScanCodeForNote(event.note + 12);
        if (scan == 0)
            scan = keys::preferredScanCodeForNote(event.note - 12);
        event.scanCode = scan;
    }

    if (out.empty() || noteCount == 0)
        return fail(QStringLiteral("MIDI file contains no notes"));

    eop::Song result;
    result.kind = eop::Kind::Valid;
    result.fromMidi = true;
    result.header.version = 0;
    result.header.title = trackName;
    result.header.author = QString();
    result.header.numerator = numerator;
    result.header.denominator = denominator;
    result.header.tempo = currentTempoUs > 0
        ? static_cast<uint32_t>(std::lround(60000000.0 / currentTempoUs))
        : 120;
    // Use the *first* tempo as the headline BPM (metronome adopts it).
    // (currentTempoUs here is the last one; recompute from the head.)
    {
        uint32_t firstUs = 0;
        for (const auto &event : events) {
            if (event.isTempo) { firstUs = event.tempoUs; break; }
        }
        if (firstUs > 0)
            result.header.tempo = static_cast<uint32_t>(std::lround(60000000.0 / firstUs));
    }
    result.durationMs = lastTime + 100.0;
    result.events = std::move(out);

    song = std::move(result);
    if (error) error->clear();
    return true;
}

} // namespace midi
