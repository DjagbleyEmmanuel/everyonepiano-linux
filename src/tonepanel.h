// SPDX-License-Identifier: MIT
#pragma once

#include "pianosynth.h"

#include <QWidget>

class QLabel;
class QSlider;

namespace audio {
class AudioEngine;
}

// Live tone controls: every change is pushed to the audio engine immediately,
// so the sliders can be dragged while playing.
class TonePanel : public QWidget {
    Q_OBJECT
public:
    explicit TonePanel(audio::AudioEngine *engine, QWidget *parent = nullptr);

    audio::PianoSynth::Tone tone() const;
    void setTone(const audio::PianoSynth::Tone &tone);
    void audition();

private:
    void apply();

    audio::AudioEngine *m_engine = nullptr;
    bool m_updating = false;

    QSlider *m_decay = nullptr;
    QSlider *m_release = nullptr;
    QSlider *m_sustain = nullptr;
    QSlider *m_brightness = nullptr;
    QSlider *m_detune = nullptr;
    QSlider *m_reverb = nullptr;
    QSlider *m_reverbSize = nullptr;
    QSlider *m_echo = nullptr;
    QSlider *m_echoTime = nullptr;
    QSlider *m_echoFeedback = nullptr;
};
