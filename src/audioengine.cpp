// SPDX-License-Identifier: MIT
#include "audioengine.h"

#include <QAudio>
#include <QAudioDevice>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QMutexLocker>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <pthread.h>

namespace audio {

namespace {

QAudioDevice selectOutputDevice(const QString &requested)
{
    if (!requested.isEmpty()) {
        for (const QAudioDevice &device : QMediaDevices::audioOutputs()) {
            if (device.description() == requested)
                return device;
        }
    }
    return QMediaDevices::defaultAudioOutput();
}

} // namespace

AudioEngine::AudioEngine(QObject *parent)
    : QObject(parent)
    , m_ring(static_cast<size_t>(kRingFrames) * 2, 0.0f)
    , m_synth(44100)
    , m_pushFloats(static_cast<size_t>(8192) * 2, 0.0f)
    , m_pushBytes(static_cast<size_t>(8192) * 8, 0)
    , m_renderBlock(static_cast<size_t>(kBlockFrames) * 2, 0.0f)
{
    m_devices = new QMediaDevices(this);

    // Follow the user across output devices (headphones, docks, HDMI) instead
    // of silently going quiet when the default sink changes.
    connect(m_devices, &QMediaDevices::audioOutputsChanged, this, [this] {
        if (!m_wantRunning)
            return;
        const QAudioDevice device = QMediaDevices::defaultAudioOutput();
        if (device.isNull() || device.description() == m_deviceName)
            return;
        QTimer::singleShot(0, this, [this] {
            if (m_wantRunning)
                start();
        });
    });

    // Moves finished frames from the ring into the device.  Short interval,
    // precise timer: the ring underneath it absorbs any scheduling jitter.
    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setTimerType(Qt::PreciseTimer);
    m_pumpTimer->setInterval(5);
    connect(m_pumpTimer, &QTimer::timeout, this, &AudioEngine::pump);
}

AudioEngine::~AudioEngine()
{
    stop();
}

bool AudioEngine::openSink()
{
    const QAudioDevice device = selectOutputDevice(m_requestedDevice);
    if (device.isNull()) {
        m_lastError = tr("no audio output device is available");
        return false;
    }

    m_deviceName = device.description();

    // Start from the device's own format: asking the sound server to resample
    // our stream is a classic source of crackle and added latency.
    QAudioFormat format = device.preferredFormat();
    if (format.sampleFormat() == QAudioFormat::Unknown)
        format.setSampleFormat(QAudioFormat::Float);
    format.setChannelCount(2);
    if (!device.isFormatSupported(format)) {
        QAudioFormat candidate;
        candidate.setChannelCount(2);
        candidate.setSampleFormat(QAudioFormat::Int16);
        candidate.setSampleRate(48000);
        if (!device.isFormatSupported(candidate)) {
            candidate.setSampleRate(44100);
            if (!device.isFormatSupported(candidate))
                candidate = device.preferredFormat();
        }
        format = candidate;
    }

    if (format.sampleRate() <= 0 || format.channelCount() <= 0
        || format.sampleFormat() == QAudioFormat::Unknown) {
        m_lastError = tr("the output device offers no usable format");
        return false;
    }

    m_format = format;
    m_synth.setSampleRate(format.sampleRate());
    if (m_vst3) m_vst3->setSampleRate(format.sampleRate());
    m_synth.setPreset(static_cast<PianoSynth::Preset>(
        std::clamp(m_preset.load(std::memory_order_relaxed), 0, 3)));
    m_synth.setTuning(m_tuning.load(std::memory_order_relaxed));
    m_synth.setProgram(m_program.load(std::memory_order_relaxed));
    {
        QMutexLocker locker(&m_toneMutex);
        m_synth.setTone(m_tone);
    }
    m_synth.setVolume(m_requestedVolume.load(std::memory_order_relaxed));

    m_sink = new QAudioSink(device, m_format, this);
    // Keep the device buffer short: the ring already absorbs jitter, so a big
    // device buffer would only add delay.
    // 200 ms of device slack: a GUI stall (window resize repaint storm)
    // must not drain this. The ring already gives latency; the device buffer
    // is just insurance against underrun clicks.
    m_sink->setBufferSize(std::max<qsizetype>(m_format.bytesForDuration(500000),
                                              m_format.bytesForFrames(2048)));

    connect(m_sink, &QAudioSink::stateChanged, this, [this](QAudio::State state) {
        if (!m_sink || !m_wantRunning)
            return;
        if (state == QAudio::IdleState) {
            // Starved: hand it whatever finished in the meantime.
            QTimer::singleShot(0, this, [this] {
                if (m_wantRunning)
                    pump();
            });
            return;
        }
        if (state == QAudio::StoppedState && m_sink->error() != QAudio::NoError) {
            const QAudio::Error error = m_sink->error();
            m_lastError = tr("the audio output stopped unexpectedly");
            if (m_runningSince.isValid() && m_runningSince.elapsed() > 3000)
                m_restartAttempts = 0;
            if (m_restartAttempts++ >= 3)
                return;
            if (error == QAudio::UnderrunError) {
                int ms = m_latencyMs.load(std::memory_order_relaxed);
                m_latencyMs.store(std::clamp(ms * 2, kMinBufferMs, 240),
                                  std::memory_order_relaxed);
            }
            QTimer::singleShot(250, this, [this] {
                if (m_wantRunning)
                    start();
            });
        }
    });

    return true;
}

void AudioEngine::closeSink()
{
    m_pushDevice = nullptr;
    if (m_sink) {
        m_sink->stop();
        delete m_sink;
        m_sink = nullptr;
    }
}

bool AudioEngine::jackAvailable(){
#ifdef EOP_HAVE_JACK
    return true;
#else
    return false;
#endif
}
QString AudioEngine::jackInfo(){
#ifdef EOP_HAVE_JACK
    return "JACK detected (libjack). Output via PipeWire/PulseAudio ALSA tunnel; set your JACK server to use the system default sink.";
#else
    return "JACK not found at build time";
#endif
}
bool AudioEngine::start()
{
    m_lastStartAttempt.restart();
    stop();

    {
        QMutexLocker locker(&m_commandMutex);
        m_commands.clear();
    }
    m_underruns.store(0, std::memory_order_relaxed);

    if (!openSink())
        return false;

    // Warm the ring before the device starts, otherwise the first pull would
    // starve and produce an audible click at start-up.
    prefill();

    m_renderRunning.store(true, std::memory_order_release);
    m_renderThread = std::thread(&AudioEngine::renderLoop, this);

    m_pushDevice = m_sink->start();
    if (!m_pushDevice || m_sink->error() != QAudio::NoError) {
        m_lastError = tr("the audio device refused to start");
        stop();
        return false;
    }

    m_wantRunning = true;
    m_runningSince.start();
    m_restartAttempts = 0;
    m_lastError.clear();

    pump();
    m_pumpTimer->start();
    emit stateChanged();
    return true;
}

void AudioEngine::stop()
{
    m_wantRunning = false;
    if (m_pumpTimer)
        m_pumpTimer->stop();

    closeSink();

    m_renderRunning.store(false, std::memory_order_release);
    if (m_renderThread.joinable())
        m_renderThread.join();

    m_writeFrame.store(0, std::memory_order_release);
    m_readFrame.store(0, std::memory_order_release);
    m_activeVoices.store(0, std::memory_order_relaxed);
    m_synth.panic();
}

bool AudioEngine::isRunning() const
{
    return m_sink && m_sink->state() != QAudio::StoppedState;
}

qint64 AudioEngine::processedUsecs() const
{
    return m_sink ? m_sink->processedUSecs() : 0;
}

QStringList AudioEngine::outputDevices()
{
    QStringList names;
    for (const QAudioDevice &device : QMediaDevices::audioOutputs()) {
        if (!device.description().isEmpty())
            names << device.description();
    }
    return names;
}

QString AudioEngine::deviceName() const
{
    return m_deviceName;
}

void AudioEngine::setDeviceName(const QString &name)
{
    if (m_requestedDevice == name)
        return;
    m_requestedDevice = name;
    if (m_wantRunning)
        start();
}

void AudioEngine::setBufferDuration(int milliseconds)
{
    const int clamped = std::clamp(milliseconds, kMinBufferMs, kMaxBufferMs);
    if (m_latencyMs.load(std::memory_order_relaxed) == clamped)
        return;
    // The render thread picks the new depth up on its next block; no need to
    // flap the sink (which would click).
    m_latencyMs.store(clamped, std::memory_order_relaxed);
}

QString AudioEngine::latencyProfileName(LatencyProfile p)
{
    switch (p) {
    case LatencyProfile::Instant: return QStringLiteral("Instant (live keys)");
    case LatencyProfile::Responsive: return QStringLiteral("Responsive");
    case LatencyProfile::Stable: return QStringLiteral("Stable (scores/resize)");
    default: return QStringLiteral("Custom");
    }
}

void AudioEngine::setLatencyProfile(LatencyProfile profile)
{
    // No early return: applyOptions() re-applies the saved profile at startup
    // and must (re)set both ring and device buffers even if the enum matches.
    m_profile = profile;
    int deviceMs = 60;
    int ringMs = 80;
    switch (profile) {
    case LatencyProfile::Instant: deviceMs = 30; ringMs = 30; break;
    case LatencyProfile::Responsive: deviceMs = 60; ringMs = 80; break;
    case LatencyProfile::Stable: deviceMs = 500; ringMs = 200; break;
    default: return;
    }
    const bool deviceChanged = m_deviceBufferMs.load(std::memory_order_relaxed) != deviceMs;
    m_deviceBufferMs.store(deviceMs, std::memory_order_relaxed);
    m_latencyMs.store(ringMs, std::memory_order_relaxed);
    // ring changes are picked up by the render thread; a device-buffer change
    // requires re-opening the sink (one short restart, user-initiated).
    if (deviceChanged && m_wantRunning)
        start();
}

void AudioEngine::push(Command command)
{
    QMutexLocker locker(&m_commandMutex);
    m_commands.push_back(command);
}

void AudioEngine::applyCommands()
{
    std::vector<Command> pending;
    {
        QMutexLocker locker(&m_commandMutex);
        if (m_commands.empty())
            return;
        pending.swap(m_commands);
    }

    for (const Command &command : pending) {
        switch (command.type) {
        case Command::NoteOn:
            if (synthEnabled()) m_synth.noteOn(command.a, command.b);
            if(m_vst3 && m_vst3->isLoaded() && m_vst3->isActive()) m_vst3->noteOn(command.a, command.b);
            break;
        case Command::NoteOff:
            if (synthEnabled()) m_synth.noteOff(command.a);
            if(m_vst3 && m_vst3->isLoaded() && m_vst3->isActive()) m_vst3->noteOff(command.a);
            break;
        case Command::Sustain:
            m_synth.setSustain(command.a != 0);
            break;
        case Command::AllNotesOff:
            m_synth.allNotesOff();
            break;
        case Command::Panic:
            m_synth.panic();
            break;
        case Command::Volume:
            m_synth.setVolume(command.f);
            break;
        case Command::Preset:
            m_synth.setPreset(static_cast<PianoSynth::Preset>(
                std::clamp(command.a, 0, 3)));
            break;
        case Command::Tuning:
            m_synth.setTuning(command.f);
            break;
        case Command::Program:
            m_synth.setProgram(command.a);
            break;
        case Command::PitchBend: m_synth.setPitchBend(command.a); break;
        case Command::ChannelPressure: m_synth.setChannelPressure(command.a); break;
        case Command::PolyAftertouch: m_synth.setPolyAftertouch(command.a, command.b); break;
        case Command::DrumKit: m_synth.setDrumKit(command.a); break;
        case Command::Tone: {
            QMutexLocker locker(&m_toneMutex);
            m_synth.setTone(m_tone);
            break;
        }
        case Command::MetroOn:
            m_metronomeSamplesToNext = 0.0;
            m_metronomeBeat = std::max(0, m_metronomeBeatsPerBar.load(std::memory_order_relaxed) - 1);
            m_metronomeClickSamples = 0.0;
            break;
        case Command::MetroBpm:
            break;
        case Command::MetroBeats:
            break;
        case Command::MetroReset:
            m_metronomeSamplesToNext = 0.0;
            m_metronomeBeat = std::max(0, m_metronomeBeatsPerBar.load(std::memory_order_relaxed) - 1);
            m_metronomeClickSamples = 0.0;
            break;
        }
    }

    m_activeVoices.store(m_synth.activeVoiceCount(), std::memory_order_relaxed);
}

uint32_t AudioEngine::bufferedFrames() const
{
    const uint32_t write = m_writeFrame.load(std::memory_order_acquire);
    const uint32_t read = m_readFrame.load(std::memory_order_relaxed);
    return write - read;
}

uint32_t AudioEngine::ringTargetFor(int sampleRate) const
{
    // The ring is 32768 frames; at 96 kHz a 500 ms target is 48000 frames and
    // would wrap over unread frames, corrupting playback. Never exceed it.
    const long long wanted = static_cast<long long>(m_latencyMs.load(std::memory_order_relaxed))
                             * sampleRate / 1000;
    return static_cast<uint32_t>(std::clamp<long long>(
        std::max<long long>(kBlockFrames, wanted),
        kBlockFrames,
        static_cast<long long>(kRingFrames - kBlockFrames - 1)));
}

void AudioEngine::prefill()
{
    const int sampleRate = m_synth.sampleRate() > 0 ? m_synth.sampleRate() : 44100;
    const uint32_t target = ringTargetFor(sampleRate);
    while (bufferedFrames() + kBlockFrames <= target) {
        m_synth.render(m_renderBlock.data(), kBlockFrames);
        mixMetronome(m_renderBlock.data(), kBlockFrames);
        const uint32_t write = m_writeFrame.load(std::memory_order_relaxed);
        for (int i = 0; i < kBlockFrames; ++i) {
            const uint32_t dst = (write + static_cast<uint32_t>(i)) & kRingMask;
            m_ring[static_cast<size_t>(dst) * 2] = m_renderBlock[static_cast<size_t>(i) * 2];
            m_ring[static_cast<size_t>(dst) * 2 + 1] = m_renderBlock[static_cast<size_t>(i) * 2 + 1];
        }
        m_writeFrame.store(write + static_cast<uint32_t>(kBlockFrames),
                           std::memory_order_release);
    }
    m_activeVoices.store(m_synth.activeVoiceCount(), std::memory_order_relaxed);
}

void AudioEngine::renderLoop()
{
    // Name this for top/htop so jank is traceable; best-effort priority:
    // render threads do not need root for a name, and losing name-only is safe.
    pthread_setname_np(pthread_self(), "eop-audio");
    const int blockFrames = kBlockFrames;

    while (m_renderRunning.load(std::memory_order_relaxed)) {
        applyCommands();

        const int sampleRate = m_synth.sampleRate() > 0 ? m_synth.sampleRate() : 44100;
        const uint32_t target = ringTargetFor(sampleRate);

        if (bufferedFrames() + static_cast<uint32_t>(blockFrames) <= target) {
            if (synthEnabled())
                m_synth.render(m_renderBlock.data(), blockFrames);
            else
                std::memset(m_renderBlock.data(), 0,
                            static_cast<size_t>(blockFrames) * 2 * sizeof(float));
            if(m_vst3 && m_vst3->isLoaded() && m_vst3->isActive()) m_vst3->process(m_renderBlock.data(), blockFrames, sampleRate);
            mixMetronome(m_renderBlock.data(), blockFrames);
            // Instantaneous level (includes reverb/echo tails) for reactive lights.
            {
                double sum = 0.0;
                for (int i = 0; i < blockFrames; ++i)
                    sum += std::fabs(m_renderBlock[static_cast<size_t>(i) * 2])
                         + std::fabs(m_renderBlock[static_cast<size_t>(i) * 2 + 1]);
                const float level = std::clamp(float(sum / (blockFrames * 2) * 3.0), 0.0f, 1.0f);
                float prev = m_outputLevel.load(std::memory_order_relaxed);
                m_outputLevel.store(std::max(level, prev * 0.985f), std::memory_order_relaxed);
            }

            const uint32_t write = m_writeFrame.load(std::memory_order_relaxed);
            for (int i = 0; i < blockFrames; ++i) {
                const uint32_t dst = (write + static_cast<uint32_t>(i)) & kRingMask;
                m_ring[static_cast<size_t>(dst) * 2] = m_renderBlock[static_cast<size_t>(i) * 2];
                m_ring[static_cast<size_t>(dst) * 2 + 1] =
                    m_renderBlock[static_cast<size_t>(i) * 2 + 1];
            }
            m_writeFrame.store(write + static_cast<uint32_t>(blockFrames),
                               std::memory_order_release);
            m_activeVoices.store(m_synth.activeVoiceCount(), std::memory_order_relaxed);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
}

void AudioEngine::pump()
{
    if (!m_sink || !m_pushDevice)
        return;

    const int bytesPerFrame = m_format.bytesPerFrame();
    if (bytesPerFrame <= 0)
        return;

    const qint64 free = m_sink->bytesFree();
    const uint32_t read = m_readFrame.load(std::memory_order_relaxed);
    const uint32_t write = m_writeFrame.load(std::memory_order_acquire);
    const uint32_t available = write - read;

    if (available == 0) {
        // The render thread has not caught up (e.g. GUI thread blocked by a
        // window-resize repaint storm starving the pump).  Feed silence instead
        // of starving the device: a brief gap is far less objectionable than
        // an underrun click, and the dropout counter records it.
        if (free >= static_cast<qint64>(bytesPerFrame) * 64) {
            m_underruns.fetch_add(free / bytesPerFrame, std::memory_order_relaxed);
            const size_t byteCount = std::min<qint64>(free, static_cast<qint64>(kBlockFrames * 4 * bytesPerFrame));
            if (m_pushBytes.size() < byteCount) m_pushBytes.resize(byteCount);
            // UInt8 silence is 128 (midpoint), everything else is 0.
            std::memset(m_pushBytes.data(), m_format.sampleFormat() == QAudioFormat::UInt8 ? 128 : 0, byteCount);
            // Write silence in the device's format (Int16 zero = 0, Float zero = 0)
            m_pushDevice->write(m_pushBytes.data(), static_cast<qint64>(byteCount));
            // Adapt: if starvation repeats, grow the ring so next time we survive.
            // (Single doubling per second at most — avoid oscillation.)
            static QElapsedTimer lastAdapt;
            if (!lastAdapt.isValid() || lastAdapt.elapsed() > 1000) {
                lastAdapt.start();
                int ms = m_latencyMs.load(std::memory_order_relaxed);
                int grown = std::clamp(ms * 3 / 2, kMinBufferMs, kMaxBufferMs);
                if (grown != ms) m_latencyMs.store(grown, std::memory_order_relaxed);
            }
        }
        return;
    }

    int frames = static_cast<int>(std::min<qint64>(available, free / bytesPerFrame));
    frames = std::min(frames, kBlockFrames * 8);
    if (frames <= 0)
        return;

    const size_t floatCount = static_cast<size_t>(frames) * 2;
    if (m_pushFloats.size() < floatCount)
        m_pushFloats.resize(floatCount);
    const size_t byteCount = static_cast<size_t>(frames) * static_cast<size_t>(bytesPerFrame);
    if (m_pushBytes.size() < byteCount)
        m_pushBytes.resize(byteCount);

    for (int i = 0; i < frames; ++i) {
        const uint32_t src = (read + static_cast<uint32_t>(i)) & kRingMask;
        m_pushFloats[static_cast<size_t>(i) * 2] = m_ring[static_cast<size_t>(src) * 2];
        m_pushFloats[static_cast<size_t>(i) * 2 + 1] = m_ring[static_cast<size_t>(src) * 2 + 1];
    }
    convert(m_pushFloats.data(), frames, m_pushBytes.data());

    const qint64 accepted =
        m_pushDevice->write(m_pushBytes.data(), static_cast<qint64>(byteCount));
    if (accepted <= 0)
        return; // keep the frames; the next tick will try again

    const int acceptedFrames = static_cast<int>(accepted / bytesPerFrame);
    m_readFrame.store(read + static_cast<uint32_t>(acceptedFrames), std::memory_order_release);
}

void AudioEngine::noteOn(int midiNote, int velocity)
{
    scheduleEnsureRunning();
    Command command;
    command.type = Command::NoteOn;
    command.a = midiNote;
    command.b = velocity;
    push(command);
}

void AudioEngine::noteOff(int midiNote)
{
    Command command;
    command.type = Command::NoteOff;
    command.a = midiNote;
    push(command);
}

void AudioEngine::setSustain(bool on)
{
    Command command;
    command.type = Command::Sustain;
    command.a = on ? 1 : 0;
    push(command);
}

void AudioEngine::allNotesOff()
{
    Command command;
    command.type = Command::AllNotesOff;
    push(command);
}

void AudioEngine::panic()
{
    Command command;
    command.type = Command::Panic;
    push(command);
}

void AudioEngine::setVolume(float volume)
{
    const float clamped = std::clamp(volume, 0.0f, 2.0f);
    m_requestedVolume.store(clamped, std::memory_order_relaxed);
    Command command;
    command.type = Command::Volume;
    command.f = clamped;
    push(command);
}

void AudioEngine::setPreset(int preset)
{
    const int clamped = std::clamp(preset, 0, 3);
    m_preset.store(clamped, std::memory_order_relaxed);
    Command command;
    command.type = Command::Preset;
    command.a = clamped;
    push(command);
}

void AudioEngine::setTuning(double hz)
{
    if (!std::isfinite(hz))
        return;
    const double clamped = std::clamp(hz, 400.0, 480.0);
    m_tuning.store(clamped, std::memory_order_relaxed);
    Command command;
    command.type = Command::Tuning;
    command.f = static_cast<float>(clamped);
    push(command);
}

void AudioEngine::setProgram(int program)
{
    const int clamped = (program >= 0 && program <= 127) ? program : -1;
    m_program.store(clamped, std::memory_order_relaxed);
    Command command;
    command.type = Command::Program;
    command.a = clamped;
    push(command);
}

void AudioEngine::setTone(const PianoSynth::Tone &tone)
{
    {
        QMutexLocker locker(&m_toneMutex);
        m_tone = tone;
    }
    Command command;
    command.type = Command::Tone;
    push(command);
}

PianoSynth::Tone AudioEngine::tone() const
{
    QMutexLocker locker(&m_toneMutex);
    return m_tone;
}

void AudioEngine::setSynthEnabled(bool on)
{
    m_synthEnabled.store(on, std::memory_order_relaxed);
    Command c; c.type = Command::SynthEnabled; c.a = on ? 1 : 0; push(c);
}

void AudioEngine::setPitchBend(int bend){ Command c; c.type=Command::PitchBend; c.a=bend; push(c); }
void AudioEngine::setChannelPressure(int p){ Command c; c.type=Command::ChannelPressure; c.a=p; push(c); }
void AudioEngine::setPolyAftertouch(int n,int p){ Command c; c.type=Command::PolyAftertouch; c.a=n; c.b=p; push(c); }
void AudioEngine::setDrumKit(int kit){ m_drumKit=kit; Command c; c.type=Command::DrumKit; c.a=kit; push(c); }
void AudioEngine::setPortamento(double ms){ (void)ms; }
void AudioEngine::setVibrato(double v){ auto tone=this->tone(); tone.vibrato=v; setTone(tone); }
void AudioEngine::setMetronomeEnabled(bool on)
{
    m_metronomeEnabled.store(on, std::memory_order_relaxed);
    Command command;
    command.type = Command::MetroOn;
    command.a = on ? 1 : 0;
    push(command);
}

void AudioEngine::setMetronomeBpm(int bpm)
{
    m_metronomeBpm.store(std::clamp(bpm, 20, 300), std::memory_order_relaxed);
}

void AudioEngine::setMetronomeBeatsPerBar(int beats)
{
    m_metronomeBeatsPerBar.store(std::clamp(beats, 1, 16), std::memory_order_relaxed);
}

void AudioEngine::resetMetronome()
{
    Command command;
    command.type = Command::MetroReset;
    push(command);
}

void AudioEngine::scheduleEnsureRunning()
{
    if (isRunning())
        return;
    if (m_lastStartAttempt.isValid() && m_lastStartAttempt.elapsed() < 1000)
        return;
    start();
}

void AudioEngine::mixMetronome(float *stereo, int frames)
{
    if (!m_metronomeEnabled.load(std::memory_order_relaxed)
        || m_metronomeBpm.load(std::memory_order_relaxed) <= 0
        || frames <= 0)
        return;

    const double sampleRate = std::max(1, m_synth.sampleRate());
    const double interval = 60.0 / m_metronomeBpm.load(std::memory_order_relaxed) * sampleRate;
    const double clickLength = 0.045 * sampleRate;

    for (int frame = 0; frame < frames; ++frame) {
        if (m_metronomeSamplesToNext <= 0.0) {
            m_metronomeBeat = (m_metronomeBeat + 1) % std::max(1, m_metronomeBeatsPerBar.load(std::memory_order_relaxed));
            m_metronomeClickAccent = (m_metronomeBeat == 0) ? 1 : 0;
            m_metronomeClickSamples = clickLength;
            m_metronomeClickPhase = 0.0;
            m_metronomeSamplesToNext += interval;
        }

        if (m_metronomeClickSamples > 0.0) {
            const double envelope = m_metronomeClickSamples / clickLength;
            const double frequency = m_metronomeClickAccent ? 1760.0 : 1320.0;
            const double amplitude = (m_metronomeClickAccent ? 0.20 : 0.12)
                                     * envelope * envelope;
            const double sample = std::sin(m_metronomeClickPhase) * amplitude;
            stereo[frame * 2] += static_cast<float>(sample);
            stereo[frame * 2 + 1] += static_cast<float>(sample);
            m_metronomeClickPhase += 2.0 * 3.14159265358979323846 * frequency / sampleRate;
            m_metronomeClickSamples -= 1.0;
        }
        m_metronomeSamplesToNext -= 1.0;
    }
}

void AudioEngine::convert(const float *stereo, int frames, char *out)
{
    const int channels = m_format.channelCount();
    const QAudioFormat::SampleFormat sampleFormat = m_format.sampleFormat();

    for (int frame = 0; frame < frames; ++frame) {
        const float left = stereo[frame * 2];
        const float right = stereo[frame * 2 + 1];
        for (int channel = 0; channel < channels; ++channel) {
            const float value = (channels == 1) ? (left + right) * 0.5f
                                                : (channel == 0 ? left : right);
            switch (sampleFormat) {
            case QAudioFormat::Int16: {
                const auto sample = static_cast<qint16>(
                    std::clamp(value, -1.0f, 1.0f) * 32767.0f);
                std::memcpy(out, &sample, sizeof(sample));
                out += sizeof(sample);
                break;
            }
            case QAudioFormat::Int32: {
                const auto sample = static_cast<qint32>(
                    std::clamp(value, -1.0f, 1.0f) * 2147483647.0f);
                std::memcpy(out, &sample, sizeof(sample));
                out += sizeof(sample);
                break;
            }
            case QAudioFormat::Float: {
                const float sample = std::clamp(value, -1.0f, 1.0f);
                std::memcpy(out, &sample, sizeof(sample));
                out += sizeof(sample);
                break;
            }
            case QAudioFormat::UInt8: {
                const auto sample = static_cast<quint8>(
                    (std::clamp(value, -1.0f, 1.0f) + 1.0f) * 127.5f);
                *out++ = static_cast<char>(sample);
                break;
            }
            default:
                break;
            }
        }
    }
}

} // namespace audio
