// SPDX-License-Identifier: MIT
// Real-time score playback: turns parsed .eop events into synth notes.
#pragma once

#include "eop.h"

#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <cstdint>
#include <vector>

namespace audio {
class AudioEngine;
}

class SongPlayer : public QObject {
    Q_OBJECT
public:
    explicit SongPlayer(audio::AudioEngine *audio, QObject *parent = nullptr);

    void setSong(const eop::Song &song);
    const eop::Song &song() const { return m_song; }
    bool hasSong() const { return m_song.ok(); }

    void play();
    void pause();
    void stop();
    void toggle();

    bool isPlaying() const { return m_playing; }
    double positionMs() const { return m_positionMs; }
    double durationMs() const { return m_durationMs; }

    void seek(double ms);

    void setSpeed(double speed);
    double speed() const { return m_speed; }

    void setTranspose(int semitones);
    int transpose() const { return m_transpose; }

    void setLeftOctave(int octaves);
    int leftOctave() const { return m_leftOctave; }
    void setRightOctave(int octaves);
    int rightOctave() const { return m_rightOctave; }

    void setLeftDynamics(int value);   // 0..127, 100 is neutral
    int leftDynamics() const { return m_leftDynamics; }
    void setRightDynamics(int value);
    int rightDynamics() const { return m_rightDynamics; }

    void setSustain(bool left, bool right);
    bool sustainLeft() const { return m_sustainLeft; }
    bool sustainRight() const { return m_sustainRight; }

    void setHands(bool left, bool right);
    bool leftHandEnabled() const { return m_leftEnabled; }
    bool rightHandEnabled() const { return m_rightEnabled; }

    void setLoop(bool on) { m_loop = on; }
    void setAbLoop(double aMs,double bMs); void clearAbLoop(); bool hasAbLoop() const { return m_abA>=0 && m_abB>m_abA; } double abA() const {return m_abA;} double abB() const {return m_abB;}
    bool isLoop() const { return m_loop; }

    // Notes currently sounding (already transposed), for the keyboard.
    QSet<int> activeNotes() const { return m_activeNotes; }
    QSet<uint8_t> activeScanCodes() const { return m_activeScanCodes; }

signals:
    void positionChanged(double ms);
    void playingChanged(bool playing);
    void activeChanged();
    void finished();

private slots:
    void tick();

private:
    struct LiveNote {
        int sourceNote = 0;   // pitch as stored in the score
        int note = 0;         // transposed pitch sent to the synth
        uint8_t scanCode = 0;
        int velocity = 0;
        bool left = false;
        bool sustained = false;
        bool released = false;
        // Index of the note-on event in the score.  Matching releases by this
        // instead of by (note, scanCode) keeps repeated notes of the same
        // pitch independent - imported MIDI gives every event scanCode 0,
        // so the old match cut earlier notes short.
        size_t onEventIndex = 0;
    };

    void resetState();
    void releaseAll();
    void dispatch(double untilMs);
    void noteOn(const eop::NoteEvent &event, size_t eventIndex);
    void noteOff(const eop::NoteEvent &event, size_t eventIndex);
    void rebuildActiveAt(double ms, bool sound);
    void publishActive();

    int applyTranspose(int note, bool left) const;
    int scaleVelocity(int velocity, bool left) const;
    static bool isLeftNote(int note) { return note < 60; }
    static int sourceNoteFor(const eop::NoteEvent &event) { return event.note; }

    audio::AudioEngine *m_audio = nullptr;
    eop::Song m_song;
    QTimer m_timer;
    QElapsedTimer m_clock;

    double m_positionMs = 0.0;
    double m_startPositionMs = 0.0;
    double m_durationMs = 0.0;
    double m_speed = 1.0;

    int m_transpose = 0;
    int m_leftOctave = 0;
    int m_rightOctave = 0;
    int m_leftDynamics = 70;
    int m_rightDynamics = 100;

    bool m_sustainLeft = false;
    bool m_sustainRight = false;
    bool m_leftEnabled = true;
    bool m_rightEnabled = true;
    bool m_playing = false;
    bool m_loop = false;
    double m_abA=-1, m_abB=-1;

    size_t m_nextEvent = 0;
    std::vector<LiveNote> m_live;
    QSet<int> m_activeNotes;
    QSet<uint8_t> m_activeScanCodes;
};
