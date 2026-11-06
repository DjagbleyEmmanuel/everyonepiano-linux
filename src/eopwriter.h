// SPDX-License-Identifier: MIT
// Encoder for .eop scores (v201 and v301 containers).
#pragma once

#include "eop.h"

#include <QByteArray>
#include <QString>

#include <map>
#include <vector>

namespace eop {

struct WriteOptions {
    uint32_t version = 301; // 201 or 301
    uint32_t tempo = 96;
    uint32_t numerator = 4;
    uint32_t denominator = 4;
    QString title;
    QString author;
};

// Build a complete, XOR-obfuscated .eop file from note events.
// The keyboard mapping is derived from each event's scan code.
QByteArray encode(const WriteOptions &options, const std::vector<NoteEvent> &events);

// Atomically write an .eop file. Returns false and sets *error on failure.
bool writeFile(const QString &path, const WriteOptions &options,
               const std::vector<NoteEvent> &events, QString *error = nullptr);

} // namespace eop
