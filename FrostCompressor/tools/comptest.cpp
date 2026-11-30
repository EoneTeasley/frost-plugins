// Offline checks for the Frost Compressor engine (src/frostcomp.hpp). Nothing here plays sound.
//   ./comptest test           every check, each with a control that must come out the other way
//   ./comptest renders <dir>  before/after WAVs of a made-up beat in each mode, the sidechain duck, HIT on the 808
// Build: clang++ -std=c++17 -O2 -arch arm64 tools/comptest.cpp -o comptest
#include "../src/frostcomp.hpp"
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>

using namespace frostcomp;
static const double FS = 48000;
static int fails = 0, passes = 0;
static void check(bool ok, const char *what, const std::string &detail) {
    printf("%s  %-62s %s\n", ok ? "ok  " : "FAIL", what, detail.c_str());
    (ok ? passes : fails)++;
}
static std::string fmt(const char *f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
static double db(double x) { return 20 * std::log10(std::fabs(x) + 1e-15); }
static double rms(const std::vector<float> &x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return std::sqrt(s / std::max<size_t>(1, b - a)); }
static double peak(const std::vector<float> &x, size_t a, size_t b) { double p = 0; for (size_t i = a; i < b; i++) p = std::max(p, (double)std::fabs(x[i])); return p; }
static std::vector<float> sine(double f, double dbfs, double sec, double ph = 0) {
    std::vector<float> v((size_t)(sec * FS)); double a = std::pow(10, dbfs / 20);
    for (size_t i = 0; i < v.size(); i++) v[i] = (float)(a * std::sin(2 * M_PI * f * i / FS + ph));
    return v;
}
static std::vector<float> cat(std::vector<float> a, const std::vector<float> &b) { a.insert(a.end(), b.begin(), b.end()); return a; }
static double goertzel(const std::vector<float> &x, size_t a, size_t b, double f) {   // amplitude of one pitch
    double w = 2 * M_PI * f / FS, c = 2 * std::cos(w), s1 = 0, s2 = 0; size_t n = b - a;
    for (size_t i = a; i < b; i++) { double hann = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (n - 1)); double s0 = x[i] * hann + c * s1 - s2; s2 = s1; s1 = s0; }
    double re = s1 - s2 * std::cos(w), im = s2 * std::sin(w);
    return 2 * std::sqrt(re * re + im * im) / (n * 0.5);
}

struct Run { std::vector<float> out; std::vector<float> gr; Compressor c; };
// Mono through the engine, one sample at a time when the gain reduction is wanted per sample.
static std::vector<float> run(const Settings &s, const std::vector<float> &x, const std::vector<float> *sc = nullptr,
                              std::vector<float> *grOut = nullptr, int block = 256, Compressor *keep = nullptr) {
    Compressor local; Compressor &c = keep ? *keep : local;
    c.s = s; c.prepare(FS, 1);
    std::vector<float> y(x.size());
    if (grOut) { grOut->resize(x.size()); block = 1; }
    for (size_t i = 0; i < x.size(); i += block) {
        int n = (int)std::min<size_t>(block, x.size() - i);
        const float *in[1] = {x.data() + i}; float *out[1] = {y.data() + i};
        const float *scp[1] = {sc ? sc->data() + i : nullptr};
        c.process(in, out, 1, sc ? scp : nullptr, sc ? 1 : 0, n);
        if (grOut) (*grOut)[i] = (float)c.lastGR;
        c.columns.clear();
    }
    return y;
}
static Settings plain() { Settings s; s.ceiling = false; s.makeup_db = 0; s.mix = 1; return s; }

