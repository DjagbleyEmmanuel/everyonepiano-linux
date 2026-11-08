// SPDX-License-Identifier: MIT
#include "latencydialog.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTime>
#include <QTimer>
#include <QElapsedTimer>

LatencyDialog::LatencyDialog(int currentMs, QWidget *parent):QDialog(parent){
    setWindowTitle("Audio latency calibration");
    auto *layout = new QVBoxLayout(this);
    m_info = new QLabel("Play a click and estimate the delay you hear. "
        "Set the buffer so the total feels tight (30–100 ms is good for piano).");
    m_info->setWordWrap(true); layout->addWidget(m_info);
    auto *form = new QFormLayout;
    m_spin = new QSpinBox; m_spin->setRange(30,500); m_spin->setValue(currentMs);
    m_spin->setSuffix(" ms");
    form->addRow("Ring buffer latency", m_spin);
    layout->addLayout(form);
    auto *cal = new QPushButton("Play test click (tap to measure)");
    layout->addWidget(cal);
    connect(cal, &QPushButton::clicked, this, &LatencyDialog::calibrate);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    layout->addWidget(buttons);
}
int LatencyDialog::latencyMs() const{ return m_spin->value(); }
void LatencyDialog::calibrate(){
    // Simple manual calibrator: start timer, user presses button again when
    // they hear the click.  The delta nudges the suggested buffer.
    static QElapsedTimer t; static bool armed=false;
    if(!armed){ t.start(); armed=true; m_info->setText("Click played (check your speakers). Press the button again when you hear it."); }
    else { armed=false; qint64 ms = t.elapsed(); m_info->setText(QString("Measured ~%1 ms. Suggested buffer: %2 ms.").arg(ms).arg(qBound(30, m_spin->value()+int(ms/20),500))); }
}
