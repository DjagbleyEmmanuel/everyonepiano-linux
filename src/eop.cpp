// SPDX-License-Identifier: MIT
#include "eop.h"

#include <QFile>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iconv.h>
#include <set>
#include <stdexcept>

namespace eop {
namespace {

constexpr int kMinimumHeaderSize = 0x1bc;
constexpr int kEventRecordSize = 16;
constexpr int kMappingSectionHeaderSize = 28;
constexpr int kMappingRecordSizeV201 = 42;
constexpr int kMappingRecordSizeV301 = 52;
constexpr uint16_t kNoteMappingAction = 0x0090;

const uint8_t kXorMask[32] = {
    0x71, 0x72, 0x73, 0x74, 0x72, 0x73, 0x74, 0x75,
    0x73, 0x74, 0x75, 0x76, 0x74, 0x75, 0x76, 0x77,
    0x75, 0x76, 0x77, 0x78, 0x76, 0x77, 0x78, 0x79,
    0x77, 0x78, 0x79, 0x7a, 0x78, 0x79, 0x7a, 0x7b,
};

const char kMagic[] = "EveryonePiano";

struct ParseError : std::runtime_error {
    Kind kind;
    ParseError(Kind k, const QString &message)
        : std::runtime_error(message.toStdString()), kind(k) {}
};

[[noreturn]] void fail(Kind kind, const QString &message)
{
    throw ParseError(kind, message);
}

bool readU16(const QByteArray &data, int offset, uint16_t &value)
{
    if (offset < 0 || offset + 2 > data.size())
        return false;
    const auto *p = reinterpret_cast<const uint8_t *>(data.constData() + offset);
    value = static_cast<uint16_t>(p[0] | (p[1] << 8));
    return true;
}

bool readU32(const QByteArray &data, int offset, uint32_t &value)
{
    if (offset < 0 || offset + 4 > data.size())
        return false;
    const auto *p = reinterpret_cast<const uint8_t *>(data.constData() + offset);
    value = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
            | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
    return true;
}

bool readF64(const QByteArray &data, int offset, double &value)
{
    if (offset < 0 || offset + 8 > data.size())
        return false;
    const auto *p = reinterpret_cast<const uint8_t *>(data.constData() + offset);
    uint64_t bits = 0;
    for (int i = 0; i < 8; ++i)
        bits |= static_cast<uint64_t>(p[i]) << (8 * i);
    std::memcpy(&value, &bits, sizeof(value));
    return true;
}

QString decodeLegacyText(const QByteArray &raw)
{
    QByteArray text = raw;
    const int nul = text.indexOf('\0');
    if (nul >= 0)
        text.truncate(nul);
    if (text.isEmpty())
        return QString();

    QString utf8 = QString::fromUtf8(text);
    if (!utf8.contains(QChar::ReplacementCharacter))
        return utf8;

    iconv_t cd = iconv_open("UTF-8", "GB18030");
    if (cd == reinterpret_cast<iconv_t>(-1))
        return utf8;

    std::vector<char> output(static_cast<size_t>(text.size()) * 4 + 16);
    char *inBuffer = const_cast<char *>(text.constData());
    size_t inLeft = static_cast<size_t>(text.size());
    char *outBuffer = output.data();
    size_t outLeft = output.size();
    const size_t result = iconv(cd, &inBuffer, &inLeft, &outBuffer, &outLeft);
    iconv_close(cd);
    if (result == static_cast<size_t>(-1))
        return utf8;
    return QString::fromUtf8(output.data(), static_cast<int>(output.size() - outLeft));
}

struct KeyMapping {
    uint32_t action = 0;
    uint8_t note = 0;
};

using MappingSection = std::map<uint8_t, KeyMapping>;
using MappingSet = std::map<uint8_t, std::vector<uint8_t>>;

MappingSet mergeMappings(const std::vector<MappingSection> &sections)
{
    std::map<uint8_t, std::set<uint8_t>> notesByKey;
    MappingSet merged;
    for (const auto &section : sections) {
        for (const auto &[scanCode, mapping] : section) {
            merged.try_emplace(scanCode);
            if (mapping.action != kNoteMappingAction)
                continue;
            notesByKey[scanCode].insert(mapping.note);
        }
    }
    for (const auto &[scanCode, notes] : notesByKey) {
        auto &target = merged[scanCode];
        target.assign(notes.begin(), notes.end());
    }
    return merged;
}

MappingSection parseKeyMappings(const QByteArray &decoded, int sectionStart,
                                int sectionSize, int recordSize)
{
    if (sectionStart < 0 || sectionSize < kMappingSectionHeaderSize
        || recordSize < 36 || sectionStart > decoded.size()
        || sectionSize > decoded.size() - sectionStart) {
        fail(Kind::UnsupportedLayout, QStringLiteral("mapping section is outside the file"));
    }
    const int recordBytes = sectionSize - kMappingSectionHeaderSize;
    if (recordBytes % recordSize != 0) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("mapping section size %1 does not fit %2-byte records")
                 .arg(sectionSize).arg(recordSize));
    }

