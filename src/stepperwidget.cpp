// SPDX-License-Identifier: MIT
#include "stepperwidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

#include <algorithm>

StepperWidget::StepperWidget(int minimum, int maximum, int value, int step,
                             const QString &suffix, QWidget *parent)
    : QWidget(parent)
    , m_minimum(minimum)
    , m_maximum(maximum)
    , m_step(std::max(1, step))
    , m_value(std::clamp(value, minimum, maximum))
    , m_suffix(suffix)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    m_minus = new QPushButton(QStringLiteral("\u2212"));
    m_minus->setObjectName(QStringLiteral("StepButton"));
    m_minus->setFocusPolicy(Qt::NoFocus);
    m_minus->setAutoRepeat(true);
    m_minus->setAutoRepeatDelay(350);
    m_minus->setAutoRepeatInterval(60);

    m_valueLabel = new QLabel;
    m_valueLabel->setObjectName(QStringLiteral("ValueLabel"));
    m_valueLabel->setAlignment(Qt::AlignCenter);
    m_valueLabel->setMinimumWidth(56);

    m_plus = new QPushButton(QStringLiteral("+"));
    m_plus->setObjectName(QStringLiteral("StepButton"));
    m_plus->setFocusPolicy(Qt::NoFocus);
    m_plus->setAutoRepeat(true);
    m_plus->setAutoRepeatDelay(350);
    m_plus->setAutoRepeatInterval(60);

    layout->addWidget(m_minus);
    layout->addWidget(m_valueLabel, 1);
    layout->addWidget(m_plus);

    connect(m_minus, &QPushButton::clicked, this, [this] { change(-m_step); });
    connect(m_plus, &QPushButton::clicked, this, [this] { change(m_step); });

    refresh();
}

void StepperWidget::setFormatter(std::function<QString(int)> formatter)
{
    m_formatter = std::move(formatter);
    refresh();
}

void StepperWidget::setValue(int value)
{
    const int clamped = std::clamp(value, m_minimum, m_maximum);
    if (clamped == m_value)
        return;
    m_value = clamped;
    refresh();
}

void StepperWidget::change(int delta)
{
    const int next = std::clamp(m_value + delta, m_minimum, m_maximum);
    if (next == m_value)
        return;
    m_value = next;
    refresh();
    emit valueChanged(m_value);
}

void StepperWidget::refresh()
{
    if (m_formatter)
        m_valueLabel->setText(m_formatter(m_value));
    else
        m_valueLabel->setText(QString::number(m_value) + m_suffix);
    m_minus->setEnabled(m_value > m_minimum);
    m_plus->setEnabled(m_value < m_maximum);
}
