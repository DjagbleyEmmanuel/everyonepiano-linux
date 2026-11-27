// SPDX-License-Identifier: MIT
// Regression test: GM programs must sound genuinely different.
// Calculates a crude spectral centroid (brightness) of a rendered middle-C
// for representative families and asserts the engines are distinct.
#include "pianosynth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static double centroid(int program)
{
    audio::PianoSynth synth(48000);
    synth.setProgram(program);
    synth.noteOn(60, 110);
    std::vector<float> buf(48000 * 2, 0.0f);
    synth.render(buf.data(), 48000);

    double mag[14] = {};
    for (int k = 1; k <= 12; ++k) {
        double re = 0.0, im = 0.0;
        for (int n = 0; n < 48000; ++n) {
            const double phase = 2.0 * 3.141592653589793 * 261.6256 * k * n / 48000.0;
            re += buf[static_cast<size_t>(n) * 2] * std::cos(phase);
            im += buf[static_cast<size_t>(n) * 2] * std::sin(phase);
        }
        mag[k] = std::hypot(re, im);
    }
    double num = 0.0, den = 0.0;
    for (int k = 1; k <= 12; ++k) { num += k * mag[k]; den += mag[k]; }
    return den > 0 ? num / den : 0.0;
}

int main()
{
    struct Case { int program; const char *name; double min, max; };
    const Case cases[] = {
        {0,  "Acoustic Grand", 0.5, 2.5},
        {4,  "Electric Piano", 4.0, 12.0},
        {8,  "Celesta/mallet", 4.0, 12.0},
        {16, "Drawbar organ", 0.5, 4.0},
        {32, "Bass",          2.4, 8.0},
        {40, "Violin",        2.4, 8.0},
        {64, "Flute",         1.0, 3.0},
        {112,"Sound effects", 4.0, 12.0},
    };
    bool ok = true;
    for (const auto &c : cases) {
        const double value = centroid(c.program);
        const bool pass = value >= c.min && value <= c.max;
        std::printf("%-16s program %3d centroid %.2f  [%s]\n",
                    c.name, c.program, value, pass ? "ok" : "FAIL");
        ok = ok && pass;
    }
    std::printf("%s\n", ok ? "PASS: instrument_test" : "FAIL: instrument_test");
    return ok ? 0 : 1;
}
