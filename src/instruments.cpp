// SPDX-License-Identifier: MIT
#include "instruments.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>

#include <array>

namespace instruments {
namespace {

// The 128 General MIDI program names, in program order.
const std::array<const char *, 128> kGmNames = {
    "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano",
    "Honky-tonk Piano", "Electric Piano 1", "Electric Piano 2", "Harpsichord",
    "Clavinet", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba",
    "Xylophone", "Tubular Bells", "Dulcimer", "Drawbar Organ", "Percussive Organ",
    "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica",
    "Tango Accordion", "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)",
    "Electric Guitar (jazz)", "Electric Guitar (clean)", "Electric Guitar (muted)",
    "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass",
    "Electric Bass (finger)", "Electric Bass (pick)", "Fretless Bass",
    "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2", "Violin",
    "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings",
    "Orchestral Harp", "Timpani", "String Ensemble 1", "String Ensemble 2",
    "Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs",
    "Synth Voice", "Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet",
    "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
    "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn",
    "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute",
    "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina", "Lead 1 (square)",
    "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)", "Lead 5 (charang)",
    "Lead 6 (voice)", "Lead 7 (fifths)", "Lead 8 (bass + lead)", "Pad 1 (new age)",
    "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)", "Pad 5 (bowed)",
    "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)", "FX 1 (rain)",
    "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)", "FX 5 (brightness)",
    "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)", "Sitar", "Banjo",
    "Shamisen", "Koto", "Kalimba", "Bag pipe", "Fiddle", "Shanai", "Tinkle Bell",
    "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom",
    "Synth Drum", "Reverse Cymbal", "Guitar Fret Noise", "Breath Noise", "Seashore",
    "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot",
};

} // namespace

namespace {

struct ParsedIns {
    QVector<Bank> banks;
    QVector<DrumKit> drumKits;
};

ParsedIns parseBanks(QIODevice *device)
{
    QVector<Bank> result;
    QString section;
    QString previous;
    bool inPatchRegion = false;
    bool inNoteRegion = false;
    QVector<DrumKit> kits;
    QString kitBasedOn;

    auto addProgram = [&](int number, const QString &name) {
        if (number < 0 || number > 127 || name.isEmpty())
            return;
        for (const Bank &bank : result) {
            if (bank.name != section)
                continue;
            for (const Program &existing : bank.programs) {
                if (existing.number == number)
                    return;   // keep the first definition
            }
            break;
        }
        Bank *target = nullptr;
        for (Bank &bank : result) {
            if (bank.name == section) {
                target = &bank;
                break;
            }
        }
        if (!target) {
            result.append(Bank{section, {}});
            target = &result.last();
        }
        target->programs.append(Program{number, name, section});
    };

    while (!device->atEnd()) {
        QString line = QString::fromLatin1(device->readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char(';')))
            continue;

        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2).trimmed();
            previous.clear();
            continue;
        }
        if (line.startsWith(QLatin1Char('.'))) {
            // A .INS file interleaves patch lists with note/controller/NRPN
            // tables.  Only ".Patch Names" regions hold instruments; in every
            // other region the sections must not be treated as banks.
            inPatchRegion = line.compare(QStringLiteral(".Patch Names"),
                                         Qt::CaseInsensitive) == 0;
            inNoteRegion = line.compare(QStringLiteral(".Note Names"),
                                        Qt::CaseInsensitive) == 0;
            section.clear();
            kitBasedOn.clear();
            continue;
        }
        if (section.isEmpty())
            continue;

        if (inNoteRegion) {
            if (line.startsWith(QStringLiteral("BasedOn="), Qt::CaseInsensitive)) {
                kitBasedOn = line.mid(8).trimmed();
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0)
                continue;
            bool ok = false;
            const int note = line.left(eq).trimmed().toInt(&ok);
            const QString drum = line.mid(eq + 1).trimmed();
            if (!ok || note < 0 || note > 127 || drum.isEmpty())
                continue;
            DrumKit *kit = nullptr;
            for (DrumKit &existing : kits) {
                if (existing.name == section) {
                    kit = &existing;
                    break;
                }
            }
            if (!kit) {
                kits.append(DrumKit{section, {}});
                kit = &kits.last();
            }
            bool duplicate = false;
            for (const Program &n : kit->notes) {
                if (n.number == note) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate)
                kit->notes.append(Program{note, drum, section});
            continue;
        }

        if (!inPatchRegion)
            continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        bool ok = false;
        const int number = line.left(eq).trimmed().toInt(&ok);
        if (!ok)
            continue;   // controller / NRPN tables are not programs
        QString name = line.mid(eq + 1).trimmed();
        if (name.isEmpty())
            name = previous;
        else
            previous = name;
        addProgram(number, name);
    }

    // Only keep banks that actually describe programs.  Controller and NRPN
    // tables share the [section] syntax but list controllers, not patches.
    QVector<Bank> filtered;
    filtered.reserve(result.size());
    for (const Bank &bank : result) {
        if (!bank.programs.isEmpty())
            filtered.append(bank);
    }

    QVector<DrumKit> kitList;
    for (const DrumKit &kit : kits) {
        if (!kit.notes.isEmpty())
            kitList.append(kit);
    }

    return ParsedIns{filtered, kitList};
}

} // namespace

