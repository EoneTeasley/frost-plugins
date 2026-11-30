// yeern_fit: search the 808's DRIVE SHAPE / DRIVE / TONE for the harmonics measured on Yeern 101's held D#1
// (tools/harmonics.py on the song's bass stem, 150-400 ms after a hit). Prints the closest settings. Plays nothing.
//   clang++ -std=c++17 -O2 -arch arm64 tools/yeern_fit.cpp -o tools/yeern_fit && ./tools/yeern_fit
#include "../src/frost808.hpp"
#include <cstdio>
#include <vector>
#include <algorithm>
using namespace f808;
static const double SR = 48000;
static std::vector<float> hold(const float *p, int note, double secs) {
    Engine e; e.prepare(SR); std::memcpy(e.p, p, sizeof e.p); e.noteOn(note, 1.0f);
    std::vector<float> x((size_t)(secs * SR)); for (auto &v : x) v = e.next(); return x;
}
static void harm(const std::vector<float> &x, double t0, double t1, double f0, double *h, int n) {
    size_t a = (size_t)(t0 * SR), b = (size_t)(t1 * SR); double h1 = 0;
    for (int k = 1; k <= n; k++) { const double w = 2 * kPi * f0 * k / SR; double re = 0, im = 0;
        for (size_t i = a; i < b; i++) { double hw = 0.5 - 0.5 * std::cos(2 * kPi * (i - a) / (b - a)); re += x[i] * hw * std::cos(w * i); im += x[i] * hw * std::sin(w * i); }
        double m = std::hypot(re, im); if (k == 1) h1 = m; h[k] = 20 * std::log10(std::max(1e-12, m / h1)); }
}
int main() {
    const double target[9] = {0, 0, -32, -17, -36.5, -40, -44, -35, -40}, weight[9] = {0, 0, 1, 1, 1, 0.5, 0.5, 0.5, 0.5};
    const double f0 = 440.0 * std::pow(2.0, (27 - 69) / 12.0);
    struct R { double err; int shape; float drive, tone; double h[9]; }; std::vector<R> all;
    const char *names[5] = {"SOFT", "HARD", "FOLD", "WARM", "HARD WARM"};
    for (int shape = 0; shape < 5; shape++) for (float drive = 0.04f; drive <= 1.0f; drive += 0.01f) for (float tone : {300.f, 400.f, 500.f, 650.f, 800.f, 1000.f, 1300.f, 1700.f, 2500.f, 4000.f, 8000.f}) {
        float p[kNumParams]; defaults(p); p[kDrop] = 28; p[kDropTime] = 20; p[kLength] = 30; p[kClick] = 0; p[kDrive] = drive; p[kDriveShape] = shape; p[kTone] = tone; p[kVolume] = 0;
        auto x = hold(p, 27, 0.45); R r{0, shape, drive, tone, {}}; harm(x, 0.15, 0.40, f0, r.h, 8);
        double s = 0, w = 0; for (int k = 2; k <= 8; k++) { double d = std::max(-70.0, r.h[k]) - target[k]; s += weight[k] * d * d; w += weight[k]; }
        r.err = std::sqrt(s / w); all.push_back(r);
    }
    std::sort(all.begin(), all.end(), [](const R &a, const R &b) { return a.err < b.err; });
    printf("song     h2 %+.0f h3 %+.0f h4 %+.1f h5 %+.0f h6 %+.0f h7 %+.0f h8 %+.0f\n", target[2], target[3], target[4], target[5], target[6], target[7], target[8]);
    for (int s = 0; s < 5; s++) { int n = 0; for (auto &r : all) if (r.shape == s && n++ < 3)
        printf("%-9s drive %.2f tone %5.0f  err %4.1f dB   h2 %+.0f h3 %+.0f h4 %+.0f h5 %+.0f h6 %+.0f h7 %+.0f h8 %+.0f\n", names[s], r.drive, r.tone, r.err, r.h[2], r.h[3], r.h[4], r.h[5], r.h[6], r.h[7], r.h[8]); }
    return 0;
}
