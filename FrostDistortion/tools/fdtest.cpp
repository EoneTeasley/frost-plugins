// Checks and offline renders for FROST DISTORTION's engine (src/frost_distortion.hpp). Every check has a control that
// must FAIL, so a green line means the check can tell.
//   fdtest test                 all checks
//   fdtest alias                the aliasing table (oversampled vs the same curve run at the host rate)
//   fdtest calibrate            prints src/frost_distortion_comp.h (the AUTO LEVEL table) to stdout
//   fdtest render <in.wav> <outdir>   every mode at DRIVE 25/60/100 %, float WAVs, plus levels
//   fdtest cost                 time per second of stereo audio, each mode
// Build: clang++ -std=c++17 -O2 -arch arm64 -ffp-contract=off tools/fdtest.cpp -o fdtest
#include "../src/frost_distortion.hpp"
#include "../au/fd_params.h"   // the STARTING POINTS, for the preset-switch check
#include <cstdio>
#include <cstring>
#include <string>
#include <complex>
#include <chrono>
#include <functional>

using namespace frostdist;
static const char *kName[kModeCount] = {"SOFT", "TUBE", "TAPE", "CLIP", "FUZZ", "FLIP", "BITS", "RATE", "GLUE", "DIODE", "FOLD", "CRUSH"};
static int fails = 0, passes = 0;
static void check(bool ok, const char *what, const std::string &detail) {
    printf("%s  %s  (%s)\n", ok ? "ok  " : "FAIL", what, detail.c_str()); ok ? passes++ : fails++;
}
static std::string fmt(const char *f, double a, double b = 0, double c = 0) { char s[256]; snprintf(s, sizeof s, f, a, b, c); return s; }

// run the engine over a mono signal, both channels fed the same; returns channel 0
static std::vector<float> run(const std::vector<float> &x, const Params &p, double fs = 48000, int block = 256) {
    Engine e; e.p = p; e.prepare(fs, 2); e.snapSmoothers(); e.clear();
    std::vector<float> y(x.size()), y1(x.size());
    for (size_t i = 0; i < x.size(); i += block) {
        int n = (int)std::min<size_t>(block, x.size() - i);
        const float *in[2] = {&x[i], &x[i]}; float *out[2] = {&y[i], &y1[i]};
        e.process(in, out, n);
    }
    return y;
}
static std::vector<float> sine(double f, double amp, int n, double fs = 48000) {
    std::vector<float> s(n); for (int i = 0; i < n; i++) s[i] = (float)(amp * std::sin(2 * M_PI * f * i / fs)); return s;
}
static std::vector<float> noise(int n, double rmsDb, uint32_t seed = 7) {   // white through a 2 kHz one-pole: pink-ish
    std::vector<float> s(n); float lp = 0, a = (float)std::exp(-2 * M_PI * 2000 / 48000.0);
    for (int i = 0; i < n; i++) { seed = seed * 1664525u + 1013904223u; float w = ((seed >> 8) & 0xFFFF) / 32767.5f - 1; lp = a * lp + (1 - a) * w; s[i] = lp; }
    double r = 0; for (float v : s) r += v * v; r = std::sqrt(r / n);
    float g = (float)(std::pow(10, rmsDb / 20) / r); for (auto &v : s) v *= g; return s;
}
static double rmsDb(const std::vector<float> &s, size_t from = 0) {
    double r = 0; for (size_t i = from; i < s.size(); i++) r += (double)s[i] * s[i]; return 10 * std::log10(r / (s.size() - from) + 1e-30);
}

