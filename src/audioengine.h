// SPDX-License-Identifier: MIT
#pragma once

#include "pianosynth.h"

#include <QAudioFormat>
#include <QElapsedTimer>
#include <QMutex>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <thread>
#include <vector>

class QAudioSink;
class Vst3Host;
class QAudioSink2; // placeholder
#include "vst3host.h"
class QIODevice;
class QMediaDevices;
class QTimer;

namespace audio {

// Real-time audio output (borrowed from the working build at
// ~/Documents/Default Project/everyonepiano-linux).
//
// Notes are queued from the GUI thread and consumed by a dedicated render
// thread that fills a lock-free ring buffer.  A short timer moves finished
// frames from that ring into the device, so the audio path never renders and
// never waits for the GUI: the ring absorbs scheduling jitter, and the
// device is only ever handed data that is already computed.
//
// The ring is filled to `latencyMs`, which makes the output delay
// predictable instead of being whatever the sound server felt like giving us.
class AudioEngine : public QObject {
    Q_OBJECT
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    bool start();
    void stop();
    bool isRunning() const;

    // Output device selection.  An empty name means "system default".
    static QStringList outputDevices();
    static bool jackAvailable();
    static QString jackInfo();
    void setDeviceName(const QString &name);
    QString deviceName() const;
    QString requestedDeviceName() const { return m_requestedDevice; }

    // Ring-buffer depth; the device buffer adds a little more.
    static constexpr int kMinBufferMs = 30;
    static constexpr int kDefaultBufferMs = 80;
    static constexpr int kMaxBufferMs = 500;

    // Response presets: Instant is for live keyboard playing, Stable for
    // score playback / window resizing. Changing one restarts the sink once.
    enum class LatencyProfile { Instant, Responsive, Stable, Custom };
    void setLatencyProfile(LatencyProfile profile);
    LatencyProfile latencyProfile() const { return m_profile; }
    static QString latencyProfileName(LatencyProfile p);
    void setBufferDuration(int milliseconds);
    int bufferDuration() const { return m_latencyMs.load(std::memory_order_relaxed); }
    int deviceBufferMs() const { return m_deviceBufferMs.load(std::memory_order_relaxed); }

    void noteOn(int midiNote, int velocity);
    void noteOff(int midiNote);
    void setSustain(bool on);
    void allNotesOff();
    void panic();

    void setVolume(float volume);
    float volume() const { return m_requestedVolume.load(std::memory_order_relaxed); }
    int activeVoiceCount() const { return m_activeVoices.load(std::memory_order_relaxed); }

    // Frames the device wanted that were not finished in time.
    qint64 dropouts() const { return m_underruns.load(std::memory_order_relaxed); }
    // Smoothed instantaneous output level (0..1) including effect tails —
    // drives the reactive window glow and key lights.
    float outputLevel() const { return m_outputLevel.load(std::memory_order_relaxed); }
    qint64 processedUsecs() const;

    // Instrument voicing.
    void setPreset(int preset);          // 0..3
    int preset() const { return m_preset.load(std::memory_order_relaxed); }
    void setTuning(double hz);           // A4, 400..480
    double tuning() const { return m_tuning.load(std::memory_order_relaxed); }

    // General MIDI program (0..127); -1 selects the built-in preset instead.
    void setProgram(int program);
    int program() const { return m_program.load(std::memory_order_relaxed); }
    // Built-in synth on/off. Off = external VSTi/plugins only (no doubling).
    void setSynthEnabled(bool on);
    bool synthEnabled() const { return m_synthEnabled.load(std::memory_order_relaxed); }

    void setPitchBend(int bend);
    void setChannelPressure(int pressure);
    void setPolyAftertouch(int note,int pressure);
    void setDrumKit(int kit);
    Vst3Host* vst3Host() const { return m_vst3; }
    void setVst3Host(Vst3Host* h) { m_vst3=h; }
    int drumKit() const { return m_drumKit.load(std::memory_order_relaxed); }
    void setPortamento(double ms); void setVibrato(double v);
    // Live tone shaping (decay, release, brightness, detune, reverb, echo).
    void setTone(const PianoSynth::Tone &tone);
    PianoSynth::Tone tone() const;

