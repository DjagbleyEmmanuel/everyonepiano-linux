// SPDX-License-Identifier: MIT
// Cakewalk .INS instrument definition reader.
//
// VMPK loads these files to present named instruments and banks.  The format is
// a small INI dialect:
//
//   .Patch Names
//   [General MIDI]
//   0=Acoustic Grand Piano
//   1=Bright Acoustic Piano
//   ...
//
// Blank values inherit the name from the row above, which is how alternate
// banks reuse the General MIDI names.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace instruments {

struct Program {
    int number = 0;      // 0..127
    QString name;
    QString bankName;    // the [section] the entry came from
};

struct Bank {
    QString name;
    QVector<Program> programs;
};

// Parse an .INS file.  Returns false and fills *error on failure.
bool loadInsFile(const QString &path, QVector<Program> &programs, QString *error = nullptr);

// Every sound bank in the bundled instrument database (General MIDI, Roland
// GS, Yamaha XG and variants), loaded from the compiled-in gmgsxg.ins.
const QVector<Bank> &banks();

// A drum kit: note number -> drum name.  These live in the ".Note Names"
// region of the file and describe a mapping, not a program list.
struct DrumKit {
    QString name;
    QVector<Program> notes;   // number = MIDI note, name = drum name
};

const QVector<DrumKit> &drumKits();

// Built-in General MIDI program names, used when no .INS file is available.
const QVector<Program> &generalMidi();

// Instrument definition files found in the usual places.
QStringList standardInsFiles();

// Instruments a music cat would actually use, curated from GM.
QStringList featuredPrograms();

} // namespace instruments
