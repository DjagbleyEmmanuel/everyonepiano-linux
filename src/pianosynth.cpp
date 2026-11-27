// SPDX-License-Identifier: MIT
#include "pianosynth.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cmath>

namespace audio {
namespace {

constexpr int kTableSize = 4096;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline double midiToFrequency(int note, double tuning)
{
    return tuning * std::pow(2.0, (note - 69) / 12.0);
}

const float *sineTableData()
{
    // kTableSize + 1 entries so linear interpolation never wraps.
    static const std::vector<float> table = [] {
        std::vector<float> values(kTableSize + 1);
        for (int i = 0; i <= kTableSize; ++i)
            values[static_cast<size_t>(i)] =
                static_cast<float>(std::sin(kTwoPi * i / kTableSize));
        return values;
    }();
    return table.data();
}

inline float lookupSine(float phase)
{
    if (!std::isfinite(phase))
        return 0.0f;
    // Wrap the phase — FM and vibrato routinely push it outside [0,1).
    // Clamping to 0 produced hard discontinuities (clicks) and killed sidebands.
    phase = phase - std::floor(phase);
    if (phase < 0.0f) phase += 1.0f;
    const float pos = phase * kTableSize;
    int index = static_cast<int>(pos);
    if (index < 0)
        index = 0;
    if (index > kTableSize - 1)
        index = kTableSize - 1;
    const float fraction = pos - static_cast<float>(index);
    const float *table = sineTableData();
    const float a = table[index];
    const float b = table[index + 1];
    return a + (b - a) * fraction;
}

inline float waveSaw(float phase)
{
    return 2.0f * phase - 1.0f;
}
inline float waveSquare(float phase)
{
    const float s = std::sin(6.28318530718f * phase);
    return std::tanh(3.0f * s);
}
inline float wavePulse(float phase)
{
    const float s = std::sin(6.28318530718f * phase);
    return std::tanh(4.0f * s) * (phase < 0.35f ? 1.0f : 0.75f);
}
inline float waveTriangle(float phase)
{
    return 1.0f - 4.0f * std::fabs(phase - 0.5f);
}

} // namespace

const float *PianoSynth::sineTable()
{
    return sineTableData();
}

float PianoSynth::lookupWave(float phase, int engine, const PianoSynth::Voice &voice)
{
    switch (engine) {
    case 1: { // FM electric piano / bell
        const float mod = std::sin(kTwoPi * phase * voice.fmRatio);
        return lookupSine(phase + voice.fmDepth * mod);
    }
    case 2: return lookupSine(phase); // organ drawbars are sine partials
    case 3: return waveTriangle(phase) * 0.8f + lookupSine(phase) * 0.2f; // pluck
    case 4: case 6: return waveSaw(phase);       // bass / brass
    case 5: return waveSaw(phase) * 0.85f + waveTriangle(phase) * 0.15f; // strings
    case 7: case 9: return waveSquare(phase);    // reed / synth lead
    case 8: return waveTriangle(phase) * 0.7f + lookupSine(phase) * 0.3f; // flute
    case 10: return waveTriangle(phase);         // pad
    case 11: { // mallet / metallic
        const float mod = std::sin(kTwoPi * phase * voice.fmRatio);
        return lookupSine(phase + voice.fmDepth * mod) * 0.85f;
    }
    case 12: return waveTriangle(phase);         // ethnic pluck
    case 13: return lookupSine(phase) * 0.5f;    // noise added separately
    default: return lookupSine(phase);           // piano: additive partials
    }
}

PianoSynth::PianoSynth(int sampleRate)
    : m_sampleRate(sampleRate > 0 ? sampleRate : 44100)
    , m_voices(kMaxVoices)
{
    resetEffects();
}

void PianoSynth::resetEffects()
{
    // Prime-number-ish comb delays (in ms) so the reverb tail does not flutter.
    static constexpr double kCombMs[kCombs] = {29.7, 37.1, 41.1, 43.7};
    static constexpr double kAllPassMs[2] = {5.0, 1.7};
    for (int ch = 0; ch < 2; ++ch) {
        const int spread = ch == 0 ? 0 : 23;   // decorrelate the channels
        for (int i = 0; i < kCombs; ++i) {
            const size_t length = static_cast<size_t>(
                (kCombMs[i] * m_sampleRate) / 1000.0) + static_cast<size_t>(spread);
            m_comb[ch][i].assign(std::max<size_t>(length, 1), 0.0f);
            m_combPos[ch][i] = 0;
            m_combDamp[ch][i] = 0.0f;
        }
        for (int i = 0; i < 2; ++i) {
            const size_t length = static_cast<size_t>(
                (kAllPassMs[i] * m_sampleRate) / 1000.0) + static_cast<size_t>(spread);
            m_allpass[ch][i].assign(std::max<size_t>(length, 1), 0.0f);
            m_allpassPos[ch][i] = 0;
        }
        // Up to 1 s of echo.
        m_echo[ch].assign(static_cast<size_t>(m_sampleRate), 0.0f);
    }
    m_echoPos = 0;
}

void PianoSynth::setTone(const Tone &tone)
{
    m_tone = tone;
    // Keep every value in a range the render loop can trust.
    m_tone.decayScale = std::clamp(tone.decayScale, 0.15, 6.0);
    m_tone.releaseMs = std::clamp(tone.releaseMs, 5.0, 800.0);
    m_tone.sustainLevel = std::clamp(tone.sustainLevel, 0.0, 0.95);
    m_tone.brightness = std::clamp(tone.brightness, 0.25, 3.0);
    m_tone.detuneCents = std::clamp(tone.detuneCents, 0.0, 40.0);
    m_tone.reverbMix = std::clamp(tone.reverbMix, 0.0, 1.0);
    m_tone.reverbSize = std::clamp(tone.reverbSize, 0.0, 1.0);
    m_tone.echoMix = std::clamp(tone.echoMix, 0.0, 1.0);
    m_tone.echoMs = std::clamp(tone.echoMs, 30.0, 900.0);
    m_tone.echoFeedback = std::clamp(tone.echoFeedback, 0.0, 0.85);
    m_tone.eqLow = std::clamp(tone.eqLow,-12.0,12.0);
    m_tone.eqMid = std::clamp(tone.eqMid,-12.0,12.0);
    m_tone.eqHigh = std::clamp(tone.eqHigh,-12.0,12.0);
    m_tone.vibrato = std::clamp(tone.vibrato,0.0,1.0);
    rebuildEq();
}

void PianoSynth::setSampleRate(int sampleRate)
{
    if (sampleRate > 0)
        m_sampleRate = sampleRate;
}

void PianoSynth::setPreset(Preset preset)
{
    m_preset = preset;
    m_program = -1;   // an explicit preset wins over a GM program
}

void PianoSynth::setProgram(int program)
{
    m_program = (program >= 0 && program <= 127) ? program : -1;
}
void PianoSynth::setDrumKit(int kit){ m_drumKit = kit; }
void PianoSynth::setPitchBend(int bend){ m_pitchBend = std::clamp(bend,-8192,8191); }
void PianoSynth::setChannelPressure(int p){ m_channelPressure=std::clamp(p,0,127); }
void PianoSynth::setPolyAftertouch(int n,int p){ m_polyNote=n; m_polyPressure=std::clamp(p,0,127); }
void PianoSynth::rebuildEq(){
    // 3 biquads: low shelf 200Hz, peaking 1kHz, high shelf 4kHz, Q=0.7
    const double fs=m_sampleRate; const double pi=3.141592653589793;
    auto shelf=[&](Biquad &bq,double f0,double gainDb,bool low){
        double A=std::pow(10,gainDb/40.0); double w=2*pi*f0/fs; double cosw=std::cos(w); double sinw=std::sin(w); double alpha=sinw/(2*0.7071);
        if(low){ bq.b0=A*((A+1)+(A-1)*cosw+2*std::sqrt(A)*alpha); bq.b1=-2*A*((A-1)+(A+1)*cosw); bq.b2=A*((A+1)+(A-1)*cosw-2*std::sqrt(A)*alpha); bq.a0=(A+1)-(A-1)*cosw+2*std::sqrt(A)*alpha; bq.a1=2*((A-1)-(A+1)*cosw); bq.a2=(A+1)-(A-1)*cosw-2*std::sqrt(A)*alpha; }
        else { bq.b0=A*((A+1)-(A-1)*cosw+2*std::sqrt(A)*alpha); bq.b1=2*A*((A-1)-(A+1)*cosw); bq.b2=A*((A+1)-(A-1)*cosw-2*std::sqrt(A)*alpha); bq.a0=(A+1)+(A-1)*cosw+2*std::sqrt(A)*alpha; bq.a1=-2*((A-1)+(A+1)*cosw); bq.a2=(A+1)+(A-1)*cosw-2*std::sqrt(A)*alpha; }
        double a0=bq.a0; bq.b0/=a0; bq.b1/=a0; bq.b2/=a0; bq.a1/=a0; bq.a2/=a0;
    };
    auto peak=[&](Biquad &bq,double f0,double gainDb){
        double A=std::pow(10,gainDb/40.0); double w=2*pi*f0/fs; double cosw=std::cos(w); double sinw=std::sin(w); double alpha=sinw/(2*1.0);
        bq.b0=1+alpha*A; bq.b1=-2*cosw; bq.b2=1-alpha*A; bq.a0=1+alpha/A; bq.a1=-2*cosw; bq.a2=1-alpha/A;
        double a0=bq.a0; bq.b0/=a0; bq.b1/=a0; bq.b2/=a0; bq.a1/=a0; bq.a2/=a0;
    };
    for(int ch=0;ch<2;ch++){ Biquad* q = ch?m_eqR:m_eqL; shelf(q[0],200,m_tone.eqLow,true); peak(q[1],1000,m_tone.eqMid); shelf(q[2],4000,m_tone.eqHigh,false); }
}

QString PianoSynth::presetName(Preset preset)
{
    switch (preset) {
    case Preset::BrightPiano:
        return QStringLiteral("Bright Piano");
    case Preset::SoftPiano:
        return QStringLiteral("Soft Piano");
    case Preset::ElectricPiano:
        return QStringLiteral("Electric Piano");
    case Preset::ConcertGrand:
    default:
        return QStringLiteral("Concert Grand");
    }
}

void PianoSynth::setTuning(double hz)
{
    if (!std::isfinite(hz))
        return;
    m_tuning = std::clamp(hz, 400.0, 480.0);
}

int PianoSynth::allocateVoice(int note)
{
    // Re-use a voice already sounding the same note (retrigger).
    for (const int index : m_active) {
        Voice &voice = m_voices[static_cast<size_t>(index)];
        if (voice.active && voice.note == note && !voice.releasing)
            return index;
    }
    // Prefer a completely free voice.
    for (int index = 0; index < kMaxVoices; ++index) {
        if (!m_voices[static_cast<size_t>(index)].active) {
            m_active.push_back(index);
            return index;
        }
    }
    // Otherwise steal the oldest releasing voice, then the oldest voice.
    int best = -1;
    for (const int index : m_active) {
        const Voice &voice = m_voices[static_cast<size_t>(index)];
        if (!voice.releasing && voice.sustained)
            continue;
        if (best < 0 || voice.serial < m_voices[static_cast<size_t>(best)].serial)
            best = index;
    }
    if (best < 0) {
        best = m_active.front();
        for (const int index : m_active) {
            if (m_voices[static_cast<size_t>(index)].serial
                < m_voices[static_cast<size_t>(best)].serial)
                best = index;
        }
    }
    return best;
}

float PianoSynth::noise(Voice &voice) const
{
    // xorshift32, cheap and good enough for a hammer transient.
    uint32_t x = voice.noiseState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    voice.noiseState = x;
    return static_cast<float>(static_cast<int32_t>(x)) / 2147483648.0f;
}

void PianoSynth::noteOn(int midiNote, int velocity)
{
    if (midiNote < 0 || midiNote > 127)
        return;
    const int index = allocateVoice(midiNote);
    Voice *voice = &m_voices[static_cast<size_t>(index)];
    *voice = Voice{};
    voice->active = true;
    voice->note = midiNote;
    voice->velocity = std::clamp(velocity, 0, 127) / 127.0f;
    voice->velocityGain = std::pow(voice->velocity, 1.6f);
    voice->baseFrequency = static_cast<float>(midiToFrequency(midiNote, m_tuning));
    { double bc=(m_pitchBend/8192.0)*200.0; voice->baseFrequency *= (float)std::pow(2.0, bc/1200.0); }
    voice->serial = ++m_serial;
    voice->noiseState = 0x9e3779b9u ^ static_cast<uint32_t>(midiNote * 2654435761u);
    // Drum kits: synthesize percussion instead of piano partials
    if(m_drumKit>=0){
        voice->isDrum=true;
        // GM drum map: 36 kick, 38/40 snare, 42 closed hat, 46 open hat, 45/47/48 toms, 39 clap, 49/57 crash, 51/59 ride
        if(midiNote==36||midiNote==35) voice->drumType=0;
        else if(midiNote==38||midiNote==40) voice->drumType=1;
        else if(midiNote==42||midiNote==44) voice->drumType=2;
        else if(midiNote==46) voice->drumType=3;
        else if(midiNote==45||midiNote==47||midiNote==48||midiNote==43) voice->drumType=4;
        else if(midiNote==39) voice->drumType=5;
        else voice->drumType=6;
        voice->drumFreq = (voice->drumType==0? 55.0f : voice->drumType==4? 120.0f : 180.0f);
        voice->drumDecay = voice->drumType==2? 0.999f : voice->drumType==3? 0.998f : 0.995f;
        voice->decayMul=0.999f; voice->releaseMul=0.995f; voice->envelope=1.0f;
        // keep normal partial setup for tom/cymbal body - fall through otherwise
        if(voice->drumType==0||voice->drumType==1||voice->drumType==5){ /* percussive only */ }
    }
    // Pitch bend: +/-2 semitones
    {
        double bendCents = (m_pitchBend/8192.0)*200.0;
        double ratio = std::pow(2.0, bendCents/1200.0);
        // applied below to baseFrequency after tuning calc - we store and apply after
        voice->pitchBendCents = (float)bendCents; (void)ratio;
    }

    // Per-preset voicing.  The differences are deliberately audible but stay
    // within the same additive model so the CPU cost is unchanged.
    // Tight, percussive decay: notes speak then die in well under a second
    // so rapid playing never piles into an echoing wash.
    double gainExponent = 1.25;
    double inharmonicity = 0.00035;
    double decayBase = 3.5;
    double decayScale = 0.0025;
    double partialDecay = 0.90;
    double noiseLevel = 1.0;
    double attackSeconds = 0.004;
    bool oddOnly = false;
    // Timbre tilt: how quickly upper partials fall off for non-piano voices.
    double tilt = 0.0;
    // Sustained instruments (organ, strings, pads) hold their level instead
    // of decaying away like a struck string.
    bool sustaining = false;

    // A General MIDI program number overrides the simple preset with a wider
    // family of voicings, so the instrument list is not just four pianos.
    if (m_program >= 0) {
        const int family = m_program / 8;      // 0..15
        switch (family) {
        case 0:  // Piano
            if (m_program == 0 || m_program == 1) {
                gainExponent = m_program == 1 ? 0.95 : 1.25;
                decayBase = m_program == 1 ? 4.6 : 3.5;
            } else if (m_program <= 3) {
                gainExponent = 1.5; decayBase = 3.0; noiseLevel = 0.7;
            } else if (m_program <= 5) {
                oddOnly = true; gainExponent = 1.9; decayBase = 1.4;
                partialDecay = 0.18; noiseLevel = 0.08;
            } else if (m_program == 6) {         // Harpsichord
                oddOnly = true; gainExponent = 0.9; decayBase = 6.0;
                noiseLevel = 1.6; attackSeconds = 0.001;
            } else {                              // Clavinet
                oddOnly = true; gainExponent = 1.1; decayBase = 7.0;
                noiseLevel = 1.4; attackSeconds = 0.001;
            }
            break;
        case 1:  // Chromatic percussion
            oddOnly = true;
            gainExponent = 1.05;
            decayBase = 2.2;
            partialDecay = 0.35;
            noiseLevel = 0.25;
            attackSeconds = 0.001;
            tilt = 0.4;
            break;
        case 2:  // Organ
            sustaining = true;
            gainExponent = 0.75;
            decayBase = 0.25;
            partialDecay = 0.02;
            noiseLevel = 0.05;
            attackSeconds = 0.008;
            break;
        case 3:  // Guitar
            gainExponent = 1.15;
            decayBase = 4.0;
            partialDecay = 0.8;
            noiseLevel = 0.9;
            attackSeconds = 0.002;
            break;
        case 4:  // Bass
            gainExponent = 1.7;
            decayBase = 2.6;
            partialDecay = 0.6;
            noiseLevel = 0.5;
            break;
        case 5:  // Strings
            sustaining = true;
            gainExponent = 1.55;
            decayBase = 0.35;
            partialDecay = 0.10;
            noiseLevel = 0.15;
            attackSeconds = 0.045;
            break;
        case 6:  // Ensemble
            sustaining = true;
            gainExponent = 1.7;
            decayBase = 0.30;
            partialDecay = 0.07;
            noiseLevel = 0.1;
            attackSeconds = 0.070;
            break;
        case 7:  // Brass
            sustaining = true;
            gainExponent = 1.0;
            decayBase = 0.45;
            partialDecay = 0.12;
            noiseLevel = 0.25;
            attackSeconds = 0.030;
            break;
        case 8:  // Reed
            sustaining = true;
            oddOnly = true;
            gainExponent = 0.95;
            decayBase = 0.40;
            partialDecay = 0.10;
            noiseLevel = 0.3;
            attackSeconds = 0.025;
            break;
        case 9:  // Pipe
            sustaining = true;
            oddOnly = true;
            gainExponent = 1.5;
            decayBase = 0.30;
            partialDecay = 0.06;
            noiseLevel = 0.35;
            attackSeconds = 0.035;
            break;
        case 10: case 11:  // Synth lead / pad
            sustaining = family == 11;
            gainExponent = family == 11 ? 1.9 : 1.2;
            decayBase = family == 11 ? 0.25 : 1.2;
            partialDecay = family == 11 ? 0.03 : 0.15;
            noiseLevel = 0.0;
            attackSeconds = family == 11 ? 0.120 : 0.004;
            tilt = 0.2;
            break;
        case 12: case 13:  // Synth effects / ethnic
            sustaining = true;
            gainExponent = 1.35;
            decayBase = 0.35;
            partialDecay = 0.05;
            noiseLevel = 0.2;
            attackSeconds = 0.060;
            tilt = 0.3;
            break;
        case 14:  // Percussive
            oddOnly = true;
            gainExponent = 1.0;
            decayBase = 5.5;
            partialDecay = 0.5;
            noiseLevel = 0.7;
            attackSeconds = 0.001;
            break;
        case 15:  // Sound effects
            sustaining = true;
            gainExponent = 1.2;
            decayBase = 0.4;
            partialDecay = 0.08;
            noiseLevel = 0.9;
            attackSeconds = 0.020;
            tilt = 0.5;
            break;
        default:
            break;
        }
    } else switch (m_preset) {
    case Preset::BrightPiano:
        gainExponent = 0.92;
        inharmonicity = 0.00045;
        decayBase = 5.0;
        decayScale = 0.0032;
        partialDecay = 0.60;
        noiseLevel = 1.45;
        attackSeconds = 0.002;
        break;
    case Preset::SoftPiano:
        gainExponent = 1.85;
        inharmonicity = 0.00022;
        decayBase = 2.2;
        decayScale = 0.0016;
        partialDecay = 1.10;
        noiseLevel = 0.35;
        attackSeconds = 0.012;
        break;
    case Preset::ElectricPiano:
        gainExponent = 1.9;
        inharmonicity = 0.0;
        decayBase = 1.2;
        decayScale = 0.0008;
        partialDecay = 0.18;
        noiseLevel = 0.06;
        attackSeconds = 0.002;
        oddOnly = true;
        break;
    case Preset::ConcertGrand:
    default:
        break;
    }

    // ---- Per-instrument synthesis engine ----------------------------------
    // Every GM family now uses a genuinely different oscillator/filter model
    // instead of re-tuning the same additive piano.
    int engine = 0;
    float filterBase = 0.0f;
    float filterSweep = 0.0f;
    float fmRatio = 2.0f;
    float fmDepth = 0.0f;
    float noiseMix = 0.0f;
    if (m_program >= 0) {
        const int family = m_program / 8;
        const int v = m_program % 8;
        switch (family) {
        case 0:  engine = (m_program == 4 || m_program == 5) ? 1 : 0;
                 if (engine == 1) { fmRatio = 2.0f + v * 0.25f; fmDepth = 0.7f; }
                 break;
        case 1:  engine = 11; fmRatio = 3.0f + v * 0.5f; fmDepth = 2.2f; break;
        case 2:  engine = 2; break;
        case 3:  engine = 3; filterBase = 0.22f; break;
        case 4:  engine = 4; filterBase = 0.30f + v * 0.02f; break;
        case 5:  engine = 5; filterBase = 0.20f + v * 0.03f; attackSeconds = 0.08f; break;
        case 6:  engine = 5; filterBase = 0.26f; attackSeconds = 0.12f; break;
        case 7:  engine = 6; filterBase = 0.14f; filterSweep = 0.0025f; break;
        case 8:  engine = 7; filterBase = 0.18f; break;
        case 9:  engine = 8; noiseMix = 0.035f; break;
        case 10: engine = 9; filterBase = 0.20f; break;
        case 11: engine = 10; filterBase = 0.16f; attackSeconds = 0.15f; break;
        case 12: engine = 9; filterBase = 0.24f; break;
        case 13: engine = 12; filterBase = 0.25f; break;
        case 14: engine = 11; fmRatio = 4.0f; fmDepth = 3.0f; break;
        default: engine = 13; noiseMix = 0.18f; break;
        }
    } else {
        switch (m_preset) {
        case Preset::ElectricPiano: engine = 1; fmRatio = 2.0f; fmDepth = 0.8f; break;
        default: engine = 0; break;
        }
    }
    voice->waveEngine = engine;
    voice->filterCoeff = filterBase;
    voice->filterSweep = filterSweep;
    voice->fmRatio = fmRatio;
    voice->fmDepth = fmDepth;
    voice->noiseMix = noiseMix;
    voice->filterState = 0.0f;

    voice->noiseEnvelope = static_cast<float>((0.06 + 0.10 * voice->velocity) * noiseLevel);
    voice->noiseDecay = 0.9965f;

    const double sampleRate = m_sampleRate;
    const double nyquist = sampleRate * 0.5;

    // Lower notes sit slightly left, higher notes slightly right.
    const float pan = std::clamp((midiNote - 60) / 72.0f, -0.55f, 0.55f);
    const float angle = (pan + 1.0f) * static_cast<float>(kPi) * 0.25f;
    voice->panL = std::cos(angle);
    voice->panR = std::sin(angle);

    // Attack and decay are expressed as per-sample multipliers.
    voice->attackInc = static_cast<float>(1.0 / (attackSeconds * sampleRate));
    // Sustained instruments hold level while the key is down, so their
    // amplitude decay is effectively removed; release still cuts them.
    // Live tone shaping multiplies the built-in decay: >1 rings longer.
    const double toneDecay = sustaining ? 0.05 / std::max(0.2, m_tone.decayScale)
                                        : (decayBase + voice->baseFrequency * decayScale)
                                              / std::max(0.15, m_tone.decayScale);
    voice->decayMul = static_cast<float>(std::exp(-toneDecay / sampleRate));
    // Release is a real time in ms, so the slider maps directly to what is heard.
    const double releasePerSample = -1.0 / std::max(1.0, m_tone.releaseMs * sampleRate / 1000.0);
    voice->releaseMul = static_cast<float>(std::exp(releasePerSample));
    // Detune gives a gentle chorus by nudging the fundamental off pitch.
    if (m_tone.detuneCents > 0.0) {
        const double ratio = std::pow(2.0, m_tone.detuneCents / 1200.0);
        voice->baseFrequency *= static_cast<float>(ratio);
    }
    // A non-zero sustain level keeps the note alive while the key is held.
    const float sustainFloor = static_cast<float>(m_tone.sustainLevel);

    for (int h = 0; h < kPartials; ++h) {
        const double harmonic = h + 1.0;
        const double frequency = voice->baseFrequency * harmonic
                                 * std::sqrt(1.0 + inharmonicity * harmonic * harmonic);
        if (frequency >= nyquist || frequency <= 0.0) {
            voice->partialGain[h] = 0.0f;
            voice->partialDecay[h] = 1.0f;
            continue;
        }
        // Non-additive engines use one rich oscillator waveform; only the
        // piano and organ keep their additive partial series.
        if (engine != 0 && engine != 2) {
            voice->phaseInc[h] = static_cast<float>(voice->baseFrequency / sampleRate);
            voice->partialGain[h] = h == 0 ? 1.0f : 0.0f;
            voice->partialPeak[h] = h == 0 ? 1.0f : 0.0f;
            voice->partialDecay[h] = 1.0f;
            continue;
        }
        double drawbar = 1.0;
        if (engine == 2) {
            static const double kDrawbars[8] = {8, 8, 6, 6, 4, 4, 3, 3};
            drawbar = kDrawbars[h] / 8.0;
        }
        voice->phaseInc[h] = static_cast<float>(frequency / sampleRate);
        double gain = std::pow(harmonic, -gainExponent) * drawbar;
        if (oddOnly && (h % 2) == 1)
            gain *= 0.14;
        if (tilt > 0.0)
            gain *= std::exp(-tilt * (harmonic - 1.0));
        // Live brightness: >1 brightens, <1 darkens.
        if (m_tone.brightness != 1.0)
            gain *= std::pow(harmonic, -0.6 * (1.0 / std::max(0.25, m_tone.brightness) - 1.0));
        voice->partialGain[h] = static_cast<float>(gain);
        voice->partialPeak[h] = static_cast<float>(gain);
        // The per-harmonic string decay is what actually carries the audible
        // tail, so it has to follow the live "tone length" control as well.
        voice->partialDecay[h] = static_cast<float>(
            std::exp(-harmonic * partialDecay
                     / std::max(0.15, m_tone.decayScale) / sampleRate));
        // Randomised starting phases avoid a hard, synthetic attack.
        const uint32_t seed = voice->noiseState ^ static_cast<uint32_t>(h * 2654435761u);
        voice->phase[h] = static_cast<float>(seed & 0xffffu) / 65536.0f;
    }
}

void PianoSynth::noteOff(int midiNote)
{
    for (const int index : m_active) {
        Voice &voice = m_voices[static_cast<size_t>(index)];
        if (!voice.active || voice.note != midiNote)
            continue;
        if (m_sustain) {
            voice.sustained = true;
        } else {
            voice.releasing = true;
        }
    }
}

void PianoSynth::setSustain(bool on)
{
    m_sustain = on;
    if (!on) {
        for (const int index : m_active) {
            Voice &voice = m_voices[static_cast<size_t>(index)];
            if (voice.active && voice.sustained && !voice.releasing) {
                voice.sustained = false;
                voice.releasing = true;
            }
        }
    }
}

void PianoSynth::allNotesOff()
{
    for (const int index : m_active) {
        Voice &voice = m_voices[static_cast<size_t>(index)];
        if (voice.active && !voice.releasing) {
            voice.sustained = false;
            voice.releasing = true;
        }
    }
}

void PianoSynth::panic()
{
    for (auto &voice : m_voices)
        voice = Voice{};
    m_active.clear();
}

void PianoSynth::setVolume(float volume)
{
    if (!std::isfinite(volume))
        volume = 0.85f;
    m_volume = std::clamp(volume, 0.0f, 1.5f);
}

int PianoSynth::activeVoiceCount() const
{
    return static_cast<int>(m_active.size());
}

float PianoSynth::softClip(float value)
{
    // Cubic soft clip, transparent below ~0.7 and bounded above.
    if (value > 1.0f)
        return 1.0f;
    if (value < -1.0f)
        return -1.0f;
    return value - (value * value * value) / 3.0f;
}

void PianoSynth::render(float *interleavedStereo, int frames)
{
    if (!interleavedStereo || frames <= 0)
        return;
    const float invSampleRate = 1.0f / static_cast<float>(m_sampleRate);

    for (int frame = 0; frame < frames; ++frame) {
        float left = 0.0f;
        float right = 0.0f;

        for (size_t i = 0; i < m_active.size();) {
            Voice &voice = m_voices[static_cast<size_t>(m_active[i])];

            voice.age += invSampleRate;

            // Attack ramp followed by a smooth exponential decay.
            float envelope = voice.envelope;
            if (envelope < 1.0f) {
                envelope += voice.attackInc;
                if (envelope > 1.0f)
                    envelope = 1.0f;
            } else {
                envelope *= voice.decayMul;
            }
            // "Hold while pressed" keeps a note audible for as long as the key
            // is down, independent of how the string itself decays.
            if (!voice.releasing && m_tone.sustainLevel > 0.0)
                envelope = std::max(envelope, static_cast<float>(m_tone.sustainLevel));
            if (voice.releasing)
                voice.releaseGain *= voice.releaseMul;
            voice.envelope = envelope;

            // Voice ends when the release ramp has run out, or when the note
            // has decayed naturally to silence.
            if ((voice.releasing && voice.releaseGain < 0.0005f)
                || (envelope < 0.00035f && voice.age > 0.05)) {
                voice = Voice{};
                m_active[i] = m_active.back();
                m_active.pop_back();
                continue;
            }

            // Safety net: never keep a voice alive indefinitely.
            if (voice.age > 18.0) {
                voice.releasing = true;
                voice.releaseMul = std::min(voice.releaseMul, 0.9995f);
            }

            const bool holding = !voice.releasing && m_tone.sustainLevel > 0.001;
            const float holdingFloor = holding ? static_cast<float>(m_tone.sustainLevel) : 0.0f;
            float sample = 0.0f;
            const int partialsToRender = (m_active.size() > 32 ? 5 : kPartials);
            for (int h = 0; h < partialsToRender; ++h) {
                const float gain = voice.partialGain[h];
                // Higher partials decay faster, so once one is inaudible the
                // rest of the series can be skipped entirely -- unless the
                // "hold while pressed" floor keeps the note alive.
                if (gain < 1e-5f && !holding)
                    break;
                sample += lookupWave(voice.phase[h], voice.waveEngine, voice) * gain;
                // With a sustain floor the harmonics are kept from decaying to
                // nothing, so a held key keeps sounding until it is released.
                if (holding)
                    voice.partialGain[h] = std::max(gain * voice.partialDecay[h],
                                                    holdingFloor * voice.partialPeak[h]);
                else
                    voice.partialGain[h] = gain * voice.partialDecay[h];
                float phase = voice.phase[h] + voice.phaseInc[h];
                if (phase >= 1.0f)
                    phase -= 1.0f;
                voice.phase[h] = phase;
            }

            // One-pole low-pass: gives strings/brass/bass their own colour.
            if (voice.filterCoeff > 0.0f || voice.filterSweep > 0.0f) {
                const float coeff = std::clamp(voice.filterCoeff + voice.filterSweep * float(voice.age), 0.01f, 0.85f);
                voice.filterState += coeff * (sample - voice.filterState);
                sample = voice.filterState;
            }
            // Breath / effects noise (flutes, synth FX) — not just hammer noise.
            if (voice.noiseMix > 0.0f)
                sample += noise(voice) * voice.noiseMix * envelope;
            // Hammer noise, gone within ~25 ms.
            if (voice.noiseEnvelope > 0.0001f) {
                sample += noise(voice) * voice.noiseEnvelope;
                voice.noiseEnvelope *= voice.noiseDecay;
            }

            // Vibrato (mod wheel + tone vibrato)
            {
                double vibDepth = m_tone.vibrato + (m_channelPressure>0? m_channelPressure/127.0*0.5:0) + (m_polyNote==voice.note? m_polyPressure/127.0*0.5:0);
                if(vibDepth>0.001){
                    voice.vibratoPhase += 5.0f*invSampleRate;
                    if(voice.vibratoPhase>=1) voice.vibratoPhase-=1;
                    float lfo = lookupSine(voice.vibratoPhase);
                    sample *= (1.0f + float(vibDepth)*0.2f*lfo);
                }
            }
            // Drum synthesis overrides piano sample for percussive types
            if(voice.isDrum){
                float d=0;
                if(voice.drumType==0){ // kick: pitch drop
                    float f = voice.drumFreq + 120.0f*voice.releaseGain;
                    voice.drumPhase += f*invSampleRate; if(voice.drumPhase>=1) voice.drumPhase-=1;
                    d += lookupSine(voice.drumPhase)*1.2f;
                } else if(voice.drumType==1||voice.drumType==5){ // snare/clap: noise + 180Hz body
                    d += noise(voice)*0.7f + lookupSine(voice.drumPhase)*0.3f;
                    voice.drumPhase += 180.0f*invSampleRate; if(voice.drumPhase>=1) voice.drumPhase-=1;
                } else if(voice.drumType==2||voice.drumType==3){ d += noise(voice)*0.8f; }
                else if(voice.drumType==4){ voice.drumPhase += voice.drumFreq*invSampleRate; if(voice.drumPhase>=1) voice.drumPhase-=1; d += lookupSine(voice.drumPhase)*0.9f; }
                else { d += noise(voice)*0.5f + sample*0.3f; } // cymbal/ride
                sample = d;
            }
            // Sympathetic resonance: faint open-string ringing
            if(m_tone.resonance){
                sample += lookupSine(voice.phase[0]*1.5f)*0.02f; // subtle shimmer
            }
            const float gain = envelope * voice.releaseGain * voice.velocityGain * 0.28f;
            left += sample * gain * voice.panL;
            right += sample * gain * voice.panR;

            ++i;
        }

        left *= m_volume;
        right *= m_volume;
        interleavedStereo[frame * 2] = left;
        interleavedStereo[frame * 2 + 1] = right;
    }

    processEffects(interleavedStereo, frames);
    // Master EQ (3 biquads per channel) — skipped entirely when flat, so the
    // default tone costs zero extra CPU (was running 6 biquads/frame always).
    if (std::abs(m_tone.eqLow) > 0.05 || std::abs(m_tone.eqMid) > 0.05 || std::abs(m_tone.eqHigh) > 0.05) {
        auto runBiquad=[&](Biquad &bq, float x){
            double y = bq.b0*x + bq.b1*bq.x1 + bq.b2*bq.x2 - bq.a1*bq.y1 - bq.a2*bq.y2;
            bq.x2=bq.x1; bq.x1=x; bq.y2=bq.y1; bq.y1=y;
            return float(y);
        };
        for(int i=0;i<frames;i++){
            float l=interleavedStereo[i*2], r=interleavedStereo[i*2+1];
            l=runBiquad(m_eqL[0],l); l=runBiquad(m_eqL[1],l); l=runBiquad(m_eqL[2],l);
            r=runBiquad(m_eqR[0],r); r=runBiquad(m_eqR[1],r); r=runBiquad(m_eqR[2],r);
            interleavedStereo[i*2]=l; interleavedStereo[i*2+1]=r;
        }
    }

    for (int frame = 0; frame < frames; ++frame) {
        interleavedStereo[frame * 2] = softClip(interleavedStereo[frame * 2]);
        interleavedStereo[frame * 2 + 1] = softClip(interleavedStereo[frame * 2 + 1]);
    }
}

void PianoSynth::processEffects(float *stereo, int frames)
{
    const bool doReverb = m_tone.reverbMix > 0.001f;
    const bool doEcho = m_tone.echoMix > 0.001f;
    if (!doReverb && !doEcho)
        return;

    // Room size scales the comb feedback; a small room decays quickly.
    const float feedback = 0.70f + 0.24f * static_cast<float>(m_tone.reverbSize);
    const float damp = 0.25f + 0.45f * static_cast<float>(m_tone.reverbSize);
    const float wet = static_cast<float>(m_tone.reverbMix);
    const float echoMix = static_cast<float>(m_tone.echoMix);
    const float echoFb = static_cast<float>(m_tone.echoFeedback);
    const size_t echoDelay = std::max<size_t>(
        1, static_cast<size_t>(m_tone.echoMs * m_sampleRate / 1000.0));
    const size_t echoSize = m_echo[0].size();
    const float dry = 1.0f;

    for (int frame = 0; frame < frames; ++frame) {
        float out[2] = {stereo[frame * 2], stereo[frame * 2 + 1]};
        const float input = (out[0] + out[1]) * 0.5f;

        if (doEcho) {
            const size_t back = (m_echoPos + echoSize - std::min(echoDelay, echoSize)) % echoSize;
            const float delayed = m_echo[0][back];
            for (int ch = 0; ch < 2; ++ch)
                m_echo[ch][m_echoPos] = out[ch] + delayed * echoFb;
            out[0] += delayed * echoMix;
            out[1] += delayed * echoMix;
        }
        if (doEcho)
            m_echoPos = (m_echoPos + 1) % echoSize;

        if (doReverb) {
            float wetSum[2] = {0.0f, 0.0f};
            for (int ch = 0; ch < 2; ++ch) {
                for (int i = 0; i < kCombs; ++i) {
                    std::vector<float> &line = m_comb[ch][i];
                    const size_t pos = m_combPos[ch][i];
                    const float delayed = line[pos];
                    // One pole damping keeps the tail from getting metallic.
                    m_combDamp[ch][i] = delayed * (1.0f - damp) + m_combDamp[ch][i] * damp;
                    line[pos] = input + m_combDamp[ch][i] * feedback;
                    m_combPos[ch][i] = (pos + 1) % line.size();
                    wetSum[ch] += delayed;
                }
                wetSum[ch] *= 0.25f;
                for (int i = 0; i < 2; ++i) {
                    std::vector<float> &line = m_allpass[ch][i];
                    const size_t pos = m_allpassPos[ch][i];
                    const float delayed = line[pos];
                    const float value = wetSum[ch] + delayed * 0.5f;
                    line[pos] = value;
                    m_allpassPos[ch][i] = (pos + 1) % line.size();
                    wetSum[ch] = delayed - value * 0.5f;
                }
                out[ch] = dry * out[ch] + wetSum[ch] * wet;
            }
        }

        stereo[frame * 2] = out[0];
        stereo[frame * 2 + 1] = out[1];
    }
}

} // namespace audio