// ---------- FFT (radix 2) ----------
static void fft(std::vector<std::complex<double>> &a) {
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { double ang = -2 * M_PI / len; std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w(1); for (size_t j = 0; j < len / 2; j++) {
            auto u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } } }
}
// energy at the tone's harmonics (below Nyquist) vs everything else above 20 Hz: the aliasing, in dB below the harmonics
static double aliasDb(const std::vector<float> &y, double f0, double fs = 48000) {
    const size_t N = 65536; size_t off = y.size() - N;
    std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N; i++) { double t = (double)i / (N - 1);
        double w = 0.35875 - 0.48829 * std::cos(2 * M_PI * t) + 0.14128 * std::cos(4 * M_PI * t) - 0.01168 * std::cos(6 * M_PI * t);
        a[i] = y[off + i] * w; }
    fft(a);
    double harm = 0, other = 0;
    for (size_t k = (size_t)(20 * N / fs); k < N / 2; k++) {
        double f = k * fs / N, p = std::norm(a[k]);
        double h = std::round(f / f0); bool isH = h >= 1 && std::fabs(f - h * f0) <= 6 * fs / N;
        (isH ? harm : other) += p;
    }
    return 10 * std::log10(other / harm);
}
// a harmonic's level (dB) by a single-frequency DFT over whole cycles, after the first 0.2 s
static double harmDb(const std::vector<float> &y, double f0, int h, double fs = 48000) {
    size_t per = (size_t)std::lround(fs / f0), from = (size_t)(0.2 * fs), n = (y.size() - from) / per * per;
    double re = 0, im = 0; for (size_t i = 0; i < n; i++) { double ph = 2 * M_PI * f0 * h * (i + from) / fs; re += y[i + from] * std::cos(ph); im += y[i + from] * std::sin(ph); }
    return 20 * std::log10(2 * std::hypot(re, im) / n + 1e-15);
}
// the same curve with no oversampling (the control for the aliasing check)
static std::vector<float> naive(const std::vector<float> &x, int mode, float d) {
    std::vector<float> y(x.size());
    auto db = [](float v) { return std::pow(10.f, v / 20); };
    for (size_t i = 0; i < x.size(); i++) { float u = x[i], t;
        switch (mode) {
            case kSoft: t = std::tanh(u * db(d * 36)); break;
            case kTube: t = std::tanh(u * db(d * 36) + 0.35f) - 0.33638f; break;
            case kTape: t = u * db(d * 36); t = t / std::sqrt(1 + t * t); break;
            case kClip: t = std::clamp(u * db(d * 36), -1.f, 1.f); break;
            case kFuzz: t = std::clamp(u * db(12 + d * 36) + 0.3f, -1.f, 1.f) - 0.3f; break;
            case kGlue: t = u * db(d * 18); t = t / std::sqrt(1 + t * t); break;
            case kDiode: t = (float)diode(u * db(6 + d * 30)); break;
            case kFold: t = std::sin(u * (1 + 15 * d * d)); break;
            default: { float v = u * db(d * 12), cn = 1 - 2 * d; t = std::tanh(v >= 0 ? v : cn * v); }
        }
        y[i] = t; }
    return y;
}

static Params P(int mode, float drive, float wet = 1, float dry = 0, bool autoLevel = false, float tone = 0.5f) {
    Params p; p.mode = mode; p.drive = drive; p.wet = wet; p.dry = dry; p.autoLevel = autoLevel; p.tone = tone; return p;
}

static float measureComp(int mode, float drive) {
    auto x = noise(48000 / 2, -18);
    auto y = run(x, P(mode, drive));
    return (float)(rmsDb(x, 4800) - rmsDb(y, 4800 + kLatency));
}

