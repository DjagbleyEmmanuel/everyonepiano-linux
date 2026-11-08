// SPDX-License-Identifier: MIT
#pragma once
#include "pianosynth.h"
#include <QWidget>
class QLabel; class QSlider; class QCheckBox; class QComboBox;
namespace audio { class AudioEngine; }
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
    QSlider *m_decay=nullptr,*m_release=nullptr,*m_sustain=nullptr,*m_brightness=nullptr,*m_detune=nullptr,*m_reverb=nullptr,*m_reverbSize=nullptr,*m_echo=nullptr,*m_echoTime=nullptr,*m_echoFeedback=nullptr;
    QSlider *m_eqLow=nullptr,*m_eqMid=nullptr,*m_eqHigh=nullptr;
    QCheckBox *m_resonance=nullptr;
    QComboBox *m_presets=nullptr;
};
