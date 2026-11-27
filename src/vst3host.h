// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include <QMutex>
#include <QString>
#include <atomic>

class Vst3Host : public QObject {
    Q_OBJECT
public:
    explicit Vst3Host(QObject *parent=nullptr);
    ~Vst3Host() override;

    bool hasSdk() const;
    QString sdkPath() const;
    bool loadPlugin(const QString &bundlePath, QString *error=nullptr);
    void unload();
    bool isLoaded() const;
    bool isActive() const;
    void setActive(bool on);
    QString activePluginName() const;
    QString loadedName() const;
    void setSampleRate(int rate);

    // Audio processing hook: called from AudioEngine render thread.
    // In-place over interleaved stereo buffer when a plugin is loaded.
    void process(float *interleavedStereo, int frames, int sampleRate);
    void noteOn(int midiNote, int velocity);
    void noteOff(int midiNote);

    // The real audio-thread lock. All lifecycle operations and all process/note
    // calls take it, so unload() can never free an Impl while process() uses it.
    mutable QMutex m_lock;
    void *impl = nullptr;

private:
    QString m_loaded;
    QString m_activeName;
    bool m_active = false;
    std::atomic<int> m_sampleRate{48000};
};
