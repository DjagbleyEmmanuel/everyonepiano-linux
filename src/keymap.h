// SPDX-License-Identifier: MIT
#pragma once

#include <QMap>
#include <QString>
#include <Qt>

#include <cstdint>
#include <vector>

namespace keys {

struct KeyDef {
    uint8_t scanCode = 0;
    const char *label = "";
    double width = 1.0;
    bool modifier = false;
};

struct Row {
    std::vector<KeyDef> keys;
};

// The physical keyboard drawing used by the key-map panel.
const std::vector<Row> &keyboardRows();

// MIDI helpers.
bool isBlackKey(int midiNote);
int whiteKeyIndex(int midiNote);   // 0-based index among white keys, -1 if black
int whiteKeyCount();               // 52 for A0..C8
int noteForWhiteIndex(int index);  // A0-based
QString noteName(int midiNote, bool includeOctave = true);
QString degreeName(int midiNote);
QString pitchClassName(int pitchClass);

// Windows scan-code helpers (the values stored in .eop files).
QString scanCodeLabel(uint8_t scanCode);
Qt::Key qtKeyForScanCode(uint8_t scanCode);
uint8_t scanCodeForQtKey(Qt::Key key);
// Inverse of scanCodeLabel() for the custom key-mapping editor.
uint8_t scanCodeForLabel(const QString &label);
// Parses note names such as "C4", "F#3", "Bb5", or a MIDI number ("60").
// Returns -1 when the text cannot be understood.
int noteFromName(const QString &name);
// The most natural physical key for a pitch: the lower row for bass notes,
// the upper row for treble notes. Returns 0 when there is no mapping.
uint8_t preferredScanCodeForNote(int midiNote);

// Default two-row computer keyboard layout, expressed as semitone offsets.
// Lower row starts at C3, upper row at C4.
const QMap<Qt::Key, int> &defaultLayout();
int noteForQtKey(Qt::Key key, int baseOctave = 3);

} // namespace keys
