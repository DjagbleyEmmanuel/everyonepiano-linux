// SPDX-License-Identifier: MIT
#include "eopwriter.h"

#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <tuple>

namespace eop {
namespace {

constexpr int kHeaderSize = 0x1b8;
constexpr int kMappingSectionHeaderSize = 28;
constexpr int kEventRecordSize = 16;
constexpr int kTitleOffset = 0x134;
constexpr int kAuthorOffset = 0x174;
constexpr int kTitleCapacity = kAuthorOffset - kTitleOffset;
constexpr int kAuthorCapacity = 0x1b4 - kAuthorOffset;

const uint8_t kXorMask[32] = {
    0x71, 0x72, 0x73, 0x74, 0x72, 0x73, 0x74, 0x75,
    0x73, 0x74, 0x75, 0x76, 0x74, 0x75, 0x76, 0x77,
    0x75, 0x76, 0x77, 0x78, 0x76, 0x77, 0x78, 0x79,
    0x77, 0x78, 0x79, 0x7a, 0x78, 0x79, 0x7a, 0x7b,
};

const char kMagic[] = "EveryonePiano";

void putU16(QByteArray &data, int offset, uint16_t value)
{
    data[offset] = static_cast<char>(value & 0xff);
    data[offset + 1] = static_cast<char>((value >> 8) & 0xff);
}

void putU32(QByteArray &data, int offset, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        data[offset + i] = static_cast<char>((value >> (8 * i)) & 0xff);
}

void putF64(QByteArray &data, int offset, double value)
{
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int i = 0; i < 8; ++i)
        data[offset + i] = static_cast<char>((bits >> (8 * i)) & 0xff);
}

void putText(QByteArray &data, int offset, int capacity, const QString &text)
{
    const QByteArray utf8 = text.toUtf8();
    const int count = std::min(capacity - 1, static_cast<int>(utf8.size()));
    std::memcpy(data.data() + offset, utf8.constData(), static_cast<size_t>(count));
}

struct GroupKey {
    double timeMs;
    uint8_t status;
    uint8_t scanCode;
    uint8_t velocity;
    bool operator<(const GroupKey &other) const
    {
        if (timeMs != other.timeMs)
            return timeMs < other.timeMs;
        if (status != other.status)
            return status < other.status; // 0x80 before 0x90
        if (scanCode != other.scanCode)
            return scanCode < other.scanCode;
        return velocity < other.velocity;
    }
};

} // namespace

