// SPDX-License-Identifier: MIT
#include "keymap.h"

#include <algorithm>
#include <array>

namespace keys {
namespace {

const std::array<const char *, 12> kPitchNames = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
};

const std::array<const char *, 12> kDegreeNames = {
    "1", "#1", "2", "#2", "3", "4", "#4", "5", "#5", "6", "#6", "7",
};

const std::vector<Row> kRows = {
    // Number row
    {{{0x01, "Esc", 1.0, false},
      {0x02, "1", 1.0, false}, {0x03, "2", 1.0, false}, {0x04, "3", 1.0, false},
      {0x05, "4", 1.0, false}, {0x06, "5", 1.0, false}, {0x07, "6", 1.0, false},
      {0x08, "7", 1.0, false}, {0x09, "8", 1.0, false}, {0x0A, "9", 1.0, false},
      {0x0B, "0", 1.0, false}, {0x0C, "-", 1.0, false}, {0x0D, "=", 1.0, false},
      {0x0E, "Backspace", 2.0, false}}},
    // QWERTY row
    {{{0x0F, "Tab", 1.5, false},
      {0x10, "Q", 1.0, false}, {0x11, "W", 1.0, false}, {0x12, "E", 1.0, false},
      {0x13, "R", 1.0, false}, {0x14, "T", 1.0, false}, {0x15, "Y", 1.0, false},
      {0x16, "U", 1.0, false}, {0x17, "I", 1.0, false}, {0x18, "O", 1.0, false},
      {0x19, "P", 1.0, false}, {0x1A, "[", 1.0, false}, {0x1B, "]", 1.0, false},
      {0x2B, "\\", 1.5, false}}},
    // Home row
    {{{0x3A, "Caps", 1.75, false},
      {0x1E, "A", 1.0, false}, {0x1F, "S", 1.0, false}, {0x20, "D", 1.0, false},
      {0x21, "F", 1.0, false}, {0x22, "G", 1.0, false}, {0x23, "H", 1.0, false},
      {0x24, "J", 1.0, false}, {0x25, "K", 1.0, false}, {0x26, "L", 1.0, false},
      {0x27, ";", 1.0, false}, {0x28, "'", 1.0, false},
      {0x1C, "Enter", 2.25, false}}},
    // Bottom letter row
    {{{0x2A, "Shift", 2.25, true},
      {0x2C, "Z", 1.0, false}, {0x2D, "X", 1.0, false}, {0x2E, "C", 1.0, false},
      {0x2F, "V", 1.0, false}, {0x30, "B", 1.0, false}, {0x31, "N", 1.0, false},
      {0x32, "M", 1.0, false}, {0x33, ",", 1.0, false}, {0x34, ".", 1.0, false},
      {0x35, "/", 1.0, false}, {0x36, "Shift", 2.25, true}}},
    // Modifier row
    {{{0x1D, "Ctrl", 1.25, true}, {0x5B, "Win", 1.0, true}, {0x38, "Alt", 1.25, true},
      {0x39, "Space", 6.25, false}, {0x38, "Alt", 1.25, true}, {0x5C, "Win", 1.0, true},
      {0x5D, "Menu", 1.0, true}, {0x1D, "Ctrl", 1.25, true}}},
};

struct ScanMap {
    uint8_t code;
    Qt::Key key;
};

const ScanMap kScanMap[] = {
    {0x01, Qt::Key_Escape}, {0x02, Qt::Key_1}, {0x03, Qt::Key_2}, {0x04, Qt::Key_3},
    {0x05, Qt::Key_4}, {0x06, Qt::Key_5}, {0x07, Qt::Key_6}, {0x08, Qt::Key_7},
    {0x09, Qt::Key_8}, {0x0A, Qt::Key_9}, {0x0B, Qt::Key_0}, {0x0C, Qt::Key_Minus},
    {0x0D, Qt::Key_Equal}, {0x0E, Qt::Key_Backspace}, {0x0F, Qt::Key_Tab},
    {0x10, Qt::Key_Q}, {0x11, Qt::Key_W}, {0x12, Qt::Key_E}, {0x13, Qt::Key_R},
    {0x14, Qt::Key_T}, {0x15, Qt::Key_Y}, {0x16, Qt::Key_U}, {0x17, Qt::Key_I},
    {0x18, Qt::Key_O}, {0x19, Qt::Key_P}, {0x1A, Qt::Key_BracketLeft},
    {0x1B, Qt::Key_BracketRight}, {0x1C, Qt::Key_Return}, {0x1D, Qt::Key_Control},
    {0x1E, Qt::Key_A}, {0x1F, Qt::Key_S}, {0x20, Qt::Key_D}, {0x21, Qt::Key_F},
    {0x22, Qt::Key_G}, {0x23, Qt::Key_H}, {0x24, Qt::Key_J}, {0x25, Qt::Key_K},
    {0x26, Qt::Key_L}, {0x27, Qt::Key_Semicolon}, {0x28, Qt::Key_Apostrophe},
    {0x29, Qt::Key_QuoteLeft}, {0x2A, Qt::Key_Shift}, {0x2B, Qt::Key_Backslash},
    {0x2C, Qt::Key_Z}, {0x2D, Qt::Key_X}, {0x2E, Qt::Key_C}, {0x2F, Qt::Key_V},
    {0x30, Qt::Key_B}, {0x31, Qt::Key_N}, {0x32, Qt::Key_M}, {0x33, Qt::Key_Comma},
    {0x34, Qt::Key_Period}, {0x35, Qt::Key_Slash}, {0x36, Qt::Key_Shift},
    {0x37, Qt::Key_Print}, {0x38, Qt::Key_Alt}, {0x39, Qt::Key_Space},
    {0x3A, Qt::Key_CapsLock}, {0x3B, Qt::Key_F1}, {0x3C, Qt::Key_F2},
    {0x3D, Qt::Key_F3}, {0x3E, Qt::Key_F4}, {0x3F, Qt::Key_F5},
    {0x40, Qt::Key_F6}, {0x41, Qt::Key_F7}, {0x42, Qt::Key_F8},
    {0x43, Qt::Key_F9}, {0x44, Qt::Key_F10}, {0x45, Qt::Key_NumLock},
    {0x46, Qt::Key_ScrollLock}, {0x5B, Qt::Key_Meta}, {0x5C, Qt::Key_Meta},
    {0x5D, Qt::Key_Menu},
};

} // namespace

