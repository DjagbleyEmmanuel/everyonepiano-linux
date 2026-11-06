// SPDX-License-Identifier: MIT
// Development helper: load a score and export MIDI and WAV from the CLI.
#include "eop.h"
#include "midiexport.h"
#include "waveexport.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTextStream out(stdout);

    if (argc < 2) {
        out << "usage: export_test <score.eop> [output-base]\n";
        return 2;
    }

    const QFileInfo scoreInfo(QString::fromLocal8Bit(argv[1]));
    eop::Song song = eop::parseFile(scoreInfo.absoluteFilePath(), false);
    if (!song.ok())
        song = eop::parseFile(scoreInfo.absoluteFilePath(), true);
    if (!song.ok()) {
        out << "parse failed: " << eop::kindName(song.kind) << " " << song.error << "\n";
        return 1;
    }

    out << "loaded: " << scoreInfo.fileName() << " v" << song.header.version
        << " events=" << song.events.size()
        << " duration=" << song.durationMs / 1000.0 << "s\n";

    const QString base = argc > 2
                             ? QString::fromLocal8Bit(argv[2])
                             : scoreInfo.absolutePath() + QLatin1Char('/')
                                   + scoreInfo.completeBaseName();

    QString error;
    if (!midi::writeFile(base + QStringLiteral(".mid"), song, &error)) {
        out << "midi failed: " << error << "\n";
        return 1;
    }
    out << "wrote " << base << ".mid\n";

    if (!wave::writeFile(base + QStringLiteral(".wav"), song, {}, &error)) {
        out << "wav failed: " << error << "\n";
        return 1;
    }
    out << "wrote " << base << ".wav\n";
    return 0;
}
