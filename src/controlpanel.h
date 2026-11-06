// SPDX-License-Identifier: MIT
#pragma once

#include <QWidget>

class QPushButton;
class StepperWidget;

// The compact performance panel: key, octave shifts, dynamics, sustain,
// speed and per-hand enable toggles.
class ControlPanel : public QWidget {
    Q_OBJECT
public:
    explicit ControlPanel(QWidget *parent = nullptr);

    void setTranspose(int semitones);
    void setLeftOctave(int octaves);
    void setRightOctave(int octaves);
    void setLeftDynamics(int value);
    void setRightDynamics(int value);
    void setSustain(bool left, bool right);
    void setSpeed(int percent);
    void setHands(bool left, bool right);
    void setMetronome(bool on, int bpm);

signals:
    void transposeChanged(int semitones);
    void leftOctaveChanged(int octaves);
    void rightOctaveChanged(int octaves);
    void leftDynamicsChanged(int value);
    void rightDynamicsChanged(int value);
    void sustainChanged(bool left, bool right);
    void speedChanged(int percent);
    void handsChanged(bool left, bool right);
    void metronomeChanged(bool on, int bpm);

private:
    void updateSustainLabel(QPushButton *button, bool on);

    StepperWidget *m_transpose = nullptr;
    StepperWidget *m_leftOctave = nullptr;
    StepperWidget *m_rightOctave = nullptr;
    StepperWidget *m_leftDynamics = nullptr;
    StepperWidget *m_rightDynamics = nullptr;
    StepperWidget *m_speed = nullptr;
    StepperWidget *m_bpm = nullptr;
    QPushButton *m_sustainLeft = nullptr;
    QPushButton *m_sustainRight = nullptr;
    QPushButton *m_handLeft = nullptr;
    QPushButton *m_handRight = nullptr;
    QPushButton *m_metronome = nullptr;

    bool m_sustainLeftValue = false;
    bool m_sustainRightValue = false;
    bool m_leftEnabled = true;
    bool m_rightEnabled = true;
    bool m_metronomeOn = false;
};
