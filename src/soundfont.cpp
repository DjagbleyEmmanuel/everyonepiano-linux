// SPDX-License-Identifier: MIT
#include "soundfont.h"
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QRegularExpression>

SoundFontLoader::SoundFontLoader(QObject *parent):QObject(parent){}

QVector<SoundFontLoader::SfzRegion> SoundFontLoader::parseSfz(const QString &path) const {
    QVector<SfzRegion> out;
    QFile f(path); if(!f.open(QIODevice::ReadOnly|QIODevice::Text)) return out;
    QTextStream ts(&f);
    SfzRegion cur;
    while(!ts.atEnd()){
        QString line = ts.readLine().trimmed();
        if(line.startsWith("key_range=")){
            auto m = QRegularExpression("(\\d+)-(\\d+)").match(line);
            if(m.hasMatch()){ cur.keyLo=m.captured(1).toInt(); cur.keyHi=m.captured(2).toInt(); }
        } else if(line.startsWith("sample=")){
            cur.sample = line.mid(7).trimmed();
            out.append(cur); cur = SfzRegion{};
        } else if(line.startsWith("amplitude=")){
            cur.amplitude = line.mid(10).toDouble();
        }
    }
    return out;
}
bool SoundFontLoader::loadSfz(const QString &path, QString *error){
    auto regions = parseSfz(path);
    if(regions.isEmpty()){ if(error) *error="No regions in SFZ"; return false; }
    m_instruments.append(path);
    return true;
}
bool SoundFontLoader::loadSf2(const QString &path, QString *error){
    QFile f(path); if(!f.open(QIODevice::ReadOnly)){ if(error)*error="Cannot open SF2"; return false; }
    QByteArray data = f.readAll(); f.close();
    if(data.size()<44 || data.left(4)!="RIFF" || data.mid(8,4)!="sfbk"){ if(error)*error="Not an SF2 file (RIFF/sfbk)"; return false; }
    // Very small check: look for phdr chunk
    if(!data.contains("phdr") && !data.contains("shdr")){ if(error)*error="SF2 missing phdr/shdr"; return false; }
    m_instruments.append(path);
    return true;
}
QStringList SoundFontLoader::instruments() const{ return m_instruments; }
