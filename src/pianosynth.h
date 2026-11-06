// SPDX-License-Identifier: MIT
// A small self-contained polyphonic piano synthesizer.
//
// It is intentionally dependency-free so the application does not need a
// SoundFont or a plugin host to make sound.  The model is additive: a handful
// of inharmonic partials with per-partial decay plus a short hammer transient.
//
// Rendering is wavetable based.  Every oscillator keeps a normalised phase and
// pre-computed increment/decay coefficients, so the inner loop only performs a
// table lookup and a multiply per partial.  That keeps the audio callback far
// below the real-time budget even with many sustained voices.
#pragma once

#include <QString>

#include <cstdint>
#include <vector>

namespace audio {

class PianoSynth {
public:
    enum class Preset {
        ConcertGrand = 0,
        BrightPiano = 1,
        SoftPiano = 2,
        ElectricPiano = 3,
    };

    explicit PianoSynth(int sampleRate = 44100);

    void setSampleRate(int sampleRate);
    int sampleRate() const { return m_sampleRate; }

    void setPreset(Preset preset);
    Preset preset() const { return m_preset; }
    static QString presetName(Preset preset);

    // General MIDI program (0..127).  When set, it selects the voicing family
    // instead of the coarse Preset enum.  Pass -1 to go back to presets.
    void setProgram(int program);
    int program() const { return m_program; }

    // Live tone shaping, applied to notes struck from now on (and to the
    // reverb/echo bus immediately).  All values are plain multipliers so the
    // UI can map a slider straight onto them.
    struct Tone {
        double decayScale = 1.0;    // 0.25..4 : how long a struck note rings
        double releaseMs = 30.0;    // 5..600   : silence after key release
        double sustainLevel = 0.0;  // 0..1     : pedal-ish hang while held
        double brightness = 1.0;    // 0.5..2   : partial tilt
        double detuneCents = 0.0;   // 0..25    : gentle chorus width
        double reverbMix = 0.0;     // 0..1
        double reverbSize = 0.5;    // 0..1     : room size
        double echoMix = 0.0;       // 0..1
        double echoMs = 220.0;      // 40..900  : echo spacing
        double echoFeedback = 0.25; // 0..0.85
    };
    void setTone(const Tone &tone);
    const Tone &tone() const { return m_tone; }

    // Master tuning for A4, in Hz (415 .. 466).
    void setTuning(double hz);
    double tuning() const { return m_tuning; }

    void noteOn(int midiNote, int velocity);
    void noteOff(int midiNote);
    void setSustain(bool on);
    bool sustain() const { return m_sustain; }
    void allNotesOff();
    void panic();

    void setVolume(float volume); // 0.0 .. 1.5
    float volume() const { return m_volume; }

    // Render interleaved stereo float samples in [-1, 1].
    void render(float *interleavedStereo, int frames);

    int activeVoiceCount() const;

private:
    static constexpr int kPartials = 8;
    static constexpr int kMaxVoices = 96;

    struct Voice {
        bool active = false;
        bool releasing = false;
        bool sustained = false;
        int note = 0;
        float velocity = 0.0f;
        float velocityGain = 0.0f;
        float baseFrequency = 0.0f;
        double age = 0.0;

        float phase[kPartials] = {};
        float phaseInc[kPartials] = {};
        float partialGain[kPartials] = {};
        float partialPeak[kPartials] = {};   // initial gain, for sustain floors
        float partialDecay[kPartials] = {};

        float panL = 0.707f;
        float panR = 0.707f;

        float noiseEnvelope = 0.0f;
        float noiseDecay = 0.0f;
        uint32_t noiseState = 0x12345678u;

        float envelope = 0.0f;
        float attackInc = 0.0f;
        float decayMul = 0.0f;
        float releaseMul = 0.0f;
        // Release-stage gain.  Separate from the partial decays because those
        // model the string ringing on; a released key must still stop.
        float releaseGain = 1.0f;

        uint64_t serial = 0;
    };

    int allocateVoice(int note);
    void processEffects(float *interleavedStereo, int frames);
    void resetEffects();
    float noise(Voice &voice) const;
    static float softClip(float value);
    static const float *sineTable();

    int m_sampleRate;
    float m_volume = 0.85f;
    bool m_sustain = false;
    uint64_t m_serial = 0;
    Preset m_preset = Preset::ConcertGrand;
    int m_program = -1;
    double m_tuning = 440.0;
    std::vector<Voice> m_voices;
    std::vector<int> m_active;

    Tone m_tone;
    // Simple Schroeder-style reverb: four combs + two all-passes per channel.
    static constexpr int kCombs = 4;
    std::vector<float> m_comb[2][kCombs];
    std::vector<float> m_allpass[2][2];
    size_t m_combPos[2][kCombs] = {};
    size_t m_allpassPos[2][2] = {};
    float m_combDamp[2][kCombs] = {};
    // Echo delay line.
    std::vector<float> m_echo[2];
    size_t m_echoPos = 0;
};

} // namespace audio
