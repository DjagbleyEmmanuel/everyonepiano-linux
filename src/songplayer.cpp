// SPDX-License-Identifier: MIT
#include "songplayer.h"

#include "audioengine.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr int kTickIntervalMs = 8;
constexpr double kTailMs = 2500.0;
// Dispatch slightly ahead of the wall clock so OS timer jitter (5-15 ms)
// does not delay note attacks.  It is far below the audio buffer latency,
// so the visual position stays in sync with what is heard.
constexpr double kScheduleLeadMs = 20.0;
}

SongPlayer::SongPlayer(audio::AudioEngine *audio, QObject *parent)
    : QObject(parent)
    , m_audio(audio)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(kTickIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &SongPlayer::tick);
}

void SongPlayer::setSong(const eop::Song &song)
{
    stop();
    m_song = song;
    m_durationMs = song.ok() ? song.durationMs : 0.0;
    m_positionMs = 0.0;
    m_startPositionMs = 0.0;
    m_nextEvent = 0;
    m_live.clear();
    publishActive();
    emit positionChanged(0.0);
}

void SongPlayer::resetState()
{
    m_nextEvent = 0;
    m_live.clear();
    publishActive();
}

void SongPlayer::play()
{
    if (!m_song.ok())
        return;
    if (m_playing)
        return;
    if (m_positionMs >= m_durationMs - 1.0)
        seek(0.0);

    if (m_positionMs > 0.0)
        rebuildActiveAt(m_positionMs, true);
    else
        resetState();

    m_startPositionMs = m_positionMs;
    m_clock.restart();
    m_playing = true;
    m_timer.start();
    emit playingChanged(true);
}

void SongPlayer::pause()
{
    if (!m_playing)
        return;
    const double elapsed = static_cast<double>(m_clock.elapsed()) * m_speed;
    m_positionMs = std::min(m_durationMs, m_startPositionMs + elapsed);
    m_playing = false;
    m_timer.stop();
    releaseAll();
    emit playingChanged(false);
    emit positionChanged(m_positionMs);
}

void SongPlayer::stop()
{
    const bool wasPlaying = m_playing;
    m_playing = false;
    m_timer.stop();
    releaseAll();
    m_positionMs = 0.0;
    m_startPositionMs = 0.0;
    m_nextEvent = 0;
    if (wasPlaying)
        emit playingChanged(false);
    emit positionChanged(0.0);
}

void SongPlayer::toggle()
{
    if (m_playing)
        pause();
    else
        play();
}

void SongPlayer::setAbLoop(double a,double b){ m_abA=a; m_abB=b; }
void SongPlayer::clearAbLoop(){ m_abA=m_abB=-1; }
void SongPlayer::seek(double ms)
{
    const double target = std::clamp(ms, 0.0, std::max(0.0, m_durationMs));
    m_positionMs = target;
    if (m_playing) {
        m_startPositionMs = target;
        m_clock.restart();
    }

    rebuildActiveAt(target, m_playing);
    emit positionChanged(target);
}

void SongPlayer::setSpeed(double speed)
{
    const double clamped = std::clamp(speed, 0.25, 3.0);
    if (qFuzzyCompare(clamped, m_speed))
        return;
    // Keep the current musical position when the tempo changes mid-play.
    if (m_playing) {
        const double elapsed = static_cast<double>(m_clock.elapsed()) * m_speed;
        m_positionMs = std::min(m_durationMs, m_startPositionMs + elapsed);
        m_startPositionMs = m_positionMs;
        m_clock.restart();
    }
    m_speed = clamped;
}

void SongPlayer::setTranspose(int semitones)
{
    m_transpose = std::clamp(semitones, -24, 24);
    if (m_playing)
        rebuildActiveAt(m_positionMs, true);
}

void SongPlayer::setLeftOctave(int octaves)
{
    m_leftOctave = std::clamp(octaves, -2, 2);
    if (m_playing)
        rebuildActiveAt(m_positionMs, true);
}