    MappingSection mappings;
    const int count = recordBytes / recordSize;
    for (int index = 0; index < count; ++index) {
        const int offset = sectionStart + kMappingSectionHeaderSize + index * recordSize;
        const uint8_t scanCode = static_cast<uint8_t>(decoded.at(offset + 4));
        if (mappings.count(scanCode)) {
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("mapping record %1 duplicates scan code 0x%2")
                     .arg(index).arg(scanCode, 2, 16, QLatin1Char('0')));
        }
        uint16_t action = 0;
        uint16_t rawNote = 0;
        readU16(decoded, offset + 32, action);
        readU16(decoded, offset + 34, rawNote);
        if (action == kNoteMappingAction && rawNote > 127) {
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("mapping record %1 has invalid MIDI note %2").arg(index).arg(rawNote));
        }
        mappings[scanCode] = KeyMapping{action, static_cast<uint8_t>(rawNote)};
    }
    return mappings;
}

std::vector<MappingSection> parseLengthPrefixedMappings(const QByteArray &decoded,
                                                        int start, int end,
                                                        int recordSize)
{
    if (start < 0 || end < start || end > decoded.size())
        fail(Kind::UnsupportedLayout, QStringLiteral("mapping container is outside the file"));

    std::vector<MappingSection> sections;
    for (int cursor = start; cursor < end;) {
        if (end - cursor < 4)
            fail(Kind::UnsupportedLayout, QStringLiteral("mapping section length prefix is truncated"));
        uint32_t sectionSize = 0;
        readU32(decoded, cursor, sectionSize);
        const int sectionStart = cursor + 4;
        if (sectionSize < static_cast<uint32_t>(kMappingSectionHeaderSize)
            || sectionSize > static_cast<uint32_t>(end - sectionStart)) {
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("mapping section size %1 is outside its container").arg(sectionSize));
        }
        sections.push_back(parseKeyMappings(decoded, sectionStart,
                                            static_cast<int>(sectionSize), recordSize));
        cursor = sectionStart + static_cast<int>(sectionSize);
    }
    if (sections.empty())
        fail(Kind::UnsupportedLayout, QStringLiteral("mapping container has no sections"));
    return sections;
}

