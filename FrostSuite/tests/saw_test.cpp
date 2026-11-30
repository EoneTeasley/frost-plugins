// kit/saw.hpp: the sawtooth is a sawtooth, and its rounded jump keeps it from folding back (aliasing) as a naive ramp does.
//   clang++ -std=c++17 -O2 tests/saw_test.cpp -o /tmp/saw_test && /tmp/saw_test
// Failing control: -DSAW_NAIVE_CONTROL tests a plain ramp (no rounding) in its place: "folds back far less" must FAIL.
// The measure: the wave against a perfect band-limited sawtooth built from its harmonics (every one under half the sample
// rate, each 1/k), sample for sample. What is left is what folded back, plus the rounding's own small error.
#include "../kit/saw.hpp"
#include <cmath>
#include <cstdio>
#include <vector>
int main() {
    int bad = 0; auto check = [&](bool ok, const char *what, double v, double w) { std::printf("  %s  %s (%.4g, %.4g)\n", ok ? "ok  " : "FAIL", what, v, w); bad += !ok; };
    auto under = [](double phase, double step) {
#ifndef SAW_NAIVE_CONTROL
        return frost::saw(phase, step);
#else
        (void)step; return 2 * phase - 1;
#endif
    };
    auto error = [&](double hz, double sr, bool naive) {   // rms against the perfect wave, against the perfect wave's rms
        const double step = hz / sr; const int n = (int)sr / 2; double phase = 0.123, e = 0, p = 0;
        for (int i = 0; i < n; i++) {
            double ideal = 0;
            for (int k = 1; k * hz < sr / 2; k++) ideal -= 2 / M_PI * std::sin(2 * M_PI * k * phase) / k;
            const double y = naive ? 2 * phase - 1 : under(phase, step);
            e += (y - ideal) * (y - ideal); p += ideal * ideal;
            phase += step; if (phase >= 1) phase -= 1;
        }
        return std::sqrt(e / p);
    };
    // high up, where a naive ramp folds back the most: A7 at 44.1 kHz
    const double ours = error(3520, 44100, false), naive = error(3520, 44100, true);
    check(ours < 0.5 * naive, "at 3520 Hz it is under half as far from a perfect sawtooth as a naive ramp (ours, naive)", ours, naive);
    // low down it is simply a sawtooth: 110 Hz is within 3% of the perfect wave (the perfect wave rings by its jump; that
    // ringing is most of the 3%) and closer to it than a naive ramp
    const double low = error(110, 48000, false), lowNaive = error(110, 48000, true);
    check(low < 0.03 && low < lowNaive, "at 110 Hz it is the sawtooth itself, within 3% and closer than a naive ramp (ours, naive)", low, lowNaive);
    // the correction is nothing away from the jump
    check(frost::sawJump(0.5, 0.01) == 0 && frost::sawJump(0.02, 0.01) == 0, "sawJump is 0 away from the jump (at 0.5, at 0.02)", frost::sawJump(0.5, 0.01), frost::sawJump(0.02, 0.01));
    std::printf("%s\n", bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