// A made-up beat at 90 BPM: kick on 1 and 3 (and the "and" of 4), 808 under it, snare on 2 and 4, eighth hats.
static std::vector<float> beat(double sec, std::vector<float> *kickOnly = nullptr, std::vector<float> *bassOnly = nullptr) {
    size_t N = (size_t)(sec * FS); std::vector<float> v(N, 0), k(N, 0), b(N, 0);
    std::mt19937 rng(7); std::uniform_real_distribution<double> u(-1, 1);
    double beatS = 60.0 / 90;
    auto addKick = [&](double t) { size_t s0 = (size_t)(t * FS); double ph = 0;
        for (size_t i = 0; i < (size_t)(0.35 * FS) && s0 + i < N; i++) { double tt = i / FS; double f = 50 + 110 * std::exp(-tt * 25); ph += 2 * M_PI * f / FS;
            double a = 0.9 * std::exp(-tt * 9) * std::sin(ph); k[s0 + i] += (float)a; v[s0 + i] += (float)a; } };
    auto add808 = [&](double t, double f) { size_t s0 = (size_t)(t * FS); double ph = 0;
        for (size_t i = 0; i < (size_t)(1.2 * FS) && s0 + i < N; i++) { double tt = i / FS; ph += 2 * M_PI * f / FS;
            double a = 0.55 * std::exp(-tt * 1.6) * std::tanh(1.8 * std::sin(ph)) * std::min(1.0, tt * 200); b[s0 + i] += (float)a; v[s0 + i] += (float)a; } };
    auto addSnare = [&](double t) { size_t s0 = (size_t)(t * FS); double lp = 0;
        for (size_t i = 0; i < (size_t)(0.25 * FS) && s0 + i < N; i++) { double tt = i / FS; lp += (u(rng) - lp) * 0.5;
            v[s0 + i] += (float)(0.45 * std::exp(-tt * 18) * lp + 0.3 * std::exp(-tt * 30) * std::sin(2 * M_PI * 190 * tt)); } };
    auto addHat = [&](double t) { size_t s0 = (size_t)(t * FS); double prev = 0;
        for (size_t i = 0; i < (size_t)(0.06 * FS) && s0 + i < N; i++) { double tt = i / FS, n = u(rng); double hp = n - prev; prev = n;
            v[s0 + i] += (float)(0.12 * std::exp(-tt * 70) * hp); } };
    for (double bar = 0; bar * 4 * beatS < sec; bar++) {
        double t0 = bar * 4 * beatS;
        addKick(t0); addKick(t0 + 2 * beatS); addKick(t0 + 3.5 * beatS);
        add808(t0, 43.65); add808(t0 + 2 * beatS, 49.0); add808(t0 + 3.5 * beatS, 41.2);
        addSnare(t0 + beatS); addSnare(t0 + 3 * beatS);
        for (int e = 0; e < 8; e++) addHat(t0 + e * beatS / 2);
    }
    if (kickOnly) *kickOnly = k;
    if (bassOnly) *bassOnly = b;
    return v;
}

// time from a step until the gain reduction has moved 63% of the way (attack: up, release: down)
static double tau63(const std::vector<float> &gr, size_t from, double g0, double g1) {
    double target = g0 + 0.632 * (g1 - g0);
    for (size_t i = from; i < gr.size(); i++)
        if ((g1 > g0 && gr[i] >= target) || (g1 < g0 && gr[i] <= target)) return (i - from) / FS * 1000;
    return -1;
}

