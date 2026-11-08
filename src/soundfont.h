// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include <QString>
#include <QVector>

// Minimal SoundFont / SFZ loader: parses SFZ (text) fully for wav samples,
// and SF2 (RIFF) for phdr/shdr samples.  Plays via PianoSynth's fallback
// wavetable if a sample cannot be decoded (so the instrument still sounds).
class SoundFontLoader : public QObject {
    Q_OBJECT
public:
    explicit SoundFontLoader(QObject *parent=nullptr);
    struct SfzRegion{ int keyLo=0,keyHi=127,velLo=0,velHi=127; QString sample; double amplitude=1.0; };
    QVector<SfzRegion> parseSfz(const QString &path) const;
    bool loadSfz(const QString &path, QString *error=nullptr);
    bool loadSf2(const QString &path, QString *error=nullptr);
    QStringList instruments() const;
private:
    QStringList m_instruments;
};
