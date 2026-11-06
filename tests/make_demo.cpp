// SPDX-License-Identifier: MIT
// Generates the bundled public-domain demo score.
#include "eop.h"
#include "eopwriter.h"
#include "keymap.h"

#include <QDir>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>
#include <vector>

namespace {

uint8_t scanCodeForNote(int note)
{
    const uint8_t preferred = keys::preferredScanCodeForNote(note);
    if (preferred != 0)
        return preferred;
    return static_cast<uint8_t>(0x80 + (note & 0x7f));
}

struct Step {
    int note;
    double startBeat;
    double durationBeats;
};

} // namespace

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    const QString path = argc > 1
                             ? QString::fromLocal8Bit(argv[1])
                             : QStringLiteral("resources/demo/ode_to_joy.eop");

    const double tempo = 100.0;
    const double beatMs = 60000.0 / tempo;

    // "Ode to Joy" melody (Beethoven, public domain) with a simple bass.
    const int melody[] = {
        64, 64, 65, 67, 67, 65, 64, 62,
        60, 60, 62, 64, 64, 62, 62,
        64, 64, 65, 67, 67, 65, 64, 62,
        60, 60, 62, 64, 62, 60, 60,
    };
    const double durations[] = {
        1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1.5, 0.5, 2,
        1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1.5, 0.5, 2,
    };
    const int bass[] = {48, 48, 53, 48, 55, 48, 53, 48};

    std::vector<Step> steps;
    double beat = 0.0;
    for (size_t i = 0; i < sizeof(melody) / sizeof(melody[0]); ++i) {
        steps.push_back(Step{melody[i], beat, durations[i]});
        beat += durations[i];
    }
    const double totalBeats = beat;
    for (int bar = 0; bar < static_cast<int>(totalBeats / 4.0); ++bar) {
        steps.push_back(Step{bass[bar % 8], bar * 4.0, 3.6});
    }

    std::vector<eop::NoteEvent> events;
    for (const auto &step : steps) {
        const uint8_t scanCode = scanCodeForNote(step.note);
        eop::NoteEvent on;
        on.timeMs = step.startBeat * beatMs;
        on.status = 0x90;
        on.note = static_cast<uint8_t>(step.note);
        on.velocity = 96;
        on.channel = 0;
        on.scanCode = scanCode;
        events.push_back(on);

        eop::NoteEvent off;
        off.timeMs = on.timeMs + step.durationBeats * beatMs * 0.92;
        off.status = 0x80;
        off.note = on.note;
        off.velocity = 0;
        off.channel = 0;
        off.scanCode = scanCode;
        events.push_back(off);
    }
    std::sort(events.begin(), events.end(), [](const eop::NoteEvent &a, const eop::NoteEvent &b) {
        if (a.timeMs != b.timeMs)
            return a.timeMs < b.timeMs;
        return a.status < b.status;
    });

    eop::WriteOptions options;
    options.version = 301;
    options.tempo = static_cast<uint32_t>(tempo);
    options.numerator = 4;
    options.denominator = 4;
    options.title = QStringLiteral("Ode to Joy (demo)");
    options.author = QStringLiteral("Ludwig van Beethoven");

    QDir().mkpath(QFileInfo(path).absolutePath());
    QString error;
    if (!eop::writeFile(path, options, events, &error)) {
        out << "write failed: " << error << "\n";
        return 1;
    }

    const eop::Song song = eop::parseFile(path, false);
    out << "wrote " << path << " (" << QFileInfo(path).size() << " bytes)\n";
    out << "reparse: " << eop::kindName(song.kind) << " events=" << song.events.size()
        << " duration=" << song.durationMs / 1000.0 << "s"
        << " title=\"" << song.header.title << "\"\n";
    return song.ok() ? 0 : 1;
}