const QVector<Bank> &banks()
{
    static const QVector<Bank> all = [] {
        QVector<Bank> list;
        QFile file(QStringLiteral(":/instruments/gmgsxg.ins"));
        if (file.open(QIODevice::ReadOnly))
            list = parseBanks(&file).banks;
        if (list.isEmpty()) {
            // Fall back to General MIDI so the UI is never empty.
            list.append(Bank{QStringLiteral("General MIDI"), generalMidi()});
        }
        return list;
    }();
    return all;
}

const QVector<DrumKit> &drumKits()
{
    static const QVector<DrumKit> all = [] {
        QVector<DrumKit> list;
        QFile file(QStringLiteral(":/instruments/gmgsxg.ins"));
        if (file.open(QIODevice::ReadOnly))
            list = parseBanks(&file).drumKits;
        return list;
    }();
    return all;
}

const QVector<Program> &generalMidi()
{
    static const QVector<Program> programs = [] {
        QVector<Program> list;
        list.reserve(128);
        for (int i = 0; i < 128; ++i)
            list.append(Program{i, QString::fromLatin1(kGmNames[static_cast<size_t>(i)]),
                                QStringLiteral("General MIDI")});
        return list;
    }();
    return programs;
}

bool loadInsFile(const QString &path, QVector<Program> &programs, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    programs.clear();
    QString section;
    QString previous;
    bool inPatchNames = false;

    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char(';')))
            continue;

        // Section headers switch the meaning of what follows.
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2).trimmed();
            previous.clear();
            // ".Patch Names" is a directive line, not a bank.
            inPatchNames = section.compare(QStringLiteral(".Patch Names"), Qt::CaseInsensitive) == 0
                           || !section.isEmpty();
            continue;
        }
        if (line.startsWith(QLatin1Char('.'))) {
            inPatchNames = line.compare(QStringLiteral(".Patch Names"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inPatchNames || section.isEmpty())
            continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        bool ok = false;
        const int number = line.left(eq).trimmed().toInt(&ok);
        if (!ok || number < 0 || number > 127)
            continue;
        QString name = line.mid(eq + 1).trimmed();
        // Empty entries inherit the previous name.
        if (name.isEmpty())
            name = previous;
        else
            previous = name;
        if (name.isEmpty())
            continue;

        // Later banks would duplicate numbers; keep the first occurrence.
        bool duplicate = false;
        for (const Program &existing : programs) {
            if (existing.number == number && existing.bankName == section) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        programs.append(Program{number, name, section});
    }

    if (programs.isEmpty()) {
        if (error)
            *error = QStringLiteral("no patch names found");
        return false;
    }
    return true;
}

QStringList standardInsFiles()
{
    QStringList paths;
    const QStringList roots = {
        QStringLiteral("/usr/share/sounds/sf2"),
        QStringLiteral("/usr/share/sounds/sfz"),
        QStringLiteral("/usr/share/midi"),
        QStringLiteral("/usr/share/vmpk"),
        QDir::homePath() + QStringLiteral("/.local/share/sounds"),
    };
    for (const QString &root : roots) {
        const QDir dir(root);
        if (!dir.exists())
            continue;
        const QStringList found = dir.entryList({QStringLiteral("*.ins")}, QDir::Files, QDir::Name);
        for (const QString &name : found)
            paths << dir.absoluteFilePath(name);
    }
    return paths;
}

QStringList featuredPrograms()
{
    // The instruments people reach for first, in a sensible order.
    return {
        QStringLiteral("Acoustic Grand Piano"),
        QStringLiteral("Bright Acoustic Piano"),
        QStringLiteral("Electric Piano 1"),
        QStringLiteral("Honky-tonk Piano"),
        QStringLiteral("Harpsichord"),
        QStringLiteral("Celesta"),
        QStringLiteral("Music Box"),
        QStringLiteral("Vibraphone"),
        QStringLiteral("Marimba"),
        QStringLiteral("Church Organ"),
        QStringLiteral("Acoustic Guitar (nylon)"),
        QStringLiteral("Acoustic Guitar (steel)"),
        QStringLiteral("Violin"),
        QStringLiteral("Cello"),
        QStringLiteral("String Ensemble 1"),
        QStringLiteral("Choir Aahs"),
        QStringLiteral("Trumpet"),
        QStringLiteral("Flute"),
        QStringLiteral("Pad 2 (warm)"),
    };
}

} // namespace instruments
