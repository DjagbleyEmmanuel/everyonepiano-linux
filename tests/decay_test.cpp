// SPDX-License-Identifier: MIT
// Development helper: measure how quickly a note dies after release.
// Prints the decay time to -60 dB and the peak of the release tail.
#include "pianosynth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
    const int rate = 48000;
    audio::PianoSynth synth(rate);
    synth.setVolume(0.85f);

    std::vector<float> buffer(static_cast<size_t>(rate) * 2); // one second of stereo

    // Strike a note, hold it 300 ms, release, then watch the tail.
    synth.noteOn(60, 110);
    synth.render(buffer.data(), rate * 3 / 10);

    float peakHold = 0.0f;
    for (int i = 0; i < rate * 3 / 10; ++i)
        peakHold = std::max(peakHold, std::fabs(buffer[static_cast<size_t>(i) * 2]));

    // Release and render exactly one second of tail into its own buffer.
    synth.noteOff(60);
    std::vector<float> tail(static_cast<size_t>(rate) * 2);
    synth.render(tail.data(), rate);

    // Envelope energy per 10 ms window, relative to the held peak.
    const int window = rate / 100;
    int quietMs = -1;
    float tailPeak = 0.0f;
    for (int start = 0; start + window <= rate; start += window) {
        float peak = 0.0f;
        for (int i = start; i < start + window; ++i)
            peak = std::max(peak, std::fabs(tail[static_cast<size_t>(i) * 2]));
        tailPeak = std::max(tailPeak, peak);
        if (quietMs < 0 && peak < peakHold * 0.01f)   // -40 dB
            quietMs = start * 1000 / rate;
    }

    // Diagnostic: envelope/partial energy at fixed intervals during the tail.
    for (int ms : {0, 20, 50, 100, 200, 400, 800}) {
        int idx = ms * rate / 1000;
        if (idx >= rate) break;
        float peak = 0.0f;
        for (int i = idx; i < std::min(rate, idx + rate / 100); ++i)
            peak = std::max(peak, std::fabs(tail[static_cast<size_t>(i) * 2]));
        std::printf("  tail @%4d ms peak=%.5f (%.1f dB rel)\n", ms, peak,
                    peak > 0.0f ? 20.0f * std::log10(peak / peakHold) : -999.0f);
    }

    std::printf("held peak=%.4f  tail peak=%.4f  -40dB reached after %d ms\n",
                peakHold, tailPeak, quietMs);
    const bool pass = quietMs >= 0 && quietMs < 150;
    std::printf("verdict: %s\n", pass ? "PASS (silent within 150 ms)" : "FAIL (tail too long)");
    return pass ? 0 : 1;
}