void SongPlayer::setRightOctave(int octaves)
{
    m_rightOctave = std::clamp(octaves, -2, 2);
    if (m_playing)
        rebuildActiveAt(m_positionMs, true);
}

void SongPlayer::setLeftDynamics(int value)
{
    m_leftDynamics = std::clamp(value, 0, 127);
}

void SongPlayer::setRightDynamics(int value)
{
    m_rightDynamics = std::clamp(value, 0, 127);
}

void SongPlayer::setSustain(bool left, bool right)
{
    const bool wasLeft = m_sustainLeft;
    const bool wasRight = m_sustainRight;
    m_sustainLeft = left;
    m_sustainRight = right;
    if (wasLeft && !left) {
        for (auto &live : m_live) {
            if (live.left && live.sustained && !live.released) {
                if (m_audio)
                    m_audio->noteOff(live.note);
                live.released = true;
            }
        }
    }
    if (wasRight && !right) {
        for (auto &live : m_live) {
            if (!live.left && live.sustained && !live.released) {
                if (m_audio)
                    m_audio->noteOff(live.note);
                live.released = true;
            }
        }
    }
    m_live.erase(std::remove_if(m_live.begin(), m_live.end(),
                                [](const LiveNote &note) { return note.released; }),
                 m_live.end());
    publishActive();
}

void SongPlayer::setHands(bool left, bool right)
{
    m_leftEnabled = left;
    m_rightEnabled = right;
    if (m_playing)
        rebuildActiveAt(m_positionMs, true);
    else
        publishActive();
}

int SongPlayer::applyTranspose(int note, bool left) const
{
    return note + m_transpose + (left ? m_leftOctave : m_rightOctave) * 12;
}

int SongPlayer::scaleVelocity(int velocity, bool left) const
{
    const int dynamics = left ? m_leftDynamics : m_rightDynamics;
    const double gain = dynamics / 100.0;
    return std::clamp(static_cast<int>(std::lround(velocity * gain)), 1, 127);
}

void SongPlayer::noteOn(const eop::NoteEvent &event, size_t eventIndex)
{
    const bool left = isLeftNote(event.note);
    if (left ? !m_leftEnabled : !m_rightEnabled)
        return;

    const int note = applyTranspose(event.note, left);
    if (note < 0 || note > 127)
        return;

    // Retriggering the same physical key at the same instant must first release
    // the old voice, but repeated notes of the same pitch (common in MIDI) each
    // keep their own voice and are closed by their matching note-off.

    LiveNote live;
    live.sourceNote = event.note;
    live.note = note;
    live.scanCode = event.scanCode;
    live.velocity = scaleVelocity(event.velocity, left);
    live.left = left;
    live.onEventIndex = eventIndex;
    m_live.push_back(live);

    if (m_audio)
        m_audio->noteOn(note, live.velocity);
    publishActive();
}

void SongPlayer::noteOff(const eop::NoteEvent &event, size_t eventIndex)
{
    // Close the oldest still-sounding voice for this pitch.  Pairing by pitch
    // (rather than by the release event alone) is robust when a score mixes
    // repeated notes, and the index check below prefers the exact pairing.
    LiveNote *chosen = nullptr;
    for (auto &live : m_live) {
        if (live.released || live.sourceNote != event.note)
            continue;
        if (!chosen || live.onEventIndex < chosen->onEventIndex)
            chosen = &live;
    }
    (void)eventIndex;
    if (chosen) {
        if (chosen->left ? m_sustainLeft : m_sustainRight) {
            chosen->sustained = true;
        } else {
            if (m_audio)
                m_audio->noteOff(chosen->note);
            chosen->released = true;
        }
    }

    m_live.erase(std::remove_if(m_live.begin(), m_live.end(),
                                [](const LiveNote &note) { return note.released; }),
                 m_live.end());
    publishActive();
}

void SongPlayer::dispatch(double untilMs)
{
    while (m_nextEvent < m_song.events.size()
           && m_song.events[m_nextEvent].timeMs <= untilMs) {
        const size_t index = m_nextEvent++;
        const eop::NoteEvent &event = m_song.events[index];
        if (event.isNoteOn())
            noteOn(event, index);
        else
            noteOff(event, index);
    }
}