const std::vector<Row> &keyboardRows()
{
    return kRows;
}

bool isBlackKey(int midiNote)
{
    switch (midiNote % 12) {
    case 1: case 3: case 6: case 8: case 10:
        return true;
    default:
        return false;
    }
}

int whiteKeyIndex(int midiNote)
{
    if (midiNote < 21 || midiNote > 108 || isBlackKey(midiNote))
        return -1;
    int index = 0;
    for (int note = 21; note < midiNote; ++note) {
        if (!isBlackKey(note))
            ++index;
    }
    return index;
}

int whiteKeyCount()
{
    return 52;
}

int noteForWhiteIndex(int index)
{
    int note = 21;
    int seen = 0;
    while (note <= 108) {
        if (!isBlackKey(note)) {
            if (seen == index)
                return note;
            ++seen;
        }
        ++note;
    }
    return 108;
}

QString pitchClassName(int pitchClass)
{
    if (pitchClass < 0 || pitchClass > 11)
        return QString();
    return QString::fromLatin1(kPitchNames[static_cast<size_t>(pitchClass)]);
}

QString noteName(int midiNote, bool includeOctave)
{
    if (midiNote < 0 || midiNote > 127)
        return QString();
    const int pitchClass = midiNote % 12;
    const int octave = midiNote / 12 - 1;
    QString name = QString::fromLatin1(kPitchNames[static_cast<size_t>(pitchClass)]);
    if (includeOctave)
        name += QString::number(octave);
    return name;
}

QString degreeName(int midiNote)
{
    if (midiNote < 0 || midiNote > 127)
        return QString();
    return QString::fromLatin1(kDegreeNames[static_cast<size_t>(midiNote % 12)]);
}

QString scanCodeLabel(uint8_t scanCode)
{
    for (const auto &row : kRows) {
        for (const auto &key : row.keys) {
            if (key.scanCode == scanCode)
                return QString::fromLatin1(key.label);
        }
    }
    return QStringLiteral("0x%1").arg(scanCode, 2, 16, QLatin1Char('0'));
}

Qt::Key qtKeyForScanCode(uint8_t scanCode)
{
    for (const auto &entry : kScanMap) {
        if (entry.code == scanCode)
            return entry.key;
    }
    return Qt::Key_unknown;
}

uint8_t scanCodeForQtKey(Qt::Key key)
{
    for (const auto &entry : kScanMap) {
        if (entry.key == key)
            return entry.code;
    }
    return 0;
}

uint8_t scanCodeForLabel(const QString &label)
{
    const QString wanted = label.trimmed().toCaseFolded();
    if (wanted.isEmpty())
        return 0;

    // Exact label first ("Space", "Backspace", ...).
    for (const auto &row : kRows) {
        for (const auto &key : row.keys) {
            if (wanted == QString::fromLatin1(key.label).toCaseFolded())
                return key.scanCode;
        }
    }
    // Single characters such as "Q" or "[".
    if (wanted.size() == 1) {
        const QChar ch = wanted.at(0).toUpper();
        for (const auto &row : kRows) {
            for (const auto &key : row.keys) {
                if (QString::fromLatin1(key.label).toUpper() == QString(ch))
                    return key.scanCode;
            }
        }
    }
    // Hex scan codes ("0x10").
    if (wanted.startsWith(QStringLiteral("0x"))) {
        bool ok = false;
        const int value = wanted.mid(2).toInt(&ok, 16);
        if (ok && value > 0 && value < 256)
            return static_cast<uint8_t>(value);
    }
    return 0;
}