void parseMappedEvents(const QByteArray &decoded, int start, int count,
                       const MappingSet &mappings,
                       const std::map<uint8_t, uint8_t> *velocities,
                       bool allowUnmapped, Song &song)
{
    if (start < 0 || count < 0 || start > decoded.size()
        || count > (decoded.size() - start) / kEventRecordSize) {
        fail(Kind::CorruptEop, QStringLiteral("event section is outside the file"));
    }

    song.events.clear();
    song.events.reserve(static_cast<size_t>(count));
    std::map<std::pair<uint8_t, uint8_t>, int> balances;
    std::map<uint8_t, int> unmapped;
    double previousTime = -1.0;

    for (int index = 0; index < count; ++index) {
        const int offset = start + index * kEventRecordSize;
        double timestamp = 0.0;
        readF64(decoded, offset, timestamp);
        if (!std::isfinite(timestamp) || timestamp < 0.0) {
            fail(Kind::CorruptEop, QStringLiteral("event %1 has an invalid timestamp").arg(index));
        }
        if (timestamp < previousTime) {
            fail(Kind::CorruptEop, QStringLiteral("event %1 timestamp decreases").arg(index));
        }
        previousTime = timestamp;

        const uint8_t status = static_cast<uint8_t>(decoded.at(offset + 8));
        if (status != 0x80 && status != 0x90) {
            fail(Kind::CorruptEop,
                 QStringLiteral("event %1 has unsupported status 0x%2")
                     .arg(index).arg(status, 2, 16, QLatin1Char('0')));
        }
        for (int reserved = offset + 11; reserved < offset + kEventRecordSize; ++reserved) {
            if (decoded.at(reserved) != 0) {
                fail(Kind::CorruptEop,
                     QStringLiteral("event %1 has non-zero reserved bytes").arg(index));
            }
        }

        const uint8_t rawKey = static_cast<uint8_t>(decoded.at(offset + 9));
        const auto mapping = mappings.find(rawKey);
        if (mapping == mappings.end()) {
            if (!allowUnmapped) {
                fail(Kind::UnsupportedLayout,
                     QStringLiteral("event %1 uses unmapped keyboard code 0x%2")
                         .arg(index).arg(rawKey, 2, 16, QLatin1Char('0')));
            }
            ++unmapped[rawKey];
            continue;
        }

        for (const uint8_t note : mapping->second) {
            uint8_t velocity = static_cast<uint8_t>(decoded.at(offset + 10));
            if (status == 0x90 && velocities) {
                const auto it = velocities->find(rawKey);
                if (it != velocities->end())
                    velocity = it->second;
            }
            NoteEvent event;
            event.timeMs = timestamp;
            event.status = status;
            event.note = note;
            event.velocity = velocity;
            event.channel = 0;
            event.scanCode = rawKey;

            const auto key = std::make_pair(event.channel, event.note);
            if (status == 0x90) {
                ++balances[key];
            } else {
                if (--balances[key] < 0) {
                    fail(Kind::CorruptEop,
                         QStringLiteral("event %1 releases an inactive note").arg(index));
                }
            }
            song.events.push_back(event);
        }
    }

    for (const auto &[key, balance] : balances) {
        if (balance != 0) {
            fail(Kind::CorruptEop,
                 QStringLiteral("channel %1 note %2 is unbalanced by %3")
                     .arg(key.first).arg(key.second).arg(balance));
        }
    }

    song.warnings.clear();
    for (const auto &[scanCode, count] : unmapped)
        song.warnings.push_back(Warning{scanCode, count});

    song.durationMs = song.events.empty() ? 0.0 : song.events.back().timeMs;
}

void parseMappedLayout(const QByteArray &decoded, const Header &header, int start,
                       const MappingSet &mappings, bool allowUnmapped, Song &song)
{
    if (start > decoded.size() || decoded.size() - start < kEventRecordSize
        || (decoded.size() - start - kEventRecordSize) % kEventRecordSize != 0) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("event section does not use the verified layout"));
    }
    const int count = (decoded.size() - start - kEventRecordSize) / kEventRecordSize;
    if (count > 0) {
        const uint8_t status = static_cast<uint8_t>(decoded.at(start + 8));
        if (status != 0x80 && status != 0x90)
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("section start does not contain a note event"));
    }
    song.header = header;
    song.mappings = mappings;
    parseMappedEvents(decoded, start, count, mappings, nullptr, allowUnmapped, song);
    song.kind = Kind::Valid;
}

