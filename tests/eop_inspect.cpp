// SPDX-License-Identifier: MIT
// eop-inspect: dump the parsed structure of .eop files.
#include "eop.h"

#include <QDir>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    if (argc < 2) {
        out << "usage: eop-inspect <file-or-directory>...\n";
        return 2;
    }

    QStringList paths;
    for (int i = 1; i < argc; ++i) {
        const QFileInfo info(QString::fromLocal8Bit(argv[i]));
        if (info.isDir()) {
            const auto entries = QDir(info.absoluteFilePath())
                                     .entryInfoList({QStringLiteral("*.eop")}, QDir::Files,
                                                    QDir::Name);
            for (const auto &entry : entries)
                paths << entry.absoluteFilePath();
        } else {
            paths << info.absoluteFilePath();
        }
    }

    int valid = 0;
    int failed = 0;
    for (const QString &path : paths) {
        const eop::Song song = eop::parseFile(path);
        const QString name = QFileInfo(path).fileName();
        if (!song.ok()) {
            ++failed;
            out << "FAIL  " << name << "  [" << eop::kindName(song.kind) << "] "
                << song.error << "\n";
            continue;
        }
        ++valid;
        int ons = 0;
        int offs = 0;
        for (const auto &event : song.events)
            (event.isNoteOn() ? ons : offs)++;
        out << QStringLiteral("OK    %1  v%2  \"%3\" / \"%4\"  events=%5 (on=%6 off=%7) "
                              "dur=%8s maps=%9 warn=%10")
                   .arg(name, -40)
                   .arg(song.header.version)
                   .arg(song.header.title)
                   .arg(song.header.author)
                   .arg(song.events.size())
                   .arg(ons)
                   .arg(offs)
                   .arg(song.durationMs / 1000.0, 0, 'f', 2)
                   .arg(song.mappings.size())
                   .arg(song.warnings.size())
            << "\n";
        out.flush();
    }
    out << "\nvalid=" << valid << " failed=" << failed << " total=" << paths.size() << "\n";
    return failed == 0 ? 0 : 1;
}