int noteFromName(const QString &name)
{
    const QString text = name.trimmed();
    if (text.isEmpty())
        return -1;

    bool numeric = false;
    const int number = text.toInt(&numeric);
    if (numeric)
        return (number >= 0 && number <= 127) ? number : -1;

    int index = 0;
    int pitchClass = -1;
    switch (text.at(index).toUpper().toLatin1()) {
    case 'C': pitchClass = 0; break;
    case 'D': pitchClass = 2; break;
    case 'E': pitchClass = 4; break;
    case 'F': pitchClass = 5; break;
    case 'G': pitchClass = 7; break;
    case 'A': pitchClass = 9; break;
    case 'B': pitchClass = 11; break;
    default: return -1;
    }
    ++index;

    if (index < text.size()) {
        const QChar accidental = text.at(index);
        if (accidental == QLatin1Char('#') || accidental == QLatin1Char('s')
            || accidental == QLatin1Char('S')) {
            pitchClass = (pitchClass + 1) % 12;
            ++index;
        } else if (accidental == QLatin1Char('b') || accidental == QLatin1Char('B')) {
            pitchClass = (pitchClass + 11) % 12;
            ++index;
        }
    }

    int octave = 4;
    if (index < text.size()) {
        bool ok = false;
        const int parsed = text.mid(index).toInt(&ok);
        if (!ok)
            return -1;
        octave = parsed;
    }
    const int midi = (octave + 1) * 12 + pitchClass;
    return (midi >= 0 && midi <= 127) ? midi : -1;
}

uint8_t preferredScanCodeForNote(int midiNote)
{
    // Strict inverse of defaultLayout(): the label drawn on a piano key must be
    // the key that actually plays that note.  Any "closest row" heuristic here
    // makes the two disagree (C4 is played by ',' but used to be labelled 'Q').
    //
    // Two keys share a few notes (for example C4 on 'Q' and on ',').  Prefer
    // the home/QWERTY rows over the punctuation keys so the label is the one a
    // player would reach for, while still never inventing a key that does not
    // map to the note.
    const auto reachability = [](Qt::Key key) {
        switch (key) {
        case Qt::Key_Comma:
        case Qt::Key_Period:
        case Qt::Key_Slash:
        case Qt::Key_Semicolon:
        case Qt::Key_BracketLeft:
        case Qt::Key_BracketRight:
        case Qt::Key_Equal:
            return 1;   // punctuation: least preferred
        default:
            return 0;   // letters and digits first
        }
    };

    uint8_t best = 0;
    int bestRank = 99;
    for (auto it = defaultLayout().constBegin(); it != defaultLayout().constEnd(); ++it) {
        if (it.value() != midiNote)
            continue;
        const uint8_t scanCode = scanCodeForQtKey(it.key());
        if (scanCode == 0)
            continue;
        const int rank = reachability(it.key());
        if (rank < bestRank) {
            bestRank = rank;
            best = scanCode;
        }
    }
    return best;
}

const QMap<Qt::Key, int> &defaultLayout()
{
    static const QMap<Qt::Key, int> layout = [] {
        QMap<Qt::Key, int> map;
        // Lower octave, C3 = 48.
        const std::pair<Qt::Key, int> lower[] = {
            {Qt::Key_Z, 0}, {Qt::Key_S, 1}, {Qt::Key_X, 2}, {Qt::Key_D, 3},
            {Qt::Key_C, 4}, {Qt::Key_V, 5}, {Qt::Key_G, 6}, {Qt::Key_B, 7},
            {Qt::Key_H, 8}, {Qt::Key_N, 9}, {Qt::Key_J, 10}, {Qt::Key_M, 11},
            {Qt::Key_Comma, 12}, {Qt::Key_L, 13}, {Qt::Key_Period, 14},
            {Qt::Key_Semicolon, 15}, {Qt::Key_Slash, 16},
        };
        // Upper octave, C4 = 60.
        const std::pair<Qt::Key, int> upper[] = {
            {Qt::Key_Q, 0}, {Qt::Key_2, 1}, {Qt::Key_W, 2}, {Qt::Key_3, 3},
            {Qt::Key_E, 4}, {Qt::Key_R, 5}, {Qt::Key_5, 6}, {Qt::Key_T, 7},
            {Qt::Key_6, 8}, {Qt::Key_Y, 9}, {Qt::Key_7, 10}, {Qt::Key_U, 11},
            {Qt::Key_I, 12}, {Qt::Key_9, 13}, {Qt::Key_O, 14}, {Qt::Key_0, 15},
            {Qt::Key_P, 16}, {Qt::Key_BracketLeft, 17}, {Qt::Key_Equal, 18},
            {Qt::Key_BracketRight, 19},
        };
        for (const auto &[key, offset] : lower)
            map.insert(key, 48 + offset);
        for (const auto &[key, offset] : upper)
            map.insert(key, 60 + offset);
        return map;
    }();
    return layout;
}

int noteForQtKey(Qt::Key key, int baseOctave)
{
    const auto it = defaultLayout().find(key);
    if (it == defaultLayout().end())
        return -1;
    // The default table is anchored at C3/C4.  Shift by whole octaves.
    return it.value() + (baseOctave - 3) * 12;
}

} // namespace keys
