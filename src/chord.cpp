// SPDX-License-Identifier: MIT
#include "chord.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <QMap>
#include <QVector>
#include <QString>

namespace music {
namespace {
const char *kPitchClassNames[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
struct ChordType { QString suffix; QVector<int> intervals; };
} // namespace

QString noteName(int midiNote)
{
    int pc = ((midiNote % 12) + 12) % 12;
    int octave = midiNote / 12 - 1;
    return QStringLiteral("%1%2").arg(kPitchClassNames[pc]).arg(octave);
}

QSet<int> scaleNotes(const QString &scaleId, int rootMidi)
{
    QMap<QString, QVector<int>> scales{
        {"c_major", {0,2,4,5,7,9,11}},
        {"a_minor", {0,2,3,5,7,8,10}},
        {"pent",    {0,2,4,7,9}},
        {"blues",   {0,3,5,6,7,10}},
        {"dorian",  {0,2,3,5,7,9,10}},
        {"mixolyd", {0,2,4,5,7,9,10}},
        {"lydian",  {0,2,4,6,7,9,11}},
        {"major_tonic", {0,2,4,5,7,9,11}},
    };
    // For pent/blues roots other than C we transpose relative to root class.
    int rootPc = ((rootMidi % 12) + 12) % 12;
    QVector<int> steps = scales.value(scaleId, {0,2,4,5,7,9,11});
    QSet<int> out;
    for (int n = 0; n < 128; ++n) {
        int pc = ((n % 12)+12)%12;
        int rel = ((pc - rootPc)+12)%12;
        if (steps.contains(rel)) out.insert(n);
    }
    Q_UNUSED(rootMidi);
    return out;
}

QString chordName(const QVector<int> &notesIn)
{
    QSet<int> pcs;
    int bass = -1;
    for (int n : notesIn) {
        int pc = ((n % 12)+12)%12;
        pcs.insert(pc);
        if (bass < 0 || n < bass) bass = n;
    }
    if (pcs.size() < 3) return {};
    // try every pc as root
    const QVector<ChordType> types{
        {"", {0,4,7}},
        {"m", {0,3,7}},
        {"dim", {0,3,6}},
        {"aug", {0,4,8}},
        {"sus2", {0,2,7}},
        {"sus4", {0,5,7}},
        {"7", {0,4,7,10}},
        {"maj7", {0,4,7,11}},
        {"m7", {0,3,7,10}},
        {"mMaj7", {0,3,7,11}},
        {"m7b5", {0,3,6,10}},
        {"dim7", {0,3,6,9}},
        {"maj9", {0,4,7,11,14}},
        {"m9", {0,3,7,10,14}},
        {"add9", {0,4,7,14}},
        {"6", {0,4,7,9}},
        {"m6", {0,3,7,9}},
    };
    for (int root : pcs) {
        for (auto &t : types) {
            QSet<int> want;
            for (int iv : t.intervals) want.insert(((root+iv)%12+12)%12);
            // exact match or subset with 7th omitted for 7 chords
            if (want == pcs || (want.size()==pcs.size()+1 && [&]{ for(int w: want) if(!pcs.contains(w)) {} return true; }() && [&]{
                // allow missing 5th
                for (int w: want) if (!pcs.contains(w) && w != (root+7)%12) return false; return true;
            }())) {
                QString name = QStringLiteral("%1%2").arg(kPitchClassNames[root]).arg(t.suffix);
                int bassPc = ((bass%12)+12)%12;
                if (bassPc != root && bassPc != ((root+7)%12) && pcs.contains(bassPc))
                    name += QStringLiteral("/%1").arg(kPitchClassNames[bassPc]);
                return name;
            }
        }
    }
    // fallback: root + power chord
    int rootPc = *pcs.begin();
    // find best root = lowest pc that has 7 above
    for (int r : pcs) if (pcs.contains((r+7)%12)) { rootPc = r; break; }
    return QStringLiteral("%1 (power)").arg(kPitchClassNames[rootPc]);
}

QString chordName(const QSet<int> &notes)
{
    QVector<int> v(notes.begin(), notes.end());
    std::sort(v.begin(), v.end());
    return chordName(v);
}

} // namespace music
