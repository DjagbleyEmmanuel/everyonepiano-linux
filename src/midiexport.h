// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"

#include <QByteArray>
#include <QString>

namespace midi {

QByteArray encode(const eop::Song &song);
bool writeFile(const QString &path, const eop::Song &song, QString *error = nullptr);

} // namespace midi
