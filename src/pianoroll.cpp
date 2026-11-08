// SPDX-License-Identifier: MIT
#include "pianoroll.h"
#include "theme.h"
#include <QPainter>
#include <QMouseEvent>

PianoRollWidget::PianoRollWidget(QWidget *parent): QWidget(parent){ setMinimumHeight(140); setMouseTracking(true); }

void PianoRollWidget::setSong(const eop::Song &song){ m_song=song; m_duration = m_song.durationMs>0? m_song.durationMs:1; update(); }
void PianoRollWidget::setPosition(double ms){ m_position=ms; update(); }

void PianoRollWidget::paintEvent(QPaintEvent *event){
    QPainter p(this);
    auto col = theme::widgetColors("dark");
    p.fillRect(rect(), col.backgroundBottom);
    p.setPen(col.grid);
    for(int i=1;i<4;i++){ int y=rect().height()*i/4; p.drawLine(0,y,width(),y); }
    if(!m_song.ok()){ p.setPen(col.labelDim); p.drawText(rect(), Qt::AlignCenter, "No score loaded"); return; }
    double dur = m_duration;
    int w = width(), h = height()-24;
    for(auto &e: m_song.events){
        if(e.status!=0x90) continue;
        double x = e.timeMs/dur*w;
        double y = (127 - e.note)/128.0*h;
        double nw = std::max(2.0, 0.02*w);
        p.fillRect(int(x), int(y), int(nw), 5, col.accent);
    }
    double px = m_position/dur*w;
    p.setPen(QPen(col.playhead,2)); p.drawLine(int(px),0,int(px),height());
}

void PianoRollWidget::mousePressEvent(QMouseEvent *event){
    if(m_duration>0) emit seekRequested(event->pos().x()/double(width())*m_duration);
}
