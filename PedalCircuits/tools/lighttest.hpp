// Grading helpers shared by the light-rebuild tests (tools/ds1test.cpp, tools/bbp90test.cpp, tools/basstest.cpp):
// pass/fail lines, third-octave band levels, RMS + waveform correlation, YIN pitch. Test code only. Also used by
// src/main.cpp (pedalsim), tools/polytest.cpp and tools/au_octcheck.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int fails = 0;
static void check(const char *what, double got, double want, double tolRel) {
    double err = std::fabs(got - want) / std::max(1e-12, std::fabs(want));
    bool ok = err <= tolRel; if (!ok) fails++;
    printf("  %-60s got %11.5g  want %11.5g  (%5.2f%%) %s\n", what, got, want, 100 * err, ok ? "ok" : "FAIL");
}
static void checkAbs(const char *what, double got, double lim) {
    bool ok = std::fabs(got) <= lim; if (!ok) fails++;
    printf("  %-60s %+8.3f  (limit %.2f) %s\n", what, got, lim, ok ? "ok" : "FAIL");
}

static std::vector<double> bands(const std::vector<float> &x, int rate) {
    std::vector<double> out;
    for (double fc = 25; fc < 16500; fc *= std::pow(2.0, 1.0 / 3)) {
        double w = 2 * M_PI * fc / rate, q = 4.32, al = std::sin(w) / (2 * q), a0 = 1 + al;
        double b0 = al / a0, b2 = -al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0, z1 = 0, z2 = 0, e = 0;
        for (float v : x) { double y = b0 * v + z1; z1 = -a1 * y + z2; z2 = b2 * v - a2 * y; e += y * y; }
        out.push_back(e);
    }
    return out;
}
static double bandWorst(const std::vector<float> &a, const std::vector<float> &b, int rate, double &worstF, double floor) {
    auto ba = bands(a, rate), bb = bands(b, rate); double tot = 0; for (double v : ba) tot += v;
    double worst = 0, fc = 25; worstF = 0;
    for (size_t k = 0; k < ba.size(); k++, fc *= std::pow(2.0, 1.0 / 3)) {
        if (ba[k] < tot * floor) continue;
        double d = 10 * std::log10(bb[k] / ba[k]); if (!std::isfinite(d)) d = 999;
        if (std::fabs(d) > std::fabs(worst)) { worst = d; worstF = fc; }
    }
    return worst;
}
struct Cmp { double db, r; };
static Cmp compare(const std::vector<float> &a, const std::vector<float> &b, size_t from) {
    double ea = 0, eb = 0, c = 0; size_t n = std::min(a.size(), b.size());
    for (size_t i = from; i < n; i++) { ea += a[i] * a[i]; eb += b[i] * b[i]; c += a[i] * b[i]; }
    return {10 * std::log10(eb / ea), c / std::sqrt(ea * eb)};
}


// YIN pitch of x[i0, i0+W) in Hz (0 if no clear note): cumulative-mean difference under thr, parabolic refine.
// x is float or double samples (the difference is taken in the samples' own type, as each tool always did).
template <class V> static double yin(const V &x, size_t i0, int W, int rate, double fmin, double fmax, double thr = 0.15) {
    int tmin = (int)(rate / fmax), tmax = (int)(rate / fmin);
    if (i0 + W + tmax >= x.size()) return 0;
    std::vector<double> d(tmax + 1, 0), cm(tmax + 1, 1);
    for (int t = 1; t <= tmax; t++) { double s = 0; for (int j = 0; j < W; j++) { double e = x[i0 + j] - x[i0 + j + t]; s += e * e; } d[t] = s; }
    double run = 0;
    for (int t = 1; t <= tmax; t++) { run += d[t]; cm[t] = run > 0 ? d[t] * t / run : 1; }
    for (int t = tmin; t <= tmax; t++) if (cm[t] < thr) {
        while (t + 1 <= tmax && cm[t + 1] < cm[t]) t++;
        double a = cm[t - 1], b = cm[t], c = t + 1 <= tmax ? cm[t + 1] : b, den = a - 2 * b + c;   // parabolic refine
        return rate / (t + (std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0));
    }
    return 0;
}
