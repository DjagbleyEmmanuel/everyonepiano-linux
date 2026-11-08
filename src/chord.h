// SPDX-License-Identifier: MIT
#pragma once
#include <QSet>
#include <QString>
#include <QVector>

namespace music {

// Detect a chord from a set of MIDI notes.  Returns e.g. "C", "Am7", "F#dim",
// "G/B", or an empty string when no chord can be identified.
QString chordName(const QSet<int> &notes);
QString chordName(const QVector<int> &notes);
QString noteName(int midiNote);
QSet<int> scaleNotes(const QString &scaleId, int rootMidi = 60);

} // namespace music