QByteArray encode(const WriteOptions &options, const std::vector<NoteEvent> &events)
{
    const uint32_t version = (options.version == 201) ? 201 : 301;
    const int recordSize = (version == 201) ? 42 : 52;

    // The .eop event stream is keyed by scan code, so collapse events that
    // share (time, status, scan code) and derive the key -> notes mapping.
    std::map<GroupKey, std::vector<uint8_t>> groups;
    std::map<uint8_t, std::set<uint8_t>> notesByScanCode;
    for (const auto &event : events) {
        if (event.note > 127)
            continue;
        const uint8_t status = event.isNoteOn() ? 0x90 : 0x80;
        const GroupKey key{event.timeMs, status, event.scanCode, event.velocity};
        groups[key].push_back(event.note);
        notesByScanCode[event.scanCode].insert(event.note);
    }

    // A key that maps to several pitches is represented by one record per
    // pitch, in parallel mapping sections (one section per note layer).
    std::vector<std::pair<uint8_t, std::vector<uint8_t>>> mappings;
    int layerCount = 1;
    for (const auto &[scanCode, notes] : notesByScanCode) {
        mappings.emplace_back(scanCode, std::vector<uint8_t>(notes.begin(), notes.end()));
        layerCount = std::max(layerCount, static_cast<int>(notes.size()));
    }

    // A single record expands to every note mapped to its scan code, so the
    // number of physical records is the event multiplicity divided by the
    // number of distinct notes in the group.
    int eventCount = 0;
    for (const auto &[key, notes] : groups) {
        const std::set<uint8_t> distinct(notes.begin(), notes.end());
        const int repetitions = distinct.empty()
                                    ? 1
                                    : std::max(1, static_cast<int>(notes.size() / distinct.size()));
        eventCount += repetitions;
    }

    int containerSize = 0;
    for (int layer = 0; layer < layerCount; ++layer) {
        int records = 0;
        for (const auto &[scanCode, notes] : mappings) {
            if (static_cast<int>(notes.size()) > layer)
                ++records;
        }
        containerSize += 4 + kMappingSectionHeaderSize + records * recordSize;
    }

    const int eventBytes = eventCount * kEventRecordSize + kEventRecordSize;
    const int eventStart = kHeaderSize + containerSize;
    const int totalSize = eventStart + eventBytes;

    QByteArray data(totalSize, '\0');

    std::memcpy(data.data(), kMagic, sizeof(kMagic) - 1);
    putU32(data, 0x10, version);
    putU32(data, 0x14, options.numerator);
    putU32(data, 0x18, options.denominator);
    putU32(data, 0x1c, options.tempo);
    putU32(data, 0x20, 1);              // block count (v200 compatibility)
    putU32(data, 0x28, static_cast<uint32_t>(containerSize));
    putU32(data, 0x2c, static_cast<uint32_t>(eventBytes));
    putU32(data, 0x30, 1);
    putU32(data, 0x1b4, 0x0804);

    putText(data, kTitleOffset, kTitleCapacity, options.title);
    putText(data, kAuthorOffset, kAuthorCapacity, options.author);

    // Mapping container: one length-prefixed section per note layer.
    int cursor = kHeaderSize;
    for (int layer = 0; layer < layerCount; ++layer) {
        int records = 0;
        for (const auto &[scanCode, notes] : mappings) {
            if (static_cast<int>(notes.size()) > layer)
                ++records;
        }
        const int sectionSize = kMappingSectionHeaderSize + records * recordSize;
        putU32(data, cursor, static_cast<uint32_t>(sectionSize));
        const int sectionStart = cursor + 4;
        putU32(data, sectionStart + 0, static_cast<uint32_t>(layerCount));
        putU32(data, sectionStart + 4, 0xffffffffu);
        putU32(data, sectionStart + 8, static_cast<uint32_t>(layer));
        putU32(data, sectionStart + 12, 70);   // left-hand dynamics
        putU32(data, sectionStart + 16, 100);  // right-hand dynamics
        putU32(data, sectionStart + 20, 1);
        putU32(data, sectionStart + 24, 1);

        const int recordStart = sectionStart + kMappingSectionHeaderSize;
        int index = 0;
        for (const auto &[scanCode, notes] : mappings) {
            if (static_cast<int>(notes.size()) <= layer)
                continue;
            const int offset = recordStart + index * recordSize;
            putU32(data, offset + 0, static_cast<uint32_t>(index));
            putU32(data, offset + 4, scanCode);
            putU32(data, offset + 8, 1);
            putU16(data, offset + 12, notes[layer]);
            putU16(data, offset + 32, 0x0090);
            putU16(data, offset + 34, notes[layer]);
            ++index;
        }
        cursor = sectionStart + sectionSize;
    }

    // Event records, sorted by time.
    int eventOffset = eventStart;
    double lastTime = 0.0;
    for (const auto &[key, notes] : groups) {
        const std::set<uint8_t> distinct(notes.begin(), notes.end());
        const int repetitions = distinct.empty()
                                    ? 1
                                    : std::max(1, static_cast<int>(notes.size() / distinct.size()));
        for (int repeat = 0; repeat < repetitions; ++repeat) {
            putF64(data, eventOffset, key.timeMs);
            data[eventOffset + 8] = static_cast<char>(key.status);
            data[eventOffset + 9] = static_cast<char>(key.scanCode);
            data[eventOffset + 10] = static_cast<char>(key.velocity);
            lastTime = std::max(lastTime, key.timeMs);
            eventOffset += kEventRecordSize;
        }
    }
    // Terminator record: timestamp followed by zero bytes.
    putF64(data, eventOffset, lastTime);

    // Apply the repeating XOR mask.
    auto *bytes = reinterpret_cast<uint8_t *>(data.data());
    for (int i = 0; i < data.size(); ++i)
        bytes[i] ^= kXorMask[i % 32];

    return data;
}

bool writeFile(const QString &path, const WriteOptions &options,
               const std::vector<NoteEvent> &events, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = encode(options, events);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace eop