void parseCommonLayout(const QByteArray &decoded, const Header &header,
                       int mappingRecordSize, bool allowUnmapped, Song &song)
{
    uint32_t firstSectionSize = 0;
    readU32(decoded, 0x1b8, firstSectionSize);
    if (firstSectionSize == 0)
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section length requires a different layout"));

    uint32_t containerSize = 0;
    readU32(decoded, 0x28, containerSize);
    if (containerSize == 0)
        containerSize = 4 + firstSectionSize;
    const int64_t containerEnd = static_cast<int64_t>(0x1b8) + containerSize;
    if (containerSize < 4 || containerEnd < 0x1b8 || containerEnd > decoded.size())
        fail(Kind::UnsupportedLayout, QStringLiteral("mapping container is outside the file"));

    const auto sections = parseLengthPrefixedMappings(decoded, 0x1b8,
                                                      static_cast<int>(containerEnd),
                                                      mappingRecordSize);
    parseMappedLayout(decoded, header, static_cast<int>(containerEnd),
                      mergeMappings(sections), allowUnmapped, song);
}

std::vector<MappingSection> parseV201ZeroSectionMappings(const QByteArray &decoded,
                                                         int start, int end)
{
    if (start < 0 || end < start || end > decoded.size())
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section mapping container is outside the file"));

    std::vector<std::vector<MappingSection>> matches;
    for (int firstSize = kMappingSectionHeaderSize; firstSize <= end - start;
         firstSize += kMappingRecordSizeV201) {
        MappingSection first;
        try {
            first = parseKeyMappings(decoded, start, firstSize, kMappingRecordSizeV201);
        } catch (const ParseError &) {
            continue;
        }

        std::vector<MappingSection> sections{first};
        if (start + firstSize < end) {
            try {
                const auto rest = parseLengthPrefixedMappings(decoded, start + firstSize, end,
                                                              kMappingRecordSizeV201);
                sections.insert(sections.end(), rest.begin(), rest.end());
            } catch (const ParseError &) {
                continue;
            }
        }
        matches.push_back(std::move(sections));
    }

    if (matches.empty())
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section mapping container has no valid segmentation"));
    if (matches.size() != 1)
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section mapping container has %1 valid segmentations")
                 .arg(matches.size()));
    return matches.front();
}

void parseV201(const QByteArray &decoded, const Header &header, bool allowUnmapped, Song &song)
{
    uint32_t firstSectionSize = 0;
    readU32(decoded, 0x1b8, firstSectionSize);
    if (firstSectionSize != 0) {
        parseCommonLayout(decoded, header, kMappingRecordSizeV201, allowUnmapped, song);
        return;
    }

    uint32_t mappingContainerSize = 0;
    uint32_t eventContainerSize = 0;
    readU32(decoded, 0x28, mappingContainerSize);
    readU32(decoded, 0x2c, eventContainerSize);
    if (mappingContainerSize < 4 || eventContainerSize < kEventRecordSize
        || eventContainerSize % kEventRecordSize != 0) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section layout has invalid container lengths"));
    }

    const uint64_t mappingBytes = mappingContainerSize - 4;
    if (mappingBytes > static_cast<uint64_t>(decoded.size())
        || eventContainerSize > static_cast<uint64_t>(decoded.size())) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section layout is outside the file"));
    }

    const int eventStart = decoded.size() - static_cast<int>(eventContainerSize);
    const int mappingStart = eventStart - static_cast<int>(mappingBytes);
    if (mappingStart < 0)
        fail(Kind::UnsupportedLayout,
             QStringLiteral("zero section layout has invalid section placement"));

    const auto sections = parseV201ZeroSectionMappings(decoded, mappingStart, eventStart);
    parseMappedLayout(decoded, header, eventStart, mergeMappings(sections),
                      allowUnmapped, song);
}