    // Metronome: a short sample-accurate click mixed in by the render thread.
    void setMetronomeEnabled(bool on);
    bool metronomeEnabled() const { return m_metronomeEnabled.load(std::memory_order_relaxed); }
    void setMetronomeBpm(int bpm);
    int metronomeBpm() const { return m_metronomeBpm.load(std::memory_order_relaxed); }
    void setMetronomeBeatsPerBar(int beats);
    int metronomeBeatsPerBar() const { return m_metronomeBeatsPerBar.load(std::memory_order_relaxed); }
    void resetMetronome();

    QString lastError() const { return m_lastError; }

signals:
    void stateChanged();

private:
    struct Command {
        enum Type { NoteOn, NoteOff, Sustain, AllNotesOff, Panic, Volume, Preset, Tuning, Program, Tone, PitchBend, ChannelPressure, PolyAftertouch, DrumKit,
                    SynthEnabled, MetroOn, MetroBpm, MetroBeats, MetroReset } type = NoteOn;
        int a = 0;
        int b = 0;
        float f = 0.0f;
    };

    bool openSink();
    void closeSink();
    void push(Command command);
    void applyCommands();
    void renderLoop();
    void prefill();
    void pump();
    uint32_t bufferedFrames() const;
    uint32_t ringTargetFor(int sampleRate) const;
    void convert(const float *stereo, int frames, char *out);
    void mixMetronome(float *stereo, int frames);
    void scheduleEnsureRunning();
    void applySinkBuffer();

    static constexpr uint32_t kRingFrames = 1u << 15; // 32768 frames ~ 0.74 s
    static constexpr uint32_t kRingMask = kRingFrames - 1;
    static constexpr int kBlockFrames = 256;

    std::vector<float> m_ring;
    alignas(64) std::atomic<uint32_t> m_writeFrame{0};
    alignas(64) std::atomic<uint32_t> m_readFrame{0};
    std::atomic<qint64> m_underruns{0};
    std::atomic<float> m_outputLevel{0.0f};

    std::thread m_renderThread;
    std::atomic<bool> m_renderRunning{false};

    QMutex m_commandMutex;
    std::vector<Command> m_commands;

    PianoSynth m_synth; // render thread only, after start()
    Vst3Host* m_vst3 = nullptr;
    std::atomic<int> m_activeVoices{0};
    std::atomic<float> m_requestedVolume{0.85f};
    std::atomic<int> m_latencyMs{kDefaultBufferMs};
    std::atomic<int> m_deviceBufferMs{60};
    LatencyProfile m_profile = LatencyProfile::Responsive;

    std::atomic<int> m_preset{0};
    std::atomic<double> m_tuning{440.0};
    std::atomic<int> m_program{-1};
    std::atomic<bool> m_synthEnabled{true};
    std::atomic<int> m_drumKit{-1};
    std::atomic<int> m_pitchBend{0};
    mutable QMutex m_toneMutex;
    PianoSynth::Tone m_tone;
    std::atomic<bool> m_metronomeEnabled{false};
    std::atomic<int> m_metronomeBpm{96};
    std::atomic<int> m_metronomeBeatsPerBar{4};
    // Metronome click state, render thread only.
    double m_metronomeSamplesToNext = 0.0;
    int m_metronomeBeat = 0;
    double m_metronomeClickSamples = 0.0;
    double m_metronomeClickPhase = 0.0;
    int m_metronomeClickAccent = 0;

    QAudioSink *m_sink = nullptr;
    QIODevice *m_pushDevice = nullptr; // owned by the sink
    QTimer *m_pumpTimer = nullptr;
    QMediaDevices *m_devices = nullptr;
    QAudioFormat m_format;
    QString m_requestedDevice;
    QString m_deviceName;
    QString m_lastError;
    QElapsedTimer m_lastStartAttempt;

    std::vector<float> m_pushFloats; // output thread only
    std::vector<char> m_pushBytes;   // output thread only
    std::vector<float> m_renderBlock; // render thread only

    bool m_wantRunning = false;
    QElapsedTimer m_runningSince;
    int m_restartAttempts = 0;
};

} // namespace audio
