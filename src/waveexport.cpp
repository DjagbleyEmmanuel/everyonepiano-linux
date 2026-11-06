// SPDX-License-Identifier: MIT
#include "waveexport.h"

#include "pianosynth.h"

#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace wave {
namespace {

void putU16(QByteArray &out, uint16_t value)
{
    out.append(static_cast<char>(value & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
}

void putU32(QByteArray &out, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.append(static_cast<char>((value >> (8 * i)) & 0xff));
}

} // namespace

bool writeFile(const QString &path, const eop::Song &song,
               const Options &options, QString *error)
{
    if (!song.ok()) {
        if (error)
            *error = QStringLiteral("the score is not valid");
        return false;
    }

    const int sampleRate = options.sampleRate > 0 ? options.sampleRate : 44100;
    const double speed = std::clamp(options.speed, 0.25, 3.0);
    const double durationMs = song.durationMs / speed + options.tailSeconds * 1000.0;
    const qint64 totalFrames = static_cast<qint64>(std::ceil(durationMs * sampleRate / 1000.0));

    audio::PianoSynth synth(sampleRate);
    synth.setVolume(options.volume);
    synth.setPreset(static_cast<audio::PianoSynth::Preset>(
        std::clamp(options.preset, 0, 3)));
    synth.setTuning(options.tuning);

    // Pre-transform events (transpose/octave/dynamics/hands/speed) so the
    // render matches the live preview.
    struct ExportEvent { double timeMs; bool on; int note; int velocity; };
    std::vector<ExportEvent> events;
    events.reserve(song.events.size());
    for (const auto &event : song.events) {
        const bool left = event.note < 60;
        if (left ? !options.leftHandEnabled : !options.rightHandEnabled)
            continue;
        const int note = event.note + options.transpose
                         + (left ? options.leftOctave : options.rightOctave) * 12;
        if (note < 0 || note > 127)
            continue;
        int velocity = event.velocity;
        if (event.isNoteOn()) {
            const int dynamics = left ? options.leftDynamics : options.rightDynamics;
            velocity = std::clamp(static_cast<int>(std::lround(velocity * dynamics / 100.0)), 1, 127);
        }
        events.push_back(ExportEvent{event.timeMs / speed, event.isNoteOn(), note, velocity});
    }
    std::sort(events.begin(), events.end(),
              [](const ExportEvent &a, const ExportEvent &b) { return a.timeMs < b.timeMs; });

    std::vector<float> buffer(4096 * 2);
    QByteArray pcm;
    pcm.reserve(static_cast<int>(std::min<qint64>(totalFrames * 4, 1 << 30)));

    size_t eventIndex = 0;
    qint64 done = 0;
    while (done < totalFrames) {
        const int frames = static_cast<int>(std::min<qint64>(4096, totalFrames - done));
        const double endMs = static_cast<double>(done + frames) * 1000.0 / sampleRate;

        while (eventIndex < events.size()
               && events[eventIndex].timeMs <= endMs) {
            const auto &event = events[eventIndex++];
            if (event.on)
                synth.noteOn(event.note, event.velocity);
            else
                synth.noteOff(event.note);
        }

        synth.render(buffer.data(), frames);
        for (int i = 0; i < frames * 2; ++i) {
            const float value = std::clamp(buffer[i], -1.0f, 1.0f);
            const auto sample = static_cast<qint16>(std::lround(value * 32767.0f));
            pcm.append(static_cast<char>(sample & 0xff));
            pcm.append(static_cast<char>((sample >> 8) & 0xff));
        }
        done += frames;
    }

    QByteArray out;
    out.reserve(pcm.size() + 44);
    out.append("RIFF", 4);
    putU32(out, static_cast<uint32_t>(36 + pcm.size()));
    out.append("WAVE", 4);
    out.append("fmt ", 4);
    putU32(out, 16);
    putU16(out, 1); // PCM
    putU16(out, 2); // stereo
    putU32(out, static_cast<uint32_t>(sampleRate));
    putU32(out, static_cast<uint32_t>(sampleRate * 4));
    putU16(out, 4);
    putU16(out, 16);
    out.append("data", 4);
    putU32(out, static_cast<uint32_t>(pcm.size()));
    out.append(pcm);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (file.write(out) != out.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace wave
