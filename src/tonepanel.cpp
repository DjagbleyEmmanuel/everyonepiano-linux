// SPDX-License-Identifier: MIT
#include "tonepanel.h"

#include "audioengine.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

namespace {

struct Row {
    QLabel *label = nullptr;
    QSlider *slider = nullptr;
};

Row addRow(QFormLayout *form, const QString &title, int minimum, int maximum,
           int value, const QString &unit)
{
    auto *holder = new QWidget;
    auto *layout = new QHBoxLayout(holder);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(minimum, maximum);
    slider->setValue(value);

    auto *readout = new QLabel;
    readout->setObjectName(QStringLiteral("ValueLabel"));
    readout->setAlignment(Qt::AlignCenter);
    readout->setFixedWidth(64);
    readout->setText(QStringLiteral("%1%2").arg(value).arg(unit));

    layout->addWidget(slider, 1);
    layout->addWidget(readout);

    QObject::connect(slider, &QSlider::valueChanged, readout,
                     [readout, unit](int v) {
                         readout->setText(QStringLiteral("%1%2").arg(v).arg(unit));
                     });

    form->addRow(title, holder);
    return Row{readout, slider};
}

} // namespace

TonePanel::TonePanel(audio::AudioEngine *engine, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
{
    // Paint the themed panel background; otherwise the dialog falls back to
    // the platform palette and the themed (pale) labels become unreadable.
    setObjectName(QStringLiteral("ControlPanel"));
    setAttribute(Qt::WA_StyledBackground, true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(8);

    auto *hint = new QLabel(QStringLiteral(
        "Drag while playing — changes apply instantly to new notes and to the "
        "reverb/echo tail."));
    hint->setObjectName(QStringLiteral("SettingsHint"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(8);

    m_decay = addRow(form, QStringLiteral("Tone length"), 25, 400, 100,
                     QStringLiteral("%")).slider;
    m_release = addRow(form, QStringLiteral("Cut after release"), 5, 600, 30,
                       QStringLiteral(" ms")).slider;
    m_sustain = addRow(form, QStringLiteral("Hold while pressed"), 0, 95, 0,
                       QStringLiteral("%")).slider;
    m_brightness = addRow(form, QStringLiteral("Brightness"), 30, 220, 100,
                          QStringLiteral("%")).slider;
    m_detune = addRow(form, QStringLiteral("Chorus detune"), 0, 40, 0,
                      QStringLiteral(" ct")).slider;
    m_reverb = addRow(form, QStringLiteral("Reverb"), 0, 100, 0,
                      QStringLiteral("%")).slider;
    m_reverbSize = addRow(form, QStringLiteral("Room size"), 0, 100, 50,
                          QStringLiteral("%")).slider;
    m_echo = addRow(form, QStringLiteral("Echo"), 0, 100, 0,
                    QStringLiteral("%")).slider;
    m_echoTime = addRow(form, QStringLiteral("Echo spacing"), 40, 900, 220,
                        QStringLiteral(" ms")).slider;
    m_echoFeedback = addRow(form, QStringLiteral("Echo repeats"), 0, 85, 25,
                            QStringLiteral("%")).slider;

    root->addLayout(form);

    auto *buttons = new QHBoxLayout;
    auto *reset = new QPushButton(QStringLiteral("Reset"));
    auto *test = new QPushButton(QStringLiteral("Test note"));
    buttons->addWidget(reset);
    buttons->addStretch(1);
    buttons->addWidget(test);
    root->addLayout(buttons);

    connect(reset, &QPushButton::clicked, this, [this] {
        setTone(audio::PianoSynth::Tone{});
        apply();
    });
    connect(test, &QPushButton::clicked, this, &TonePanel::audition);

    for (QSlider *slider : {m_decay, m_release, m_sustain, m_brightness, m_detune,
                            m_reverb, m_reverbSize, m_echo, m_echoTime, m_echoFeedback}) {
        connect(slider, &QSlider::valueChanged, this, [this](int) {
            if (!m_updating)
                apply();
        });
    }

    setTone(m_engine ? m_engine->tone() : audio::PianoSynth::Tone{});
}

audio::PianoSynth::Tone TonePanel::tone() const
{
    audio::PianoSynth::Tone tone;
    tone.decayScale = m_decay->value() / 100.0;
    tone.releaseMs = m_release->value();
    tone.sustainLevel = m_sustain->value() / 100.0;
    tone.brightness = m_brightness->value() / 100.0;
    tone.detuneCents = m_detune->value();
    tone.reverbMix = m_reverb->value() / 100.0;
    tone.reverbSize = m_reverbSize->value() / 100.0;
    tone.echoMix = m_echo->value() / 100.0;
    tone.echoMs = m_echoTime->value();
    tone.echoFeedback = m_echoFeedback->value() / 100.0;
    return tone;
}

void TonePanel::setTone(const audio::PianoSynth::Tone &tone)
{
    m_updating = true;
    m_decay->setValue(qRound(tone.decayScale * 100.0));
    m_release->setValue(qRound(tone.releaseMs));
    m_sustain->setValue(qRound(tone.sustainLevel * 100.0));
    m_brightness->setValue(qRound(tone.brightness * 100.0));
    m_detune->setValue(qRound(tone.detuneCents));
    m_reverb->setValue(qRound(tone.reverbMix * 100.0));
    m_reverbSize->setValue(qRound(tone.reverbSize * 100.0));
    m_echo->setValue(qRound(tone.echoMix * 100.0));
    m_echoTime->setValue(qRound(tone.echoMs));
    m_echoFeedback->setValue(qRound(tone.echoFeedback * 100.0));
    m_updating = false;
}

void TonePanel::apply()
{
    if (m_engine)
        m_engine->setTone(tone());
}

void TonePanel::audition()
{
    if (!m_engine)
        return;
    m_engine->noteOn(60, 110);
    m_engine->noteOn(64, 96);
    m_engine->noteOn(67, 96);
    QTimer::singleShot(700, this, [this] {
        m_engine->noteOff(60);
        m_engine->noteOff(64);
        m_engine->noteOff(67);
    });
}
