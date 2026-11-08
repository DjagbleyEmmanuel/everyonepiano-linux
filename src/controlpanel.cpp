// SPDX-License-Identifier: MIT
#include "controlpanel.h"
#include "keymap.h"
#include "stepperwidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QLabel *makeRowLabel(const QString &text, int width = 80)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("PanelLabel"));
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setFixedWidth(width);
    return label;
}

QLabel *makeHandTag(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("PanelLabel"));
    label->setAlignment(Qt::AlignCenter);
    label->setFixedWidth(14);
    return label;
}

QWidget *makeHandGroup(const QString &tag, QWidget *control)
{
    auto *group = new QWidget;
    auto *layout = new QHBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    layout->addWidget(makeHandTag(tag));
    layout->addWidget(control, 1);
    return group;
}

QHBoxLayout *makeRow(QVBoxLayout *column, QWidget *label)
{
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    row->addWidget(label);
    column->addLayout(row);
    return row;
}

} // namespace

ControlPanel::ControlPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ControlPanel"));

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(14, 10, 14, 10);
    column->setSpacing(7);

    // Key / transpose.
    {
        auto *keyLabel = makeRowLabel(QStringLiteral("Key"));
        keyLabel->setToolTip(QStringLiteral("Semitone transpose"));
        auto *row = makeRow(column, keyLabel);
        m_transpose = new StepperWidget(-12, 12, 0, 1);
        m_transpose->setFormatter([](int value) {
            const int pitchClass = ((value % 12) + 12) % 12;
            return QStringLiteral("1 = %1 (%2)")
                .arg(keys::pitchClassName(pitchClass))
                .arg(value);
        });
        row->addWidget(m_transpose, 1);
    }

    // Octave shift, per hand.
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Octave")));
        m_leftOctave = new StepperWidget(-2, 2, 0, 1);
        m_rightOctave = new StepperWidget(-2, 2, 0, 1);
        row->addWidget(makeHandGroup(QStringLiteral("L"), m_leftOctave), 1);
        row->addWidget(makeHandGroup(QStringLiteral("R"), m_rightOctave), 1);
    }

    // Dynamics, per hand.
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Dynamics")));
        m_leftDynamics = new StepperWidget(0, 127, 70, 5);
        m_rightDynamics = new StepperWidget(0, 127, 100, 5);
        row->addWidget(makeHandGroup(QStringLiteral("L"), m_leftDynamics), 1);
        row->addWidget(makeHandGroup(QStringLiteral("R"), m_rightDynamics), 1);
    }

    // Sustain, per hand.
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Sustain")));
        m_sustainLeft = new QPushButton(QStringLiteral("OFF"));
        m_sustainLeft->setObjectName(QStringLiteral("SustainButton"));
        m_sustainLeft->setCheckable(true);
        m_sustainLeft->setFocusPolicy(Qt::NoFocus);
        m_sustainRight = new QPushButton(QStringLiteral("OFF"));
        m_sustainRight->setObjectName(QStringLiteral("SustainButton"));
        m_sustainRight->setCheckable(true);
        m_sustainRight->setFocusPolicy(Qt::NoFocus);
        row->addWidget(makeHandGroup(QStringLiteral("L"), m_sustainLeft), 1);
        row->addWidget(makeHandGroup(QStringLiteral("R"), m_sustainRight), 1);
    }

    // Speed, metronome and hand enable toggles.
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Speed")));
        m_speed = new StepperWidget(50, 200, 100, 5, QStringLiteral("%"));
        row->addWidget(m_speed, 2);
        row->addSpacing(4);

        auto *handsLabel = makeRowLabel(QStringLiteral("Hands"), 44);
        row->addWidget(handsLabel);
        m_handLeft = new QPushButton(QStringLiteral("L"));
        m_handLeft->setObjectName(QStringLiteral("HandButton"));
        m_handLeft->setCheckable(true);
        m_handLeft->setChecked(true);
        m_handLeft->setFocusPolicy(Qt::NoFocus);
        m_handLeft->setToolTip(QStringLiteral("Play left hand"));
        row->addWidget(m_handLeft);
        m_handRight = new QPushButton(QStringLiteral("R"));
        m_handRight->setObjectName(QStringLiteral("HandButton"));
        m_handRight->setCheckable(true);
        m_handRight->setChecked(true);
        m_handRight->setFocusPolicy(Qt::NoFocus);
        m_handRight->setToolTip(QStringLiteral("Play right hand"));
        row->addWidget(m_handRight);
    }

    // Metronome and tempo.
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Metronome")));
        m_metronome = new QPushButton(QStringLiteral("OFF"));
        m_metronome->setObjectName(QStringLiteral("SustainButton"));
        m_metronome->setCheckable(true);
        m_metronome->setFocusPolicy(Qt::NoFocus);
        m_metronome->setToolTip(QStringLiteral("Metronome click (F9)"));
        row->addWidget(m_metronome, 1);
        row->addSpacing(4);
        m_bpm = new StepperWidget(40, 240, 96, 1, QStringLiteral(" BPM"));
        row->addWidget(m_bpm, 2);
    }
    // Master octave + AB loop
    {
        auto *row = makeRow(column, makeRowLabel(QStringLiteral("Master")));
        m_masterOctave = new StepperWidget(-3, 3, 0, 1);
        row->addWidget(m_masterOctave, 1);
        row->addSpacing(4);
        m_abA = new QPushButton("A"); m_abA->setCheckable(true); m_abA->setFocusPolicy(Qt::NoFocus);
        m_abB = new QPushButton("B"); m_abB->setCheckable(true); m_abB->setFocusPolicy(Qt::NoFocus);
        m_abClear = new QPushButton("Clear"); m_abClear->setFocusPolicy(Qt::NoFocus);
        m_abLabel = new QLabel("—");
        row->addWidget(m_abA); row->addWidget(m_abB); row->addWidget(m_abClear); row->addWidget(m_abLabel);
    }

    column->addStretch(1);

    connect(m_transpose, &StepperWidget::valueChanged,
            this, &ControlPanel::transposeChanged);
    connect(m_leftOctave, &StepperWidget::valueChanged,
            this, &ControlPanel::leftOctaveChanged);
    connect(m_rightOctave, &StepperWidget::valueChanged,
            this, &ControlPanel::rightOctaveChanged);
    connect(m_leftDynamics, &StepperWidget::valueChanged,
            this, &ControlPanel::leftDynamicsChanged);
    connect(m_rightDynamics, &StepperWidget::valueChanged,
            this, &ControlPanel::rightDynamicsChanged);
    connect(m_speed, &StepperWidget::valueChanged,
            this, &ControlPanel::speedChanged);

    connect(m_sustainLeft, &QPushButton::toggled, this, [this](bool on) {
        m_sustainLeftValue = on;
        updateSustainLabel(m_sustainLeft, on);
        emit sustainChanged(m_sustainLeftValue, m_sustainRightValue);
    });
    connect(m_sustainRight, &QPushButton::toggled, this, [this](bool on) {
        m_sustainRightValue = on;
        updateSustainLabel(m_sustainRight, on);
        emit sustainChanged(m_sustainLeftValue, m_sustainRightValue);
    });
    connect(m_handLeft, &QPushButton::toggled, this, [this](bool on) {
        m_leftEnabled = on;
        emit handsChanged(m_leftEnabled, m_rightEnabled);
    });
    connect(m_handRight, &QPushButton::toggled, this, [this](bool on) {
        m_rightEnabled = on;
        emit handsChanged(m_leftEnabled, m_rightEnabled);
    });
    connect(m_metronome, &QPushButton::toggled, this, [this](bool on) {
        m_metronomeOn = on;
        updateSustainLabel(m_metronome, on);
        emit metronomeChanged(m_metronomeOn, m_bpm->value());
    });
    connect(m_bpm, &StepperWidget::valueChanged, this, [this](int bpm) {
        emit metronomeChanged(m_metronomeOn, bpm);
    });
    connect(m_masterOctave, &StepperWidget::valueChanged, this, [this](int v){ emit masterOctaveChanged(v); });
    connect(m_abA, &QPushButton::clicked, this, [this]{ emit abSetA(-1); });
    connect(m_abB, &QPushButton::clicked, this, [this]{ emit abSetB(-1); });
    connect(m_abClear, &QPushButton::clicked, this, [this]{ emit abClear(); if(m_abLabel) m_abLabel->setText("—"); });
}

