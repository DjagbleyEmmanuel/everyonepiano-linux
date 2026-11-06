// SPDX-License-Identifier: MIT
// Round-trip test: parse -> encode (v201/v301) -> parse, compare events.
#include "eop.h"
#include "eopwriter.h"

#include <QDir>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Flat {
    double timeMs;
    int status;
    int note;
    int velocity;
    int scanCode;
};

std::vector<Flat> flatten(const eop::Song &song)
{
    std::vector<Flat> result;
    result.reserve(song.events.size());
    for (const auto &event : song.events) {
        result.push_back(Flat{event.timeMs, event.status, event.note,
                              event.velocity, event.scanCode});
    }
    std::sort(result.begin(), result.end(), [](const Flat &a, const Flat &b) {
        if (a.timeMs != b.timeMs)
            return a.timeMs < b.timeMs;
        if (a.status != b.status)
            return a.status < b.status;
        if (a.note != b.note)
            return a.note < b.note;
        return a.scanCode < b.scanCode;
    });
    return result;
}

bool same(const eop::Song &a, const eop::Song &b, QString &why)
{
    const auto left = flatten(a);
    const auto right = flatten(b);
    if (left.size() != right.size()) {
        why = QStringLiteral("event count %1 != %2").arg(left.size()).arg(right.size());
        return false;
    }
    for (size_t i = 0; i < left.size(); ++i) {
        if (std::abs(left[i].timeMs - right[i].timeMs) > 0.01) {
            why = QStringLiteral("event %1 time %2 != %3")
                      .arg(i).arg(left[i].timeMs).arg(right[i].timeMs);
            return false;
        }
        if (left[i].status != right[i].status || left[i].note != right[i].note
            || left[i].velocity != right[i].velocity
            || left[i].scanCode != right[i].scanCode) {
            why = QStringLiteral("event %1 differs").arg(i);
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QTextStream out(stdout);
    if (argc < 2) {
        out << "usage: eop-roundtrip <file-or-directory>...\n";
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

    int passed = 0;
    int failed = 0;
    for (const QString &path : paths) {
        eop::Song original = eop::parseFile(path, false);
        if (!original.ok())
            original = eop::parseFile(path, true);
        const QString name = QFileInfo(path).fileName();
        if (!original.ok()) {
            out << "SKIP  " << name << " (" << eop::kindName(original.kind) << ")\n";
            continue;
        }

        bool ok = true;
        QString detail;
        for (uint32_t version : {201u, 301u}) {
            eop::WriteOptions options;
            options.version = version;
            options.tempo = original.header.tempo;
            options.numerator = original.header.numerator;
            options.denominator = original.header.denominator;
            options.title = original.header.title;
            options.author = original.header.author;
            const QByteArray encoded = eop::encode(options, original.events);
            const eop::Song decoded = eop::parse(encoded, false);
            if (!decoded.ok()) {
                ok = false;
                detail = QStringLiteral("v%1 reparse failed: %2 %3")
                             .arg(version)
                             .arg(eop::kindName(decoded.kind), decoded.error);
                break;
            }
            if (!same(original, decoded, detail)) {
                ok = false;
                detail = QStringLiteral("v%1 %2").arg(version).arg(detail);
                break;
            }
        }
        if (ok) {
            ++passed;
            out << "PASS  " << name << "\n";
        } else {
            ++failed;
            out << "FAIL  " << name << "  " << detail << "\n";
        }
    }
    out << "\npassed=" << passed << " failed=" << failed << " total=" << paths.size() << "\n";
    return failed == 0 ? 0 : 1;
}
