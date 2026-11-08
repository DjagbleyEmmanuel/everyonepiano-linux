// SPDX-License-Identifier: MIT
#pragma once
#include "eop.h"
#include <QWidget>

class PianoRollWidget : public QWidget {
    Q_OBJECT
public:
    explicit PianoRollWidget(QWidget *parent=nullptr);
    void setSong(const eop::Song &song);
    void setPosition(double ms);
signals:
    void seekRequested(double ms);
protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
private:
    eop::Song m_song;
    double m_position = 0.0;
    double m_duration = 1.0;
};
