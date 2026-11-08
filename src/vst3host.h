// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include <QString>
class Vst3Host : public QObject {
    Q_OBJECT
public:
    explicit Vst3Host(QObject *parent=nullptr);
    bool hasSdk() const;
    QString sdkPath() const;
    bool loadPlugin(const QString &bundlePath, QString *error=nullptr);
    void unload();
    bool isLoaded() const;
    bool isActive() const;
    void setActive(bool on);
    QString activePluginName() const;
    QString loadedName() const;
    // Audio processing hook: called from AudioEngine render thread.
    // In-place over interleaved stereo buffer when a plugin is loaded.
    void process(float *interleavedStereo, int frames, int sampleRate);
    void noteOn(int midiNote, int velocity);
    void noteOff(int midiNote);
    void *impl = nullptr;
private:
    QString m_loaded;
    QString m_activeName;
    bool m_active = false;
};