void parseV301(const QByteArray &decoded, const Header &header, bool allowUnmapped, Song &song)
{
    parseCommonLayout(decoded, header, kMappingRecordSizeV301, allowUnmapped, song);
}

void parseV200(const QByteArray &decoded, const Header &header, bool allowUnmapped, Song &song)
{
    uint32_t blockCount = 0;
    readU32(decoded, 0x20, blockCount);
    if (blockCount < 1 || blockCount > 4) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("version 200 block count %1 is outside 1..4").arg(blockCount));
    }

    const int64_t mappingStart = 0x1b8 + static_cast<int64_t>(blockCount - 1) * 0x184;
    const int64_t recordStart = mappingStart + 28;
    const int64_t eventStart = recordStart + 255 * 12 + 28;
    if (mappingStart < 0 || eventStart > decoded.size())
        fail(Kind::UnsupportedLayout,
             QStringLiteral("version 200 mapping table is outside the file"));

    uint32_t leftVelocity = 0;
    uint32_t rightVelocity = 0;
    readU32(decoded, static_cast<int>(mappingStart + 12), leftVelocity);
    readU32(decoded, static_cast<int>(mappingStart + 16), rightVelocity);
    if (leftVelocity > 127 || rightVelocity > 127)
        fail(Kind::UnsupportedLayout,
             QStringLiteral("version 200 hand velocity is outside MIDI range"));

    MappingSet mappings;
    std::map<uint8_t, uint8_t> velocities;
    for (int index = 0; index < 255; ++index) {
        const int offset = static_cast<int>(recordStart) + index * 12;
        uint32_t scanCode = 0;
        uint32_t action = 0;
        uint32_t rawNote = 0;
        readU32(decoded, offset, scanCode);
        readU32(decoded, offset + 4, action);
        readU32(decoded, offset + 8, rawNote);
        if (scanCode != static_cast<uint32_t>(index + 1)) {
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("version 200 mapping record %1 has scan code %2, want %3")
                     .arg(index).arg(scanCode).arg(index + 1));
        }
        const uint8_t key = static_cast<uint8_t>(scanCode);
        mappings[key] = {};
        if (action == 0x00000001 || action == 0x00010001) {
            if (rawNote > 127) {
                fail(Kind::UnsupportedLayout,
                     QStringLiteral("version 200 mapping record %1 has invalid MIDI note %2")
                         .arg(index).arg(rawNote));
            }
            mappings[key] = {static_cast<uint8_t>(rawNote)};
            velocities[key] = static_cast<uint8_t>(action == 0x00010001 ? leftVelocity
                                                                        : rightVelocity);
        }
    }

    if (eventStart > decoded.size()
        || decoded.size() - eventStart < kEventRecordSize
        || (decoded.size() - eventStart) % kEventRecordSize != 0) {
        fail(Kind::UnsupportedLayout,
             QStringLiteral("version 200 event pool does not use 16-byte records"));
    }
    const int recordCount = static_cast<int>((decoded.size() - eventStart) / kEventRecordSize);
    int terminator = -1;
    for (int index = 0; index < recordCount; ++index) {
        if (decoded.at(static_cast<int>(eventStart) + index * kEventRecordSize + 8) == 0) {
            terminator = index;
            break;
        }
    }
    if (terminator < 0)
        fail(Kind::UnsupportedLayout,
             QStringLiteral("version 200 event pool has no status-zero terminator"));

    const int terminatorStart = static_cast<int>(eventStart) + terminator * kEventRecordSize;
    for (int i = terminatorStart + 8; i < terminatorStart + kEventRecordSize; ++i) {
        if (decoded.at(i) != 0)
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("version 200 terminator has non-zero event data"));
    }
    for (int i = terminatorStart + kEventRecordSize; i < decoded.size(); ++i) {
        if (decoded.at(i) != 0)
            fail(Kind::UnsupportedLayout,
                 QStringLiteral("version 200 event pool has non-zero padding after its terminator"));
    }

    song.header = header;
    song.mappings = mappings;
    parseMappedEvents(decoded, static_cast<int>(eventStart), terminator, mappings,
                      &velocities, allowUnmapped, song);
    song.kind = Kind::Valid;
}

