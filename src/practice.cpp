// SPDX-License-Identifier: MIT
#include "practice.h"
#include <algorithm>

PracticeManager::PracticeManager(QObject *parent): QObject(parent){}
void PracticeManager::setSong(const eop::Song &s){ m_song=s; m_next=0; m_correct=m_wrong=m_total=0; }
void PracticeManager::setHandFilter(int h){ m_handFilter=h; }
void PracticeManager::start(){ m_active=true; m_next=0; emit statusChanged(status()); }
void PracticeManager::stop(){ m_active=false; emit statusChanged(status()); }
QString PracticeManager::status() const{
    if(!m_active) return "Practice off";
    double acc = m_total>0? 100.0*m_correct/m_total:100.0;
    return QStringLiteral("Practice: %1/%2 correct (%.0f%%) — waiting for %3 note(s)").arg(m_correct).arg(m_total).arg(acc).arg(m_expected.size());
}
void PracticeManager::onPosition(double ms){
    if(!m_active) return;
    while(m_next<m_song.events.size() && m_song.events[m_next].timeMs <= ms){
        auto &e=m_song.events[m_next];
        if(e.status==0x90){
            bool left = e.note<60;
            if(m_handFilter==0 || (m_handFilter==1&&left)||(m_handFilter==2&&!left)){
                m_expected.insert(e.note); m_total++;
            }
        }
        if(e.status==0x80){ /* ignore for wait model */ }
        ++m_next;
    }
    emit expectedNotes(m_expected);
    emit statusChanged(status());
}
void PracticeManager::onScoreNoteOn(int n){ Q_UNUSED(n); }
void PracticeManager::onScoreNoteOff(int n){ Q_UNUSED(n); }
void PracticeManager::onUserNoteOn(int note,int vel){
    Q_UNUSED(vel);
    if(!m_active) return;
    if(m_expected.contains(note)){ m_correct++; m_expected.remove(note); }
    else { m_wrong++; }
    emit expectedNotes(m_expected); emit statusChanged(status());
}
void PracticeManager::onUserNoteOff(int n){ Q_UNUSED(n); }