static void tests() {
    // 1. the static curve, CLEAN: measured squeeze of a steady 1 kHz sine against the formula
    {
        Settings s = plain(); s.threshold = -20; s.ratio = 4; s.attack_ms = 1; s.release_ms = 300;
        double worst = 0, worstWrong = 1e9, worstUnity = 0;
        for (double lv = -40; lv <= 0; lv += 5) {
            auto x = sine(1000, lv, 1.2); auto y = run(s, x);
            double meas = db(rms(x, 36000, 57600)) - db(rms(y, 36000, 57600));
            worst = std::max(worst, std::fabs(meas - curveGR(lv, -20, 4, modeSpec(kClean).knee_db)));
            if (lv >= -5) worstWrong = std::min(worstWrong, std::fabs(meas - curveGR(lv, -20, 2, 4)));
            Settings u = s; u.ratio = 1; auto y1 = run(u, x);
            worstUnity = std::max(worstUnity, std::fabs(db(rms(x, 36000, 57600)) - db(rms(y1, 36000, 57600))));
        }
        check(worst < 0.15, "curve: -40..0 dBFS sines squeezed as threshold -20 / 4:1 says", fmt("worst error %.3f dB", worst));
        check(worstWrong > 1.0, "  control: the same numbers do NOT fit a 2:1 curve", fmt("closest %.2f dB off", worstWrong));
        check(worstUnity < 0.01, "  control: ratio 1 squeezes nothing", fmt("worst %.4f dB", worstUnity));
    }
    // 2. every mode reads a sine's peak level the same (RMS modes scaled +3.01 dB), well above the knee
    for (int m = 0; m < kNumModes; m++) {
        Settings s = plain(); s.mode = m; s.threshold = -24; s.ratio = 3; s.attack_ms = 2; s.release_ms = 400;
        auto x = sine(1000, -6, 1.5); auto y = run(s, x);
        double meas = db(rms(x, 48000, 72000)) - db(rms(y, 48000, 72000)), want = curveGR(-6, -24, 3, modeSpec(m).knee_db);
        check(std::fabs(meas - want) < (m == kPunch ? 0.4 : 0.2), fmt("curve in %s: -6 dBFS sine, threshold -24, 3:1", kModeNames[m]).c_str(),
              fmt("measured %.2f dB, curve says %.2f", meas, want));
    }
    // 3. attack and release are time constants: 63% of the way in the set time
    {
        double worstA = 0, worstR = 0;
        for (double att : {2.0, 20.0, 80.0}) {
            Settings s = plain(); s.threshold = -30; s.ratio = 20; s.attack_ms = att; s.release_ms = 400;
            auto x = cat(sine(1000, -50, 0.5), sine(1000, -6, 1.0)); std::vector<float> gr; run(s, x, nullptr, &gr);
            double g1 = gr[gr.size() - 10], t = tau63(gr, 24000, 0, g1);
            worstA = std::max(worstA, std::fabs(t - att) / att);
            printf("        attack set %5.1f ms -> 63%% at %6.2f ms (of %.1f dB)\n", att, t, g1);
            if (att == 20) {
                Settings w = s; w.attack_ms = 80; std::vector<float> gr2; run(w, x, nullptr, &gr2);
                double t2 = tau63(gr2, 24000, 0, gr2[gr2.size() - 10]);
                check(std::fabs(t2 - t) > 30, "  control: attack 80 ms measures differently from 20 ms", fmt("%.1f vs %.1f ms", t2, t));
            }
        }
        for (double rel : {50.0, 200.0, 800.0}) {
            Settings s = plain(); s.threshold = -30; s.ratio = 20; s.attack_ms = 0.5; s.release_ms = rel;
            auto x = cat(sine(1000, -6, 0.5), std::vector<float>((size_t)(4 * FS), 0.0f)); std::vector<float> gr; run(s, x, nullptr, &gr);
            // release starts at the last peak of the sine, which is within 1 ms of the cut
            size_t lastPk = 24000 - 36;   // 1 kHz at 48 kHz: the last peak is a quarter cycle into the last cycle
            double g0 = gr[lastPk], t = tau63(gr, lastPk, g0, 0);
            worstR = std::max(worstR, std::fabs(t - rel) / rel);
            printf("        release set %5.1f ms -> 63%% at %6.2f ms (from %.1f dB)\n", rel, t, g0);
        }
        check(worstA < 0.08, "attack: 2 / 20 / 80 ms land within 8%", fmt("worst %.1f%%", worstA * 100));
        check(worstR < 0.05, "release: 50 / 200 / 800 ms land within 5%", fmt("worst %.1f%%", worstR * 100));
    }
    // 4. sidechain: the kick pushes a steady 808 down only while the kick hits
    {
        std::vector<float> kick, bass; beat(4, &kick, &bass);
        auto main = sine(55, -14, 4);
        Settings s = plain(); s.threshold = -20; s.ratio = 10; s.attack_ms = 1; s.release_ms = 80; s.sidechain = true;
        auto y = run(s, main, &kick);
        // kick at 0 s: 20-60 ms after it vs 520-560 ms later (the next kick is at 1.333 s)
        double during = db(rms(y, (size_t)(0.02 * FS), (size_t)(0.06 * FS))), between = db(rms(y, (size_t)(0.9 * FS), (size_t)(1.3 * FS)));
        double ref = db(rms(main, 0, (size_t)FS));
        check(between - during > 8 && std::fabs(between - ref) < 0.6, "sidechain: the 808 ducks under the kick, back between kicks",
              fmt("during kick %.1f dB, between %.1f, untouched %.1f", during, between, ref));
        Settings off = s; off.sidechain = false; auto y2 = run(off, main, &kick);
        double d2 = db(rms(y2, (size_t)(0.02 * FS), (size_t)(0.06 * FS))), b2 = db(rms(y2, (size_t)(0.9 * FS), (size_t)(1.3 * FS)));
        check(std::fabs(b2 - d2) < 0.5, "  control: sidechain off, the kick does nothing to it", fmt("during %.2f, between %.2f dB", d2, b2));
    }
    // 5. sidechain low cut: a 40 Hz sidechain hardly triggers it with the cut at 150 Hz
    {
        auto main = sine(1000, -12, 1.5), sc = sine(40, -6, 1.5);
        Settings s = plain(); s.threshold = -20; s.ratio = 8; s.sidechain = true; s.release_ms = 300;
        std::vector<float> g0, g1; run(s, main, &sc, &g0); s.sc_lowcut_hz = 150; run(s, main, &sc, &g1);
        double a = g0[60000], b = g1[60000];
        check(a - b > 6 && a > 8, "sidechain low cut 150 Hz: 40 Hz in the sidechain squeezes far less", fmt("cut off %.1f dB, cut on %.1f dB", a, b));
    }
    // 6. lookahead: the sound comes out exactly 5 ms late, and the first hit overshoots far less
    {
        Settings s = plain(); s.ratio = 1; s.lookahead = true;
        std::vector<float> x(4800, 0); x[100] = 1; auto y = run(s, x);
        size_t at = 0; for (size_t i = 0; i < y.size(); i++) if (std::fabs(y[i]) > 0.5) at = i;
        check(at == 100 + 240, "lookahead: an impulse comes out 240 samples (5 ms) late", fmt("came out at +%d", (int)at - 100));
        s.lookahead = false; auto y0 = run(s, x); size_t at0 = 0; for (size_t i = 0; i < y0.size(); i++) if (std::fabs(y0[i]) > 0.5) at0 = i;
        check(at0 == 100, "  control: lookahead off, no delay", fmt("+%d", (int)at0 - 100));
        Settings c = plain(); c.threshold = -24; c.ratio = 20; c.attack_ms = 2; c.release_ms = 200;
        auto burst = cat(std::vector<float>(4800, 0), sine(1000, 0, 0.5));
        auto yo = run(c, burst); c.lookahead = true; auto yl = run(c, burst);
        double steady = peak(yo, 4800 + 12000, 4800 + 20000);
        double overOff = db(peak(yo, 4800, 4800 + 240)) - db(steady), overOn = db(peak(yl, 4800 + 240, 4800 + 480)) - db(steady);
        check(overOff - overOn > 6, "lookahead: the first 5 ms of a hit overshoot far less", fmt("over the settled level: off +%.1f dB, on +%.1f dB", overOff, overOn));
    }
    // 7. mix: 0% is the untouched sound exactly; 50% is half and half
    {
        auto x = beat(2); Settings s = plain(); s.threshold = -30; s.ratio = 8; s.mix = 0;
        auto y = run(s, x); double d = 0; for (size_t i = 0; i < x.size(); i++) d = std::max(d, (double)std::fabs(y[i] - x[i]));
        check(d < 1e-6, "mix 0%: out = in, sample for sample", fmt("largest difference %.2g", d));
        auto x2 = sine(1000, -6, 1.5); s.mix = 1; auto w = run(s, x2); s.mix = 0.5; auto h = run(s, x2);
        double g = rms(w, 48000, 72000) / rms(x2, 48000, 72000), want = 0.5 * (1 + g), got = rms(h, 48000, 72000) / rms(x2, 48000, 72000);
        check(std::fabs(db(got) - db(want)) < 0.05, "mix 50%: half squeezed + half untouched", fmt("%.3f, expected %.3f", got, want));
    }
    // 8. auto gain: the squeezed beat comes out as loud as it went in
    {
        auto x = beat(12); Settings s = plain(); s.threshold = -24; s.ratio = 6; s.attack_ms = 5; s.release_ms = 100; s.autogain = true;
        auto y = run(s, x); double in = db(rms(x, 6 * 48000, 12 * 48000)), out = db(rms(y, 6 * 48000, 12 * 48000));
        check(std::fabs(out - in) < 1.0, "auto gain: a beat squeezed 6:1 comes out as loud as it went in", fmt("in %.1f dB, out %.1f dB", in, out));
        s.autogain = false; auto y0 = run(s, x); double out0 = db(rms(y0, 6 * 48000, 12 * 48000));
        check(in - out0 > 3, "  control: auto gain off, it comes out quieter", fmt("out %.1f dB", out0));
    }
    // 9. ceiling: nothing past -0.1 dBFS
    {
        auto x = cat(sine(1000, 6, 0.5), beat(2)); for (auto &v : x) v *= 2.5f;
        Settings s = plain(); s.ratio = 1; s.ceiling = true; auto y = run(s, x);
        double pk = db(peak(y, 0, y.size()));
        check(pk <= kCeilingDb + 1e-6, "ceiling: a +14 dB overload never passes -0.1 dBFS", fmt("loudest sample %.3f dBFS", pk));
        s.ceiling = false; auto y0 = run(s, x);
        check(db(peak(y0, 0, y0.size())) > 6, "  control: ceiling off, it goes over", fmt("loudest %.1f dBFS", db(peak(y0, 0, y0.size()))));
        auto q = beat(2); for (auto &v : q) v *= 0.5f; s.ceiling = true; auto yq = run(s, q); double d = 0;
        for (size_t i = 0; i < q.size(); i++) d = std::max(d, (double)std::fabs(yq[i] - q[i]));
        check(d < 1e-6, "  ceiling leaves a sound under -1.6 dBFS alone", fmt("largest change %.2g", d));
    }
    // 10. bands: with nothing squeezed the three bands add back to the input's level at every pitch
    {
        auto flat = [](bool ap, double &worstF, double f1 = 150, double f2 = 2500) {
            Compressor c; Settings s = plain(); s.ratio = 1; s.bands = true; s.split_lo = f1; s.split_hi = f2; c.s = s; c.prepare(FS, 1);
            for (auto &sp : c.mainSplit) sp.allpass = ap;
            std::vector<float> x(1 << 16, 0), y(x.size()); x[0] = 1;
            const float *in[1] = {x.data()}; float *out[1] = {y.data()}; c.process(in, out, 1, nullptr, 0, (int)x.size());
            double worst = 0;
            for (double f = 20; f < 20000; f *= 1.03) {
                double re = 0, im = 0; for (size_t i = 0; i < y.size(); i++) { re += y[i] * std::cos(2 * M_PI * f * i / FS); im -= y[i] * std::sin(2 * M_PI * f * i / FS); }
                double m = db(std::sqrt(re * re + im * im)); if (std::fabs(m) > worst) { worst = std::fabs(m); worstF = f; }
            }
            return worst;
        };
        double f1 = 0, f2 = 0, f3 = 0, w = flat(true, f1), wc = flat(true, f3, 400, 800), w0 = flat(false, f2, 400, 800);
        check(w < 0.01, "bands on, nothing squeezed: flat 20 Hz-20 kHz", fmt("worst %.4f dB at %.0f Hz", w, f1));
        check(wc < 0.01, "  and with the splits close together (400 / 800 Hz)", fmt("worst %.4f dB at %.0f Hz", wc, f3));
        check(w0 > 0.5, "  control: 400 / 800 Hz without the low band's allpass is not flat", fmt("worst %.2f dB at %.0f Hz", w0, f2));
    }
    // 11. bands: a loud low end is squeezed, a quiet high hat on top is left alone
    {
        auto lo = sine(60, -6, 2), hi = sine(5000, -30, 2); std::vector<float> x(lo.size());
        for (size_t i = 0; i < x.size(); i++) x[i] = lo[i] + hi[i];
        Settings s = plain(); s.threshold = -20; s.ratio = 8; s.release_ms = 200; s.bands = true;
        auto y = run(s, x);
        double l = db(goertzel(y, 48000, 96000, 60)) - db(goertzel(x, 48000, 96000, 60)), h = db(goertzel(y, 48000, 96000, 5000)) - db(goertzel(x, 48000, 96000, 5000));
        check(l < -8 && std::fabs(h) < 0.3, "bands: 60 Hz squeezed, the 5 kHz on top untouched", fmt("60 Hz %.1f dB, 5 kHz %.2f dB", l, h));
        s.bands = false; auto y0 = run(s, x);
        double h0 = db(goertzel(y0, 48000, 96000, 5000)) - db(goertzel(x, 48000, 96000, 5000));
        check(h0 < -8, "  control: bands off, the 5 kHz is squeezed with the low end", fmt("5 kHz %.1f dB", h0));
        s.bands = true; s.amount[0] = 0; auto ya = run(s, x);
        double la = db(goertzel(ya, 48000, 96000, 60)) - db(goertzel(x, 48000, 96000, 60));
        check(std::fabs(la) < 0.3, "bands: SQUEEZE LOW at 0% leaves the low end alone", fmt("60 Hz %.2f dB", la));
    }
    // 12. PUNCH bites: more 3rd harmonic than CLEAN at the same squeeze
    {
        auto x = sine(1000, -6, 1.5); Settings s = plain(); s.threshold = -20; s.ratio = 6; s.attack_ms = 1; s.release_ms = 300;
        auto h3 = [&](int m) { Settings t = s; t.mode = m; auto y = run(t, x); return db(goertzel(y, 48000, 72000, 3000)) - db(goertzel(y, 48000, 72000, 1000)); };
        double c = h3(kClean), p = h3(kPunch);
        check(p - c > 15 && p < -25, "PUNCH: 3rd harmonic well above CLEAN, still a touch", fmt("CLEAN %.1f dBc, PUNCH %.1f dBc", c, p));
    }
    // 13. VOCAL: after a long squeeze it lets go slower than after a short one (CLEAN does not)
    {
        auto relAfter = [](int m, double burst) {
            Settings s = plain(); s.mode = m; s.threshold = -30; s.ratio = 6; s.attack_ms = 2; s.release_ms = 100;
            auto x = cat(sine(1000, -6, burst), std::vector<float>((size_t)(3 * FS), 0.0f)); std::vector<float> gr; run(s, x, nullptr, &gr);
            size_t at = (size_t)(burst * FS) - 30; return tau63(gr, at, gr[at], 0);
        };
        double vs = relAfter(kVocal, 0.1), vl = relAfter(kVocal, 3.0), cs = relAfter(kClean, 0.1), cl = relAfter(kClean, 3.0);
        check(vl > 2.0 * vs, "VOCAL: release after a 3 s squeeze is much slower than after 0.1 s", fmt("%.0f ms vs %.0f ms", vl, vs));
        check(std::fabs(cl - cs) < 0.1 * cs, "  control: CLEAN lets go the same either way", fmt("%.0f ms vs %.0f ms", cl, cs));
    }
    // 14. HIT: 0 leaves the sound alone; more HIT squeezes more, for every "what is it on"
    {
        auto x = beat(4);
        for (int t = 0; t < kNumTargets; t++) {
            double last = -1; bool mono = true; std::string row;
            double d0 = 0;
            for (double h : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                Settings s = hitSettings(t, h, plain()); s.makeup_db = 0; s.mix = 1;
                std::vector<float> gr; Compressor c; auto y = run(s, x, nullptr, nullptr, 256, &c);
                double sq = db(rms(x, 0, x.size())) - db(rms(y, 0, y.size()));
                if (h == 0) for (size_t i = 0; i < x.size(); i++) d0 = std::max(d0, (double)std::fabs(y[i] - x[i]));
                if (sq < last - 0.05) mono = false; last = sq; row += fmt(" %.1f", sq);
            }
            check(mono && d0 < 1e-6 && last > 3, fmt("HIT on %s: 0 = untouched, then more and more", kTargetNames[t]).c_str(), fmt("dB squeezed at 0..100%%:%s", row.c_str()));
        }
    }
    // 15. the result does not depend on how the host slices the buffers
    {
        auto x = beat(3); Settings s = plain(); s.threshold = -26; s.ratio = 5; s.bands = true; s.lookahead = true; s.autogain = true; s.mode = kVocal;
        auto a = run(s, x, nullptr, nullptr, 4096);
        Compressor c; c.s = s; c.prepare(FS, 1); std::vector<float> b(x.size()); std::mt19937 r(3);
        for (size_t i = 0; i < x.size();) { int n = (int)std::min<size_t>(1 + r() % 300, x.size() - i);
            const float *in[1] = {x.data() + i}; float *out[1] = {b.data() + i}; c.process(in, out, 1, nullptr, 0, n); c.columns.clear(); i += n; }
        double d = 0; for (size_t i = 0; i < x.size(); i++) d = std::max(d, (double)std::fabs(a[i] - b[i]));
        check(d < 1e-7, "random buffer sizes 1-300 give the same sound as 4096", fmt("largest difference %.2g", d));
    }
    // 16. the live picture gets 100 columns a second
    {
        Compressor c; c.s = plain(); c.prepare(FS, 1); auto x = beat(1); std::vector<float> y(x.size());
        const float *in[1] = {x.data()}; float *out[1] = {y.data()}; c.process(in, out, 1, nullptr, 0, (int)x.size());
        check(c.columns.size() == 100, "live picture: 1 s gives 100 columns", fmt("%d", (int)c.columns.size()));
    }
    // 17. cost: stereo, bands + lookahead + auto gain, the slowest it gets
    {
        auto x = beat(20); std::vector<float> y(x.size()), y2(x.size());
        Compressor c; Settings s = plain(); s.bands = true; s.lookahead = true; s.autogain = true; s.mode = kPunch; s.sidechain = false; c.s = s; c.prepare(FS, 2);
        auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < x.size(); i += 256) { int n = (int)std::min<size_t>(256, x.size() - i);
            const float *in[2] = {x.data() + i, x.data() + i}; float *out[2] = {y.data() + i, y2.data() + i}; c.process(in, out, 2, nullptr, 0, n); c.columns.clear(); }
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(sec / 20 < 0.05, "cost: stereo with everything on", fmt("%.2f%% of one core", sec / 20 * 100));
    }
    printf("\n%d passed, %d failed\n", passes, fails);
}

