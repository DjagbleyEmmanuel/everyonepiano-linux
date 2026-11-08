// SPDX-License-Identifier: MIT
#include "midilearn.h"
#include <QSettings>

MidiLearn::MidiLearn(QObject *parent):QObject(parent){ load(); }
void MidiLearn::setMapping(const QString &id,int cc){ m_map[id]=cc; }
int MidiLearn::mapping(const QString &id) const{ return m_map.value(id,-1); }
QMap<QString,int> MidiLearn::mappings() const{ return m_map; }
void MidiLearn::load(){ QSettings s; s.beginGroup("midilearn"); for(auto &k: s.allKeys()) m_map[k]=s.value(k).toInt(); }
void MidiLearn::save(){ QSettings s; s.beginGroup("midilearn"); for(auto it=m_map.begin();it!=m_map.end();++it) s.setValue(it.key(),it.value()); }
void MidiLearn::beginLearn(const QString &id){ m_learning=id; }
void MidiLearn::cancelLearn(){ m_learning.clear(); }
bool MidiLearn::feedController(int cc,int value,QString *out, int *outV){
    if(m_learning.isEmpty()) return false;
    m_map[m_learning]=cc; QString id=m_learning; m_learning.clear(); save();
    if(out) *out=id; if(outV) *outV=value;
    emit learned(id,cc);
    return true; // consumed as learn, still should apply? caller applies value too
}
QStringList MidiLearn::controlIds(){
    return {"volume","decay","release","brightness","reverb","echo","sustain","modwheel","transpose","octave_roles"};
}
QString MidiLearn::controlLabel(const QString &id){
    QMap<QString,QString> m{{"volume","Volume"},{"decay","Tone length"},{"release","Cut after release"},{"brightness","Brightness"},{"reverb","Reverb"},{"echo","Echo"},{"sustain","Sustain level"},{"modwheel","Mod wheel (vibrato)"},{"transpose","Transpose"},{"octave_roles","Master octave"}};
    return m.value(id,id);
}