void ControlPanel::updateSustainLabel(QPushButton *button, bool on)
{
    button->setText(on ? QStringLiteral("ON") : QStringLiteral("OFF"));
}

void ControlPanel::setTranspose(int semitones)
{
    m_transpose->setValue(semitones);
}

void ControlPanel::setLeftOctave(int octaves)
{
    m_leftOctave->setValue(octaves);
}

void ControlPanel::setRightOctave(int octaves)
{
    m_rightOctave->setValue(octaves);
}

void ControlPanel::setLeftDynamics(int value)
{
    m_leftDynamics->setValue(value);
}

void ControlPanel::setRightDynamics(int value)
{
    m_rightDynamics->setValue(value);
}

void ControlPanel::setSustain(bool left, bool right)
{
    m_sustainLeft->blockSignals(true);
    m_sustainRight->blockSignals(true);
    m_sustainLeft->setChecked(left);
    m_sustainRight->setChecked(right);
    m_sustainLeft->blockSignals(false);
    m_sustainRight->blockSignals(false);
    m_sustainLeftValue = left;
    m_sustainRightValue = right;
    updateSustainLabel(m_sustainLeft, left);
    updateSustainLabel(m_sustainRight, right);
}

void ControlPanel::setSpeed(int percent)
{
    m_speed->setValue(percent);
}

void ControlPanel::setHands(bool left, bool right)
{
    m_handLeft->blockSignals(true);
    m_handRight->blockSignals(true);
    m_handLeft->setChecked(left);
    m_handRight->setChecked(right);
    m_handLeft->blockSignals(false);
    m_handRight->blockSignals(false);
    m_leftEnabled = left;
    m_rightEnabled = right;
}

void ControlPanel::setMasterOctave(int oct){ if(m_masterOctave) m_masterOctave->setValue(oct); }
void ControlPanel::setAbLoop(double a,double b){ if(m_abLabel) m_abLabel->setText(QString::number(a)+"--"+QString::number(b)); }
void ControlPanel::setMetronome(bool on, int bpm)
{
    m_metronome->blockSignals(true);
    m_bpm->blockSignals(true);
    m_metronome->setChecked(on);
    m_bpm->setValue(bpm);
    m_metronome->blockSignals(false);
    m_bpm->blockSignals(false);
    m_metronomeOn = on;
    updateSustainLabel(m_metronome, on);
}

// masterOctave signal emits from UI wiring in MainWindow
