// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"

#include <QString>

namespace midi {

// Import a Standard MIDI File (type 0 / 1, PPQ or SMPTE division) as a
// playable score.  The result is an ordinary eop::Song with kind Valid and
// fromMidi set, so the existing waterfall/staff/playback machinery works
// unchanged.  Tempo changes, multiple tracks, running status and program
// changes are handled; controllers other than ticks are ignored.
bool parseFile(const QString &path, eop::Song &song, QString *error = nullptr);

} // namespace midi