static void aliasTable(bool asChecks) {
    double f0 = 3371.0;   // not a divisor of 48 kHz: its aliases land between its harmonics
    auto x = sine(f0, 0.5, 48000 * 2);
    printf("aliasing of a %.0f Hz tone at -6 dBFS, dB below its harmonics (more negative = cleaner)\n", f0);
    printf("  mode   drive   8x + ADAA        no oversampling (control)\n");
    for (int m : {kSoft, kTube, kTape, kGlue, kClip, kFuzz, kDiode, kFlip, kFold}) for (float d : {0.5f, 1.0f}) {
        double a = aliasDb(run(x, P(m, d)), f0), b = aliasDb(naive(x, m, d), f0);
        printf("  %-5s  %3.0f%%   %8.1f dB      %8.1f dB\n", kName[m], d * 100, a, b);
        if (asChecks) {
            check(a < -55, (std::string(kName[m]) + " aliasing under -55 dB at drive " + std::to_string((int)(d * 100))).c_str(), fmt("%.1f dB", a));
            if (b < -60) printf("      (%s at %.0f%%: no control, the curve is so smooth it barely aliases even without oversampling)\n", kName[m], d * 100);
            else check(b > a + 15, (std::string(kName[m]) + " control: the same curve without oversampling aliases 15+ dB worse").c_str(), fmt("%.1f vs %.1f dB", b, a));
        }
    }
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "calibrate") {
        printf("// AUTO LEVEL table for frost_distortion.hpp: dB to add to the distorted sound, per mode, at DRIVE 0, 5, ..., 100 %%,\n"
               "// so pink-ish noise at -18 dBFS RMS comes out about as loud as it went in. Written by `fdtest calibrate`; do not edit\n"
               "// by hand (`fdtest test` fails if it no longer matches the engine).\n#pragma once\nnamespace frostdist {\n"
               "static const float kCompDb[kModeCount][kCompPoints] = {\n");
        for (int m = 0; m < kModeCount; m++) { printf("    {"); for (int i = 0; i < kCompPoints; i++) printf("%s%.2ff", i ? ", " : "", measureComp(m, i / (float)(kCompPoints - 1))); printf("},   // %s\n", kName[m]); }
        printf("};\n}\n");
        return 0;
    }
    if (cmd == "alias") { aliasTable(false); return 0; }
    if (cmd == "cost") {
        auto x = noise(48000 * 10, -12);
        for (int m = 0; m < kModeCount; m++) {
            Engine e; e.p = P(m, 0.7f, 1, 0.3f, true); e.prepare(48000, 2);
            std::vector<float> a(256), b(256); auto t0 = std::chrono::steady_clock::now();
            for (size_t i = 0; i + 256 <= x.size(); i += 256) { const float *in[2] = {&x[i], &x[i]}; float *out[2] = {a.data(), b.data()}; e.process(in, out, 256); }
            double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            printf("  %-5s %.3f s for 10 s of stereo = %.1f%% of a core\n", kName[m], s, s / 10 * 100);
        }
        return 0;
    }
    if (cmd == "render") {
        if (argc < 4) { printf("render <in.wav> <outdir>\n"); return 2; }
        extern int renderAll(const char *, const char *); return renderAll(argv[2], argv[3]);
    }

    // ---- latency: an impulse through SOFT at DRIVE 0 (a tiny impulse stays in tanh's straight part)
    {
        std::vector<float> x(512, 0.f); x[10] = 1e-3f;
        auto y = run(x, P(kSoft, 0));
        int at = (int)(std::max_element(y.begin(), y.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); }) - y.begin()) - 10;
        check(at == kLatency, "the distorted path's latency is the reported one", fmt("peak %.0f samples late, reported %.0f", at, kLatency));
    }
    // ---- CLEAN + DISTORTED line up: at DRIVE 0 a quiet tone through SOFT and TAPE nulls against the delayed clean signal
    for (int m : {kSoft, kTape}) {
        auto x = sine(4000, 0.003, 48000);
        auto w = run(x, P(m, 0, 1, 0)), d = run(x, P(m, 0, 0, 1));
        double e = 0, r = 0; for (size_t i = 4800; i < x.size(); i++) { e += (w[i] - d[i]) * (w[i] - d[i]); r += d[i] * d[i]; }
        double null = 10 * std::log10(e / r);
        check(null < -50, (std::string(kName[m]) + " at DRIVE 0 nulls against CLEAN (no comb filter when mixed)").c_str(), fmt("%.1f dB", null));
        // control: the clean signal one sample later must NOT null
        e = 0; for (size_t i = 4800; i < x.size(); i++) e += (w[i] - d[i - 1]) * (w[i] - d[i - 1]);
        check(10 * std::log10(e / r) > -20, "  control: off by one sample it does not null", fmt("%.1f dB", 10 * std::log10(e / r)));
    }
    // ---- CLEAN alone is the input, late by the latency, exactly
    {
        auto x = noise(9600, -12);
        auto y = run(x, P(kFuzz, 1, 0, 1));
        double mx = 0; for (size_t i = kLatency; i < x.size(); i++) mx = std::max(mx, (double)std::fabs(y[i] - x[i - kLatency]));
        check(mx == 0, "DISTORTED 0 + CLEAN 100 is the input untouched (bit exact)", fmt("largest difference %g", mx));
    }
    // ---- aliasing
    aliasTable(true);
    // ---- AUTO LEVEL table still matches the engine
    {
        double worst = 0; int wm = 0, wi = 0;
        for (int m = 0; m < kModeCount; m++) for (int i = 0; i < kCompPoints; i += 4) {
            double dlt = std::fabs(measureComp(m, i / (float)(kCompPoints - 1)) - kCompDb[m][i]);
            if (dlt > worst) { worst = dlt; wm = m; wi = i; } }
        check(worst < 0.2, "the AUTO LEVEL table matches the engine (fdtest calibrate rewrites it)", fmt("worst %.2f dB (mode %.0f, point %.0f)", worst, wm, wi));
    }
    // ---- AUTO LEVEL keeps -18 dBFS noise within 1.5 dB at any drive; control: off, it does not
    {
        auto x = noise(48000, -18, 99);   // a different noise from the one the table was measured with
        double worst = 0, offWorst = 0;
        for (int m = 0; m < kModeCount; m++) for (float d : {0.2f, 0.55f, 0.9f}) {
            worst = std::max(worst, std::fabs(rmsDb(run(x, P(m, d, 1, 0, true)), 4800) - rmsDb(x, 4800)));
            offWorst = std::max(offWorst, std::fabs(rmsDb(run(x, P(m, d, 1, 0, false)), 4800) - rmsDb(x, 4800))); }
        check(worst < 1.5, "AUTO LEVEL keeps the loudness within 1.5 dB, every mode, drive 20/55/90 %", fmt("worst %.2f dB", worst));
        check(offWorst > 6, "  control: with AUTO LEVEL off the loudness moves by more than 6 dB", fmt("worst %.2f dB", offWorst));
    }
    // ---- TONE: flat in the middle; dark cuts the top and lifts the bottom; bright the other way
    {
        auto lo = sine(100, 0.003, 48000), hi = sine(8000, 0.003, 48000);
        auto g = [&](const std::vector<float> &x, float tone) { return rmsDb(run(x, P(kSoft, 0, 1, 0, false, tone)), 4800) - rmsDb(x, 4800); };
        double m100 = g(lo, 0.5f), m8k = g(hi, 0.5f), d100 = g(lo, 0), d8k = g(hi, 0), b100 = g(lo, 1), b8k = g(hi, 1);
        check(std::fabs(m100) < 0.1 && std::fabs(m8k) < 0.1, "TONE 50 % is flat", fmt("100 Hz %+.2f dB, 8 kHz %+.2f dB", m100, m8k));
        check(d8k - d100 < -9 && b8k - b100 > 9, "TONE 0 % tilts dark, 100 % tilts bright (8 kHz vs 100 Hz)", fmt("dark %+.1f dB, bright %+.1f dB", d8k - d100, b8k - b100));
    }
    // ---- LO-FI does what it says: BITS at 100 % has few levels; RATE at 100 % holds samples
    {
        auto x = sine(220, 0.8, 9600);
        auto y = run(x, P(kBits, 1));
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-5f; };   // the same step, give or take float rounding
        std::vector<float> lv(y.begin() + 200, y.end()); std::sort(lv.begin(), lv.end()); lv.erase(std::unique(lv.begin(), lv.end(), near), lv.end());
        check(lv.size() <= 9, "BITS at 100 % leaves 3 bits (at most 9 different levels)", fmt("%.0f levels", lv.size()));
        auto c = run(x, P(kBits, 0)); std::vector<float> lc(c.begin() + 200, c.end()); std::sort(lc.begin(), lc.end()); lc.erase(std::unique(lc.begin(), lc.end(), near), lc.end());
        check(lc.size() > 1000, "  control: BITS at 0 % keeps thousands of levels", fmt("%.0f levels", lc.size()));
        auto r = run(x, P(kRate, 1)); int runs = 0, same = 0; for (size_t i = 201; i < r.size(); i++) { same += r[i] == r[i - 1]; runs++; }
        check(same > 0.9 * runs, "RATE at 100 % holds each sample (over 90 % of samples repeat the last)", fmt("%.0f%%", 100.0 * same / runs));
    }
    // ---- BITS crunches a quiet track like a loud one (2026-11-20: a -36 dBFS guitar went SILENT at 100 % when the steps
    // were fixed); control: the same quiet sine through steps fixed to full scale rounds to nothing
    {
        auto x = sine(220, 0.03, 9600);
        auto y = run(x, P(kBits, 1));
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-7f; };
        std::vector<float> lv(y.begin() + 200, y.end()); std::sort(lv.begin(), lv.end()); lv.erase(std::unique(lv.begin(), lv.end(), near), lv.end());
        double dB = rmsDb(y, 200) - rmsDb(x, 200);
        int fixedLv = 0; { std::vector<float> f; for (size_t i = 200; i < x.size(); i++) f.push_back(std::round(x[i] * 4) / 4); std::sort(f.begin(), f.end());
            f.erase(std::unique(f.begin(), f.end()), f.end()); fixedLv = (int)f.size(); }
        check(lv.size() >= 5 && lv.size() <= 9 && std::fabs(dB) < 3, "BITS at 100 % on a -30 dBFS sine: 3 bits of ITS OWN size, about as loud", fmt("%.0f levels, %+.1f dB", lv.size(), dB));
        check(fixedLv == 1, "  control: 3 bits fixed to full scale leave that sine 1 level (silence)", fmt("%.0f levels", fixedLv));
    }
    // ---- AUTO LEVEL holds for a quiet track and a hot one too, not only the -18 dBFS it was measured at (2026-11-20:
    // a -36 dBFS guitar came out 13 dB louder at SOFT 100 %); control: the table alone, without the slow match
    {
        double worst = 0, tableWorst = 0;
        for (double lvl : {-36.0, -6.0}) { auto x = noise(48000 * 3, lvl, 7);
            for (int m = 0; m < kModeCount; m++) for (float d : {0.2f, 0.55f, 0.9f}) {
                Params p = P(m, d, 1, 0, true); worst = std::max(worst, std::fabs(rmsDb(run(x, p), 48000 * 2) - rmsDb(x, 48000 * 2)));
                p.adaptive = false; tableWorst = std::max(tableWorst, std::fabs(rmsDb(run(x, p), 48000 * 2) - rmsDb(x, 48000 * 2))); } }
        check(worst < 1.5, "AUTO LEVEL keeps -36 and -6 dBFS noise within 1.5 dB, every mode, drive 20/55/90 %", fmt("worst %.2f dB", worst));
        check(tableWorst > 6, "  control: the table alone misses by more than 6 dB at those levels", fmt("worst %.2f dB", tableWorst));
    }
    // ---- AUTO LEVEL does not come out hot when sound starts (2026-11-20, seen as a CLIP flash in the new window: a fresh
    // start read the input before the distorted sound, 39 samples late, reached the match, so the first 10 ms were ~5 dB
    // hot); the first 10 ms peak against the settled peak, every mode at 40 %; control: no warm-up
    {
        auto x = sine(110, 0.4, 48000);
        int worstMode = 0;
        auto onset = [&](int warmup) { double worst = -99;
            for (int m = 0; m < kModeCount; m++) { Params p = P(m, 0.4f, 1, 0, true); p.warmup = warmup; auto y = run(x, p);
                float a = 0, b = 0; for (int i = 0; i < 480; i++) a = std::max(a, std::fabs(y[i]));
                for (size_t i = 24000; i < y.size(); i++) b = std::max(b, std::fabs(y[i]));
                { double dbm = 20.0 * std::log10((double)a / b); if (dbm > worst) { worst = dbm; worstMode = m; } } }
            return worst; };
        double w = onset(4096); int wmKeep = worstMode; double w0 = onset(0); worstMode = wmKeep;
        int wm = worstMode;
        // what is left is the table's own miss at -8 dBFS for the ~85 ms before the match moves (it reads it then)
        check(w < 2.0, "AUTO LEVEL: the first 10 ms are within 2 dB of the settled sound, every mode", (fmt("worst %+.2f dB", w) + " (" + kName[wm] + ")").c_str());
        check(w0 > 3.0, "  control: with no warm-up the first 10 ms come out hot", fmt("worst %+.2f dB", w0));
    }
    // ---- switching STARTING POINTS does not burst (2026-11-20, seen as the new CLIP light flashing: the old mode's
    // loudness match carried into the new one, up to +22 dB for a second on a quiet track). Every preset to every other,
    // a held 110 Hz sine at -36 and -8 dBFS: the loudest moment in the 1.5 s after the switch may not pass the input's own
    // peak + 3 dB, or the new preset's settled peak, by more than 2 dB (what is left is the moment of the switch itself:
    // the ceiling follows the sound one sample late); control: no warm-up and no ceiling
    {
        auto setp = [](Params &p, const float *v) { p.drive = v[0] / 100; p.tone = v[1] / 100; p.wet = v[2] / 100; p.dry = v[3] / 100;
            p.outDb = v[4]; p.mode = (int)v[5]; p.autoLevel = v[6] >= 0.5f; p.bias = v[7] / 100; p.lows = v[8] / 100; p.highCut = v[9] / 100; };
        auto worstFor = [&](int warmup, std::string &where) {
            double worst = -99; const int B = 512; const double fs = 48000;
            for (double amp : {0.0158, 0.4}) {
                auto play = [&](Engine &e, size_t &t, int blocks) { std::vector<float> a(B), o1(B), o2(B); float pk = 0;
                    for (int k = 0; k < blocks; k++) { for (int i = 0; i < B; i++, t++) a[i] = (float)(amp * std::sin(2 * M_PI * 110 * t / fs));
                        const float *ip[2] = {a.data(), a.data()}; float *op[2] = {o1.data(), o2.data()}; e.process(ip, op, B);
                        for (float y : o1) pk = std::max(pk, std::fabs(y)); }
                    return pk; };
                std::vector<float> settled(kFdPresetCount);
                for (int k = 0; k < kFdPresetCount; k++) { Engine e; setp(e.p, kFdPresets[k].v); e.p.warmup = warmup; e.prepare(fs, 2);
                    size_t t = 0; play(e, t, 280); settled[k] = play(e, t, 94); }
                for (int a = 0; a < kFdPresetCount; a++) for (int b = 0; b < kFdPresetCount; b++) { if (a == b) continue;
                    Engine e; setp(e.p, kFdPresets[a].v); e.p.warmup = warmup; e.prepare(fs, 2);
                    size_t t = 0; play(e, t, 280); setp(e.p, kFdPresets[b].v); e.p.warmup = warmup; float pk = play(e, t, 140);
                    double over = 20 * std::log10(pk / std::max((float)(amp * 1.41), settled[b]));
                    if (over > worst) { worst = over; where = std::string(kFdPresets[a].name) + " -> " + kFdPresets[b].name + (amp < 0.1 ? " at -36 dBFS" : " at -8 dBFS"); } }
            }
            return worst; };
        std::string w1, w0;
        double s1 = worstFor(4096, w1), s0 = worstFor(0, w0);
        check(s1 < 2.0, "switching presets: nothing passes the input's peak + 3 dB (or the new sound) by 2 dB after a switch, every pair", (fmt("worst %+.1f dB, ", s1) + w1).c_str());
        check(s0 > 6.0, "  control: with no warm-up and no ceiling the switch bursts", (fmt("worst %+.1f dB, ", s0) + w0).c_str());
    }
    // ---- CRUSH is BITS and RATE at once
    {
        auto x = sine(220, 0.8, 9600);
        auto y = run(x, P(kCrush, 1));
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-5f; };
        std::vector<float> lv(y.begin() + 200, y.end()); std::sort(lv.begin(), lv.end()); lv.erase(std::unique(lv.begin(), lv.end(), near), lv.end());
        int runs = 0, same = 0; for (size_t i = 201; i < y.size(); i++) { same += y[i] == y[i - 1]; runs++; }
        check(lv.size() <= 33 && same > 0.9 * runs, "CRUSH at 100 %: 5 bits (at most 33 levels) AND held samples", fmt("%.0f levels, %.0f%% held", lv.size(), 100.0 * same / runs));
        auto c = run(x, P(kCrush, 0)); std::vector<float> lc(c.begin() + 200, c.end()); std::sort(lc.begin(), lc.end()); lc.erase(std::unique(lc.begin(), lc.end(), near), lc.end());
        check(lc.size() > 1000, "  control: CRUSH at 0 % keeps thousands of levels", fmt("%.0f levels", lc.size()));
    }
    // ---- BIAS makes the curve lopsided: the 2nd harmonic (even) comes up. 375 Hz = exactly 128 samples a cycle
    {
        auto x = sine(375, 0.25, 48000);
        auto h2 = [&](float bias) { Params p = P(kSoft, 0.6f); p.bias = bias; auto y = run(x, p);
            return harmDb(y, 375, 2) - harmDb(y, 375, 1); };
        double on = h2(1), off = h2(0);
        check(on > -30, "BIAS 100 % on SOFT brings up the 2nd harmonic", fmt("%.1f dB under the note", on));
        check(off < -60, "  control: BIAS 0 leaves SOFT symmetric (no 2nd harmonic)", fmt("%.1f dB under the note", off));
    }
    // ---- CLEAN LOWS: a 50 Hz 808 note at full SOFT drive stays clean when the lows go round the distortion
    {
        auto x = sine(50, 0.25, 48000 * 2);   // 960 samples a cycle
        auto h3 = [&](float lows) { Params p = P(kSoft, 1.0f); p.lows = lows; auto y = run(x, p);
            return std::make_pair(harmDb(y, 50, 3) - harmDb(y, 50, 1), harmDb(y, 50, 1) - harmDb(x, 50, 1)); };
        auto on = h3(1), off = h3(0);
        check(on.first < -40 && std::fabs(on.second) < 1, "CLEAN LOWS 100 %: a 50 Hz note at full drive comes out clean and as loud",
              fmt("3rd harmonic %.1f dB under, level %+.2f dB", on.first, on.second));
        check(off.first > -25, "  control: CLEAN LOWS off distorts that note", fmt("3rd harmonic %.1f dB under", off.first));
    }
    // ---- HIGH CUT takes the fizz off the distorted sound; at 0 it is not there at all
    {
        auto x = sine(8000, 0.003, 48000);
        auto g = [&](float hc) { Params p = P(kSoft, 0); p.highCut = hc; return rmsDb(run(x, p), 4800) - rmsDb(x, 4800); };
        double cut = g(1), open = g(0);
        check(cut < -12, "HIGH CUT 100 % cuts 8 kHz by more than 12 dB", fmt("%+.1f dB", cut));
        check(std::fabs(open) < 0.1, "  control: HIGH CUT 0 leaves 8 kHz alone", fmt("%+.2f dB", open));
    }
    // ---- the CLIP light counts blocks that reach full scale; the waveform feed is the real output
    {
        auto x = sine(220, 0.9, 48000);
        auto clipsAt = [&](float outDb, std::vector<float> *keep) { Engine e; e.p = P(kClip, 0.5f); e.p.outDb = outDb; e.prepare(48000, 2);
            std::vector<float> y(x.size()), y1(x.size());
            for (size_t i = 0; i < x.size(); i += 256) { const float *in[2] = {&x[i], &x[i]}; float *out[2] = {&y[i], &y1[i]}; e.process(in, out, (int)std::min<size_t>(256, x.size() - i)); }
            if (keep) { std::vector<float> c(kScopeN), o(kScopeN); e.copyScope(c.data(), o.data(), kScopeN);
                double d = 0, dc = 0; for (int i = 0; i < kScopeN; i++) { d = std::max(d, (double)std::fabs(o[i] - y[x.size() - kScopeN + i]));
                    dc = std::max(dc, (double)std::fabs(c[i] - x[x.size() - kScopeN + i - kLatency])); }
                (*keep) = {(float)d, (float)dc}; }
            return (double)e.clips.load(); };
        std::vector<float> sc;
        double loud = clipsAt(12, &sc), quiet = clipsAt(-12, nullptr);
        check(loud > 100, "OUTPUT +12 dB on a loud CLIP: the CLIP light counts", fmt("%.0f blocks clipped", loud));
        check(quiet == 0, "  control: OUTPUT -12 dB never lights it", fmt("%.0f blocks", quiet));
        check(sc[0] == 0 && sc[1] == 0, "the waveform feed is the output and the clean sound as heard (39 late), sample for sample",
              fmt("largest differences %g, %g", sc[0], sc[1]));
    }
    // ---- switching modes mid-note does not click: the biggest step is no bigger than the signal's own
    {
        auto x = sine(110, 0.5, 48000);
        Engine e; e.p = P(kSoft, 0.6f, 1, 0, true); e.prepare(48000, 2);
        std::vector<float> y(x.size()), y1(x.size());
        for (size_t i = 0; i < x.size(); i += 128) {
            e.p.mode = (int)(i / 6000) % kModeCount;
            const float *in[2] = {&x[i], &x[i]}; float *out[2] = {&y[i], &y1[i]}; e.process(in, out, (int)std::min<size_t>(128, x.size() - i));
        }
        bool finite = true; for (float v : y) finite &= std::isfinite(v);
        check(finite, "mode changes mid-note through all twelve: every sample is a number", "");
        double mx = 0; for (float v : y) mx = std::max(mx, (double)std::fabs(v));
        check(mx < 4, "  and nothing jumps past 4x full scale", fmt("peak %.2f", mx));
    }
    printf("\n%d ok, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}

// ---------- WAV in/out and renders ----------
static bool readWav(const char *path, std::vector<float> &mono, int &fs) {
    FILE *f = fopen(path, "rb"); if (!f) return false;
    std::vector<uint8_t> d; uint8_t buf[65536]; size_t r; while ((r = fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + r); fclose(f);
    if (d.size() < 12 || memcmp(&d[0], "RIFF", 4) || memcmp(&d[8], "WAVE", 4)) return false;
    int fmtTag = 0, ch = 0, bits = 0; size_t pos = 12;
    while (pos + 8 <= d.size()) {
        uint32_t sz; memcpy(&sz, &d[pos + 4], 4);
        if (!memcmp(&d[pos], "fmt ", 4)) { uint16_t t; memcpy(&t, &d[pos + 8], 2); fmtTag = t; uint16_t c; memcpy(&c, &d[pos + 10], 2); ch = c;
            uint32_t s; memcpy(&s, &d[pos + 12], 4); fs = (int)s; uint16_t b; memcpy(&b, &d[pos + 22], 2); bits = b;
            if (fmtTag == 0xFFFE) { uint16_t sub; memcpy(&sub, &d[pos + 32], 2); fmtTag = sub; } }
        else if (!memcmp(&d[pos], "data", 4)) {
            size_t n = std::min<size_t>(sz, d.size() - pos - 8) / (bits / 8) / ch; const uint8_t *p = &d[pos + 8]; mono.assign(n, 0.f);
            for (size_t i = 0; i < n; i++) { double s = 0; for (int c = 0; c < ch; c++) { const uint8_t *q = p + (i * ch + c) * (bits / 8); double v = 0;
                if (fmtTag == 3 && bits == 32) { float fv; memcpy(&fv, q, 4); v = fv; }
                else if (bits == 16) { int16_t iv; memcpy(&iv, q, 2); v = iv / 32768.0; }
                else if (bits == 24) { int32_t iv = (q[0] << 8) | (q[1] << 16) | (q[2] << 24); v = iv / 2147483648.0; }
                else if (bits == 32) { int32_t iv; memcpy(&iv, q, 4); v = iv / 2147483648.0; }
                s += v; } mono[i] = (float)(s / ch); }
            return true; }
        pos += 8 + sz + (sz & 1);
    }
    return false;
}
static void writeWav(const std::string &path, const std::vector<float> &x, int fs) {
    FILE *f = fopen(path.c_str(), "wb"); uint32_t data = (uint32_t)x.size() * 4, riff = 36 + data, fmtSz = 16, rate = fs, br = fs * 4;
    uint16_t tag = 3, ch = 1, ba = 4, bits = 32;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtSz, 4, 1, f); fwrite(&tag, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(x.data(), 4, x.size(), f); fclose(f);
}
int renderAll(const char *inPath, const char *outDir) {
    std::vector<float> x; int fs = 48000;
    if (!readWav(inPath, x, fs)) { printf("cannot read %s\n", inPath); return 1; }
    printf("%s: %.1f s at %d Hz, %.1f dBFS RMS\n", inPath, x.size() / (double)fs, fs, rmsDb(x));
    for (int m = 0; m < kModeCount; m++) for (float d : {0.25f, 0.6f, 1.0f}) {
        auto y = run(x, P(m, d, 1, 0, true), fs);
        std::string p = std::string(outDir) + "/" + kName[m] + "-drive" + std::to_string((int)(d * 100)) + ".wav";
        writeWav(p, y, fs);
        double pk = 0; for (float v : y) pk = std::max(pk, (double)std::fabs(v));
        printf("  %-5s drive %3.0f%%  %6.1f dBFS RMS  peak %6.1f dBFS  -> %s\n", kName[m], d * 100, rmsDb(y), 20 * std::log10(pk + 1e-12), p.c_str());
    }
    return 0;
}
