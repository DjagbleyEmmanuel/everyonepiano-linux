// SPDX-License-Identifier: MIT
#pragma once
#include <QDialog>
class QSpinBox; class QLabel;

class LatencyDialog : public QDialog {
    Q_OBJECT
public:
    explicit LatencyDialog(int currentMs, QWidget *parent=nullptr);
    int latencyMs() const;
private slots:
    void calibrate();
private:
    QSpinBox *m_spin;
    QLabel *m_info;
};