void SongPlayer::tick()
{
    if (!m_playing)
        return;

    const double elapsed = static_cast<double>(m_clock.elapsed()) * m_speed;
    double position = m_startPositionMs + elapsed;

    if (hasAbLoop() && position >= m_abB){ releaseAll(); m_positionMs=m_abA; m_startPositionMs=m_abA; m_clock.restart(); rebuildActiveAt(m_abA,true); emit positionChanged(m_abA); return; }
    if (position > m_durationMs + (m_loop ? 0.0 : kTailMs)) {
        if (m_loop && m_durationMs > 0.0) {
            // Loop immediately at the end (no reverb tail) so practice loops
            // stay tight.  Any notes still ringing are cut, then we rewind.
            releaseAll();
            m_positionMs = 0.0;
            m_startPositionMs = 0.0;
            m_clock.restart();
            m_nextEvent = 0;
            // Skip events at exactly 0 so the first tick dispatches them.
            dispatch(0.0);
            emit positionChanged(0.0);
            return;
        }
        m_positionMs = m_durationMs;
        m_playing = false;
        m_timer.stop();
        releaseAll();
        emit positionChanged(m_positionMs);
        emit playingChanged(false);
        emit finished();
        return;
    }

    m_positionMs = position;
    dispatch(position + kScheduleLeadMs);
    emit positionChanged(position);
}

void SongPlayer::releaseAll()
{
    for (auto &live : m_live) {
        if (!live.released && m_audio)
            m_audio->noteOff(live.note);
        live.released = true;
    }
    m_live.clear();
    publishActive();
}

void SongPlayer::rebuildActiveAt(double ms, bool sound)
{
    // Any note that was sounding before the rebuild belongs to the old pitch
    // set (transpose/octave/hands/seek changes it). Release them first or they
    // keep ringing with no matching note-off.
    if (sound && m_audio && !m_live.empty())
        releaseAll();
    std::vector<LiveNote> state;
    for (const auto &event : m_song.events) {
        if (event.timeMs >= ms)
            break;
        if (event.isNoteOn()) {
            const bool left = isLeftNote(event.note);
            LiveNote live;
            live.sourceNote = event.note;
            live.note = applyTranspose(event.note, left);
            live.scanCode = event.scanCode;
            live.velocity = scaleVelocity(event.velocity, left);
            live.left = left;
            // Replace a stale note with the same key.
            state.erase(std::remove_if(state.begin(), state.end(),
                                       [&](const LiveNote &other) {
                                           return other.sourceNote == event.note
                                                  && other.scanCode == event.scanCode;
                                       }),
                        state.end());
            state.push_back(live);
        } else {
            for (auto it = state.begin(); it != state.end(); ++it) {
                if (it->sourceNote == event.note && it->scanCode == event.scanCode) {
                    state.erase(it);
                    break;
                }
            }
        }
    }

    m_live = state;
    m_nextEvent = 0;
    while (m_nextEvent < m_song.events.size()
           && m_song.events[m_nextEvent].timeMs < ms) {
        ++m_nextEvent;
    }

    if (sound && m_audio) {
        for (const auto &live : m_live) {
            if (live.note < 0 || live.note > 127)
                continue;
            const bool left = live.left;
            if (left ? !m_leftEnabled : !m_rightEnabled)
                continue;
            m_audio->noteOn(live.note, live.velocity);
        }
    }
    publishActive();
}

void SongPlayer::publishActive()
{
    QSet<int> notes;
    QSet<uint8_t> scanCodes;
    for (const auto &live : m_live) {
        if (live.released)
            continue;
        notes.insert(live.note);
        if (live.scanCode != 0)
            scanCodes.insert(live.scanCode);
    }
    if (notes == m_activeNotes && scanCodes == m_activeScanCodes)
        return;
    m_activeNotes = notes;
    m_activeScanCodes = scanCodes;
    emit activeChanged();
}
