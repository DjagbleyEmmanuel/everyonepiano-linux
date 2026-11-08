// SPDX-License-Identifier: MIT
#pragma once
#include "eop.h"
#include <QObject>
#include <QSet>
#include <QString>
#include <QVector>

class PracticeManager : public QObject {
    Q_OBJECT
public:
    explicit PracticeManager(QObject *parent=nullptr);
    void setSong(const eop::Song &song);
    void setHandFilter(int hand); // 0 both,1 left,2 right
    void start(); void stop();
    bool active() const { return m_active; }
    QString status() const;
signals:
    void statusChanged(const QString &text);
    void expectedNotes(const QSet<int> &notes);
public slots:
    void onScoreNoteOn(int note); void onScoreNoteOff(int note);
    void onUserNoteOn(int note,int vel); void onUserNoteOff(int note);
    void onPosition(double ms);
private:
    eop::Song m_song;
    bool m_active=false; int m_handFilter=0;
    size_t m_next=0; QSet<int> m_expected; QSet<int> m_pressed;
    QVector<size_t> m_onIndices; // per event index precomputed filtered ons
    int m_correct=0, m_wrong=0, m_total=0;
};