// ---- renders (never played here: written to disk for him) ----
static void wav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r) {
    FILE *f = fopen(path.c_str(), "wb"); if (!f) { perror(path.c_str()); return; }
    uint32_t n = (uint32_t)l.size(), bytes = n * 2 * 4; auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(2); w32((uint32_t)FS); w32((uint32_t)FS * 8); w16(8); w16(32);
    fwrite("data", 1, 4, f); w32(bytes); for (uint32_t i = 0; i < n; i++) { fwrite(&l[i], 4, 1, f); fwrite(&r[i], 4, 1, f); } fclose(f);
}
static void renders(const std::string &dir) {
    std::vector<float> kick, bass; auto x = beat(16, &kick, &bass);
    for (auto &v : x) v *= 0.7f;
    wav(dir + "/0-beat-untouched.wav", x, x);
    for (int m = 0; m < kNumModes; m++) {
        Settings s; s.mode = m; s.threshold = -22; s.ratio = 5; s.attack_ms = m == kPunch ? 15 : 8; s.release_ms = 120; s.autogain = true;
        auto y = run(s, x); wav(dir + fmt("/%d-beat-%s.wav", m + 1, kModeNames[m]), y, y);
        printf("%s: in %.1f dB RMS, out %.1f dB RMS\n", kModeNames[m], db(rms(x, 0, x.size())), db(rms(y, 0, y.size())));
    }
    // the kick pushes the 808 down
    std::vector<float> mix(x.size()); Settings s; s.sidechain = true; s.threshold = -24; s.ratio = 10; s.attack_ms = 1; s.release_ms = 90;
    for (auto &v : bass) v *= 0.7f; for (auto &v : kick) v *= 0.7f;
    auto b2 = run(s, bass, &kick);
    std::vector<float> before(x.size()); for (size_t i = 0; i < x.size(); i++) { before[i] = kick[i] + bass[i]; mix[i] = kick[i] + b2[i]; }
    wav(dir + "/5-kick-and-808-before.wav", before, before); wav(dir + "/6-kick-ducks-808-sidechain.wav", mix, mix);
    auto h = run(hitSettings(k808, 0.7, Settings()), bass); wav(dir + "/7-808-alone-before.wav", bass, bass); wav(dir + "/8-808-HIT-70.wav", h, h);
    printf("wrote %s\n", dir.c_str());
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "test") { tests(); return fails ? 1 : 0; }
    if (cmd == "renders" && argc > 2) { renders(argv[2]); return 0; }
    fprintf(stderr, "usage: comptest test | renders <dir>\n"); return 2;
}
