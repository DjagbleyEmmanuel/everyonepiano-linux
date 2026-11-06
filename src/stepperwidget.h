// SPDX-License-Identifier: MIT
#pragma once

#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;

// A minus / value / plus control with an integer range.
class StepperWidget : public QWidget {
    Q_OBJECT
public:
    StepperWidget(int minimum, int maximum, int value, int step,
                  const QString &suffix = QString(), QWidget *parent = nullptr);

    int value() const { return m_value; }
    void setValue(int value);
    void setFormatter(std::function<QString(int)> formatter);

signals:
    void valueChanged(int value);

private:
    void refresh();
    void change(int delta);

    QPushButton *m_minus = nullptr;
    QPushButton *m_plus = nullptr;
    QLabel *m_valueLabel = nullptr;
    int m_minimum;
    int m_maximum;
    int m_step;
    int m_value;
    QString m_suffix;
    std::function<QString(int)> m_formatter;
};
