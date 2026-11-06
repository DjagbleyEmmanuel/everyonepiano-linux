// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"

#include <QString>

namespace wave {

struct Options {
    int sampleRate = 44100;
    double tailSeconds = 2.5;
    float volume = 0.9f;
    int preset = 0;          // PianoSynth::Preset
    double tuning = 440.0;   // A4 in Hz
    // Playback transforms so the render matches the preview.
    int transpose = 0;
    int leftOctave = 0;
    int rightOctave = 0;
    int leftDynamics = 70;
    int rightDynamics = 100;
    bool leftHandEnabled = true;
    bool rightHandEnabled = true;
    double speed = 1.0;
};

bool writeFile(const QString &path, const eop::Song &song,
               const Options &options = {}, QString *error = nullptr);

} // namespace wave