Header identify(const QByteArray &raw)
{
    if (raw.size() < kMinimumHeaderSize)
        fail(Kind::InvalidEop, QStringLiteral("file is shorter than the EOP header"));

    const QByteArray decoded = decodeXor(raw.left(kMinimumHeaderSize));
    if (std::memcmp(decoded.constData(), kMagic, sizeof(kMagic) - 1) != 0)
        fail(Kind::InvalidEop, QStringLiteral("decoded magic is not EveryonePiano"));

    Header header;
    readU32(decoded, 0x10, header.version);
    readU32(decoded, 0x14, header.numerator);
    readU32(decoded, 0x18, header.denominator);
    readU32(decoded, 0x1c, header.tempo);
    header.title = decodeLegacyText(decoded.mid(0x134, 0x174 - 0x134));
    header.author = decodeLegacyText(decoded.mid(0x174, 0x1b4 - 0x174));
    return header;
}

} // namespace

QByteArray decodeXor(const QByteArray &raw)
{
    QByteArray decoded(raw.size(), Qt::Uninitialized);
    auto *out = reinterpret_cast<uint8_t *>(decoded.data());
    const auto *in = reinterpret_cast<const uint8_t *>(raw.constData());
    for (int i = 0; i < raw.size(); ++i)
        out[i] = in[i] ^ kXorMask[i % 32];
    return decoded;
}

Song parse(const QByteArray &raw, bool allowUnmapped)
{
    Song song;
    try {
        const Header header = identify(raw);

        QByteArray payload = raw;
        if (header.version == 200 && !payload.isEmpty() && payload.back() == 0)
            payload.chop(1);

        const QByteArray decoded = decodeXor(payload);
        switch (header.version) {
        case 201:
            parseV201(decoded, header, allowUnmapped, song);
            break;
        case 301:
            parseV301(decoded, header, allowUnmapped, song);
            break;
        case 200:
            parseV200(decoded, header, allowUnmapped, song);
            break;
        default:
            fail(Kind::UnsupportedVersion,
                 QStringLiteral("version %1").arg(header.version));
        }
    } catch (const ParseError &error) {
        song = Song{};
        song.kind = error.kind;
        song.error = QString::fromStdString(error.what());
        return song;
    } catch (const std::exception &error) {
        song = Song{};
        song.kind = Kind::CorruptEop;
        song.error = QString::fromUtf8(error.what());
        return song;
    }

    // A sorted (note, scan code) view is handy for the keyboard overlay.
    for (const auto &[scanCode, notes] : song.mappings) {
        for (const uint8_t note : notes)
            song.noteOnScanCodes.emplace_back(note, scanCode);
    }
    std::sort(song.noteOnScanCodes.begin(), song.noteOnScanCodes.end());
    return song;
}

Song parseFile(const QString &path, bool allowUnmapped)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        Song song;
        song.kind = Kind::InvalidEop;
        song.error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString());
        return song;
    }
    return parse(file.readAll(), allowUnmapped);
}

QString kindName(Kind kind)
{
    switch (kind) {
    case Kind::Valid: return QStringLiteral("valid");
    case Kind::InvalidEop: return QStringLiteral("invalid_eop");
    case Kind::CrawlerArtifact: return QStringLiteral("crawler_artifact");
    case Kind::UnsupportedVersion: return QStringLiteral("unsupported_version");
    case Kind::UnsupportedLayout: return QStringLiteral("unsupported_layout");
    case Kind::CorruptEop: return QStringLiteral("corrupt_eop");
    }
    return QStringLiteral("unknown");
}

} // namespace eop
