// SPDX-License-Identifier: MIT
// Development helper: stress-test the synth's real-time budget.
#include "pianosynth.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
    audio::PianoSynth synth(48000);
    synth.setVolume(0.9f);

    // A dense chord plus a stream of notes, similar to a busy piano passage.
    for (int note = 36; note < 96; ++note)
        synth.noteOn(note, 90);

    constexpr int sampleRate = 48000;
    constexpr int frames = sampleRate / 1000 * 60; // 60 ms buffers
    std::vector<float> buffer(static_cast<size_t>(frames) * 2);

    double worstMs = 0.0;
    double totalMs = 0.0;
    int buffers = 0;
    float peak = 0.0f;
    bool finite = true;

    const auto start = std::chrono::steady_clock::now();
    for (int block = 0; block < 200; ++block) {
        // Retrigger a few notes to keep the voice pool busy.
        if (block % 10 == 0) {
            for (int note = 48; note < 72; note += 6)
                synth.noteOn(note, 100);
        }
        const auto before = std::chrono::steady_clock::now();
        synth.render(buffer.data(), frames);
        const auto after = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(after - before).count();
        worstMs = std::max(worstMs, ms);
        totalMs += ms;
        ++buffers;
        for (const float value : buffer) {
            if (!std::isfinite(value)) {
                finite = false;
                break;
            }
            peak = std::max(peak, std::abs(value));
        }
    }
    const auto end = std::chrono::steady_clock::now();
    const double wallMs = std::chrono::duration<double, std::milli>(end - start).count();

    std::printf("buffers=%d wall=%.1fms avg=%.3fms worst=%.3fms peak=%.3f finite=%s\n",
                buffers, wallMs, totalMs / buffers, worstMs, peak,
                finite ? "yes" : "no");
    std::printf("real-time factor: %.1fx\n", (buffers * 60.0) / wallMs);
    return (finite && worstMs < 60.0) ? 0 : 1;
}
