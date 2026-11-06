// SPDX-License-Identifier: MIT
// EOP (Everyone Piano) score parser.
//
// The format is a 32-byte repeating XOR obfuscation around a little-endian
// binary container.  See docs/EOP_FORMAT.md for the byte layout.
#pragma once

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace eop {

enum class Kind {
    Valid,
    InvalidEop,
    CrawlerArtifact,
    UnsupportedVersion,
    UnsupportedLayout,
    CorruptEop,
};

struct Header {
    uint32_t version = 0;
    uint32_t tempo = 0;
    uint32_t numerator = 0;
    uint32_t denominator = 0;
    QString title;
    QString author;
};

struct NoteEvent {
    double timeMs = 0.0;
    uint8_t status = 0;   // 0x90 note-on, 0x80 note-off
    uint8_t note = 0;     // MIDI pitch 0..127
    uint8_t velocity = 0; // 0..127
    uint8_t channel = 0;
    uint8_t scanCode = 0; // recorded keyboard scan code (0 when unknown)

    bool isNoteOn() const { return status == 0x90; }
};

struct Warning {
    uint8_t scanCode = 0;
    int count = 0;
};

struct Song {
    Kind kind = Kind::InvalidEop;
    bool fromMidi = false;  // true when imported from a .mid/.midi file
    QString error;
    Header header;
    std::vector<NoteEvent> events;
    std::vector<Warning> warnings;
    double durationMs = 0.0;

    // scan code -> MIDI pitches.  Control keys map to an empty vector.
    std::map<uint8_t, std::vector<uint8_t>> mappings;

    // Convenience views used by the UI.
    std::vector<std::pair<uint8_t, uint8_t>> noteOnScanCodes; // (note, scanCode)
    bool ok() const { return kind == Kind::Valid; }
};

// Parse raw bytes.  allowUnmapped mirrors eop2midi's lenient mode.
Song parse(const QByteArray &raw, bool allowUnmapped = false);

// Read and parse a file.  IO errors are reported through Song::error.
Song parseFile(const QString &path, bool allowUnmapped = false);

// Decode the repeating XOR mask without interpreting the container.
QByteArray decodeXor(const QByteArray &raw);

QString kindName(Kind kind);

} // namespace eop
