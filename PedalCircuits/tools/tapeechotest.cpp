// tapeechotest -- the Tape Echo pedal (src/tapeecho.hpp) measured on silent offline renders, every check with a
// control that proves it can fail. Nothing is played aloud. Build and run:
//   clang++ -std=c++17 -O2 -I src tools/tapeechotest.cpp -o tapeechotest && ./tapeechotest
// Signal is in volts (1.0 = 1 V), at 48 kHz, fed in FL-shaped slices of 2-208 samples.
#include "../src/tapeecho.hpp"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>

static const double FS = 48000;
static int fails = 0, passes = 0;
static void check(bool ok, const char *what, const char *fmt, ...) {
    va_list a; va_start(a, fmt); char b[512]; vsnprintf(b, sizeof b, fmt, a); va_end(a);
    printf("  %s  %-58s %s\n", ok ? "ok  " : "FAIL", what, b);
    (ok ? passes : fails)++;
}

struct Knobs { float time = 40, rep = 0, mix = 100, wow = 0, age = 0, machine = 0; };

static std::vector<float> render(const Knobs &k, const std::vector<float> &in, bool linearTape = false, uint32_t seed = 7) {
    tapeecho::Engine e;
    float v[6] = {k.time, k.rep, k.mix, k.wow, k.age, k.machine};
    for (int i = 0; i < 6; i++) e.set(i, v[i]);
    e.test.linearTape = linearTape;
    e.prepare(FS, 208);
    std::vector<float> x = in;
    std::mt19937 rng(seed); std::uniform_int_distribution<int> blk(2, 208);
    for (size_t o = 0; o < x.size();) { int n = std::min<int>(blk(rng), (int)(x.size() - o)); e.process(&x[o], &x[o], n); o += n; }
    return x;
}

static size_t argmaxAbs(const std::vector<float> &x, size_t a, size_t b) {
    size_t m = a; for (size_t i = a; i < b && i < x.size(); i++) if (std::fabs(x[i]) > std::fabs(x[m])) m = i; return m;
}
static double ms(size_t i) { return i * 1000.0 / FS; }

// energy in [f0, f1] of x[a .. a+n) with a Hann window, by direct DFT at 10 Hz steps
static double bandEnergy(const std::vector<float> &x, size_t a, size_t n, double f0, double f1) {
    double e = 0;
    for (double f = f0; f <= f1; f += 10) {
        double re = 0, im = 0, w = 2 * M_PI * f / FS;
        for (size_t i = 0; i < n; i++) { double h = 0.5 - 0.5 * std::cos(2 * M_PI * i / (n - 1)); re += h * x[a + i] * std::cos(w * i); im -= h * x[a + i] * std::sin(w * i); }
        e += re * re + im * im;
    }
    return e;
}
static double rms(const std::vector<float> &x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return std::sqrt(s / std::max<size_t>(1, b - a)); }
static double peak(const std::vector<float> &x, size_t a, size_t b) { double m = 0; for (size_t i = a; i < b && i < x.size(); i++) m = std::max(m, (double)std::fabs(x[i])); return m; }

int main() {
    printf("TAPE ECHO (src/tapeecho.hpp) -- %s, %d knobs, subtype %s\n", tapeecho::kInfo.name, (int)tapeecho::kInfo.paramCount, tapeecho::kInfo.subtype);

    // ---------------------------------------------------------------- 1. delay range
    printf("\n1. Delay range. EP-3: about 80-800 ms (Guitar World). RE-201: head 1 69-177, head 2 131-337, head 3 189-489 ms (UA manual)\n");
    std::vector<float> imp((size_t)(1.2 * FS), 0.f); imp[100] = 0.1f;
    auto firstEcho = [&](const Knobs &k) { auto y = render(k, imp); return ms(argmaxAbs(y, 100 + (size_t)(0.03 * FS), y.size()) - 100); };
    {   // control: the finder on a known 123.0 ms delay
        std::vector<float> y(imp.size(), 0.f); size_t d = (size_t)(0.123 * FS); for (size_t i = d; i < y.size(); i++) y[i] = imp[i - d];
        double got = ms(argmaxAbs(y, 100 + (size_t)(0.03 * FS), y.size()) - 100);
        check(std::fabs(got - 123) < 0.05, "control: peak finder on a plain 123.0 ms delay", "%.2f ms", got);
    }
    for (auto [t, want] : std::vector<std::pair<float, double>>{{0, 80}, {50, 440}, {100, 800}}) {
        Knobs k; k.time = t; double got = firstEcho(k);
        char w[96]; snprintf(w, sizeof w, "EP-3 Time %3.0f%% -> first echo at %.0f ms", t, want);
        check(std::fabs(got - want) < 1.5, w, "%.2f ms", got);
    }
    {
        Knobs k; k.machine = 1; k.time = 0; double a = firstEcho(k); k.time = 100; double b = firstEcho(k);
        check(std::fabs(a - 69) < 1.5 && std::fabs(b - 177) < 1.5, "RE-201 mode 1, Time 0% / 100% -> 69 / 177 ms", "%.1f / %.1f ms", a, b);
        for (float t : {0.f, 100.f}) {   // mode 4: heads 2 and 3 -> two peaks
            Knobs m; m.machine = 4; m.time = t; auto y = render(m, imp);
            size_t p1 = argmaxAbs(y, 100 + (size_t)(0.03 * FS), 100 + (size_t)((t ? 0.41 : 0.16) * FS));
            size_t p2 = argmaxAbs(y, 100 + (size_t)((t ? 0.41 : 0.16) * FS), y.size());
            double h2 = t ? 337 : 131, h3 = t ? 489 : 189, g2 = ms(p1 - 100), g3 = ms(p2 - 100);
            char w[96]; snprintf(w, sizeof w, "RE-201 mode 4 Time %3.0f%% -> heads 2+3 at %.0f + %.0f ms", t, h2, h3);
            check(std::fabs(g2 - h2) / h2 < 0.01 && std::fabs(g3 - h3) / h3 < 0.01, w, "%.1f + %.1f ms", g2, g3);
        }
    }

    // ---------------------------------------------------------------- 2. each repeat loses highs
    printf("\n2. Each repeat loses highs (and lows): band energy of echoes 1-4 after a 30 ms noise burst\n");
    {
        std::vector<float> in((size_t)(1.5 * FS), 0.f); std::mt19937 r(3); std::normal_distribution<float> g(0, 0.05f);
        for (size_t i = 0; i < (size_t)(0.03 * FS); i++) in[i] = g(r);
        auto measure = [&](const std::vector<float> &y, double Dms, double out[4], double low[4]) {
            for (int k = 1; k <= 4; k++) {
                size_t a = (size_t)((k * Dms / 1000 - 0.005) * FS), n = (size_t)(0.045 * FS);
                double hi = bandEnergy(y, a, n, 3000, 7000), mid = bandEnergy(y, a, n, 400, 1500), lo = bandEnergy(y, a, n, 60, 150);
                out[k - 1] = 10 * std::log10(hi / mid); low[k - 1] = 10 * std::log10(lo / mid);
            }
        };
        auto falls = [](const double v[4], double step) { for (int k = 1; k < 4; k++) if (v[k] > v[k - 1] - step) return false; return true; };
        Knobs k; k.time = 30; k.rep = 60; k.age = 30;   // 296 ms
        auto y = render(k, in); double hi[4], lo[4]; measure(y, 296, hi, lo);
        check(falls(hi, 1.5), "EP-3: treble/mid falls >= 1.5 dB every repeat", "%.1f, %.1f, %.1f, %.1f dB", hi[0], hi[1], hi[2], hi[3]);
        check(falls(lo, 1.5), "EP-3: bass/mid falls every repeat (the .0015u feedback cap)", "%.1f, %.1f, %.1f, %.1f dB", lo[0], lo[1], lo[2], lo[3]);
        Knobs o = k; o.age = 100; auto yo = render(o, in); double hio[4], loo[4]; measure(yo, 296, hio, loo);
        check(hio[0] < hi[0] - 3, "Tape age 100% is darker than 30% on the first echo", "%.1f vs %.1f dB", hio[0], hi[0]);
        Knobs re = k; re.machine = 1; re.time = 50; auto yr = render(re, in);   // RE-201 head 1 at Time 50%
        tapeecho::Engine tmp; tmp.set(5, 1); tmp.set(0, 50); tmp.prepare(FS, 208); double dRe = tmp.delayMs(0);
        double hr[4], lr[4]; measure(yr, dRe, hr, lr);
        check(falls(hr, 1.0), "RE-201 mode 1: treble/mid falls every repeat", "%.1f, %.1f, %.1f, %.1f dB", hr[0], hr[1], hr[2], hr[3]);
        // control: an ideal feedback delay (no tape) must NOT pass the same test
        std::vector<float> c(in.size(), 0.f); size_t D = (size_t)(0.296 * FS);
        for (size_t i = D; i < c.size(); i++) c[i] = in[i - D] + 0.6f * c[i - D];
        double ch[4], cl[4]; measure(c, 296, ch, cl);
        check(!falls(ch, 1.5), "control: a plain digital delay fails the treble test", "%.1f, %.1f, %.1f, %.1f dB", ch[0], ch[1], ch[2], ch[3]);
    }

    // ---------------------------------------------------------------- 3. self-oscillation, bounded
    printf("\n3. Repeats near max run away into self-oscillation, and the tape holds it (30 s after one note)\n");
    {
        std::vector<float> in((size_t)(30 * FS), 0.f);
        for (size_t i = 0; i < (size_t)(0.05 * FS); i++) in[i] = 0.2f * std::sin(2 * M_PI * 1000 * i / FS);
        Knobs k; k.time = 20; k.rep = 100; k.age = 30;
        auto y = render(k, in);
        bool finite = true; for (float v : y) finite &= std::isfinite(v);
        double pMid = peak(y, (size_t)(10 * FS), (size_t)(20 * FS)), pEnd = peak(y, (size_t)(20 * FS), y.size()), rEnd = rms(y, (size_t)(29 * FS), y.size());
        check(finite && pEnd < 10 && pEnd <= 1.10 * pMid, "Repeats 100%: bounded (last 10 s no higher than the 10 before)", "peak %.2f V then %.2f V", pMid, pEnd);
        check(rEnd > 0.05, "Repeats 100%: still oscillating at 29-30 s", "rms %.3f V", rEnd);
        Knobs d = k; d.rep = 70; auto yd = render(d, in);
        check(rms(yd, (size_t)(29 * FS), yd.size()) < 1e-4, "Repeats 70%: dies away", "rms %.2e V at 29-30 s", rms(yd, (size_t)(29 * FS), yd.size()));
        int thr = -1;
        for (int r = 70; r <= 100; r += 5) { Knobs q = k; q.rep = (float)r; auto yq = render(q, in); if (rms(yq, (size_t)(29 * FS), yq.size()) > 0.01) { thr = r; break; } }
        printf("        runaway starts between Repeats %d%% and %d%% (loop gain 1.25 at 100%%: 1/1.25 = 80%%)\n", thr - 5, thr);
        Knobs m = k; m.machine = 5; auto ym = render(m, in);
        bool fm = true; for (float v : ym) fm &= std::isfinite(v);
        check(fm && peak(ym, (size_t)(20 * FS), ym.size()) <= 1.10 * peak(ym, (size_t)(10 * FS), (size_t)(20 * FS)) + 1e-9,
              "RE-201 heads 1+2+3, Repeats 100%: bounded too", "peak %.2f V", peak(ym, 0, ym.size()));
        // control: the same with the tape made linear must blow through the bound
        auto yl = render(k, in, true);
        double pl = 0; bool blew = false; for (float v : yl) { if (!std::isfinite(v)) { blew = true; break; } pl = std::max(pl, (double)std::fabs(v)); }
        blew |= pl >= 10;
        check(blew, "control: linear tape (no saturation) runs past the bound", blew ? "ran past %.3g V" : "stayed at %.3g V", pl);
    }

    // ---------------------------------------------------------------- 4. wow & flutter
    printf("\n4. Wow and flutter: instantaneous pitch of a 1 kHz note's echo (manual: less than 0.3%%)\n");
    {
        std::vector<float> in((size_t)(13 * FS)); for (size_t i = 0; i < in.size(); i++) in[i] = 0.1f * std::sin(2 * M_PI * 1000 * i / FS);
        struct WF { double pk, rmsd, fw, ff, aw, af; };
        auto analyse = [&](const std::vector<float> &y) {
            std::vector<double> tz;   // rising zero crossings, interpolated
            for (size_t i = (size_t)(1.5 * FS); i + 1 < (size_t)(12.5 * FS); i++)
                if (y[i] < 0 && y[i + 1] >= 0) tz.push_back((double)i + (-(double)y[i]) / ((double)y[i + 1] - y[i]));   // double: a float time rounds to 1/16 sample out here
            std::vector<double> f(tz.size() - 1); double mean = 0;
            for (size_t i = 0; i + 1 < tz.size(); i++) { f[i] = FS / (tz[i + 1] - tz[i]); mean += f[i]; }
            mean /= f.size(); WF r{0, 0, 0, 0, 0, 0}; double s2 = 0;
            for (auto &v : f) { v = v / mean - 1; r.pk = std::max(r.pk, std::fabs(v)); s2 += v * v; }
            r.rmsd = std::sqrt(s2 / f.size());
            double T = (tz.back() - tz.front()) / FS;
            for (double fr = 0.2; fr <= 15; fr += 0.05) {
                double re = 0, im = 0; for (size_t i = 0; i < f.size(); i++) { double t = (tz[i] - tz[0]) / FS; re += f[i] * std::cos(2 * M_PI * fr * t); im += f[i] * std::sin(2 * M_PI * fr * t); }
                double a = 2 * std::sqrt(re * re + im * im) / f.size();
                if (fr < 2 && a > r.aw) { r.aw = a; r.fw = fr; }
                if (fr > 3 && a > r.af) { r.af = a; r.ff = fr; }
            }
            (void)T; return r;
        };
        Knobs k; k.time = 40; k.mix = 100; k.wow = 50;
        WF a = analyse(render(k, in));
        check(a.pk > 0.0024 && a.pk < 0.0036, "Wow/Flutter 50%: peak speed error = the manual's 0.3%", "%.3f%% peak, %.3f%% rms", 100 * a.pk, 100 * a.rmsd);
        check(std::fabs(a.fw - 0.6) < 0.1 && std::fabs(a.ff - 6.2) < 0.2, "EP-3 rates: wow 0.6 Hz, flutter 6.2 Hz (design)", "wow %.2f Hz (%.3f%%), flutter %.2f Hz (%.3f%%)", a.fw, 100 * a.aw, a.ff, 100 * a.af);
        k.wow = 100; WF b = analyse(render(k, in));
        check(b.pk > 0.0072 && b.pk < 0.0108, "Wow/Flutter 100%: 0.9% (a worn machine)", "%.3f%% peak", 100 * b.pk);
        k.wow = 0; WF c = analyse(render(k, in));
        check(c.pk < 0.0001, "control: Wow/Flutter 0% reads steady pitch", "%.4f%% peak", 100 * c.pk);
    }

    // ---------------------------------------------------------------- 5. the preamp
    printf("\n5. The EP-3 preamp (Q5 TIS58 + the ECHO VOL network into a 1M amp input)\n");
    {
        tapeecho::Engine e; e.prepare(FS, 208);
        printf("        Q5 drain bias %.2f V (drawing: 14.4 V +-20%%), stage gain %.2fx = %.1f dB (manual: 16.5 dB)\n",
               e.drainBiasVolts(), std::fabs(e.jfetSmallSignalGain()), 20 * std::log10(std::fabs(e.jfetSmallSignalGain())));
        std::vector<float> in((size_t)(1 * FS)); for (size_t i = 0; i < in.size(); i++) in[i] = 0.05f * std::sin(2 * M_PI * 1000 * i / FS);
        Knobs k; k.mix = 0; auto y = render(k, in);
        size_t a = (size_t)(0.5 * FS); double g = 20 * std::log10(rms(y, a, y.size()) / rms(in, a, in.size()));
        double c = 0; for (size_t i = a; i < y.size(); i++) c += (double)y[i] * in[i];
        // the drawing's network: 5.6x from Q5, then 22K/500K/100K/100K/100K into 1M = about x1.3. Forum (diystompboxes,
        // on this circuit): "NOT a boost as much as a tone-coloring buffer. It has a very mild gain." Modern clones with a
        // gain knob (Dunlop EP101 +11 dB, Xotic EP Booster +20 dB) are not the EP-3's own number.
        check(g > 0.5 && g < 4, "Mix 0% (all dry): the preamp's mild gain (schematic: ~+2 dB)", "%+.1f dB, polarity %s", g, c < 0 ? "inverted, as the real one" : "same");
        check(c < 0, "Mix 0%: output inverted (one common-source stage)", "corr %.3g", c);
        // single echo equals dry at Mix 50% (calibration)
        std::vector<float> b((size_t)(1.0 * FS), 0.f); for (size_t i = 0; i < (size_t)(0.1 * FS); i++) b[i] = 0.05f * std::sin(2 * M_PI * 1000 * i / FS);
        Knobs h; h.mix = 50; h.time = 0; auto yh = render(h, b);
        double dry = rms(yh, (size_t)(0.03 * FS), (size_t)(0.07 * FS)), echo = rms(yh, (size_t)(0.11 * FS), (size_t)(0.15 * FS));
        check(std::fabs(20 * std::log10(echo / dry)) < 1.0, "Mix 50%: a single echo sits at the dry level", "echo/dry %+.2f dB", 20 * std::log10(echo / dry));
        // a hot pickup: 1.2 V peak into the preamp
        std::vector<float> hot((size_t)(0.5 * FS)); for (size_t i = 0; i < hot.size(); i++) hot[i] = 1.2f * std::sin(2 * M_PI * 220 * i / FS);
        auto yo = render(k, hot); size_t s0 = (size_t)(0.25 * FS);
        double pos = 0, neg = 0; for (size_t i = s0; i < yo.size(); i++) { pos = std::max(pos, (double)yo[i]); neg = std::min(neg, (double)yo[i]); }
        printf("        1.2 V peak in at Mix 0%%: out +%.2f / %.2f V (the square-law JFET leans one way: even harmonics)\n", pos, neg);
    }

    // ---------------------------------------------------------------- 6. real time
    printf("\n6. Real time: 60 s of plucks, FL's 2-208 sample slices, knobs moving every slice\n");
    {
        std::vector<float> in((size_t)(60 * FS)); std::mt19937 r(5); std::normal_distribution<float> g(0, 1);
        for (size_t i = 0; i < in.size(); i++) { double t = std::fmod(i / FS, 0.5); in[i] = 0.15f * std::exp(-t * 6) * std::sin(2 * M_PI * 196 * i / FS) + 0.002f * g(r); }
        for (int m = 0; m <= 5; m += 5) {
            tapeecho::Engine e; e.set(5, (float)m); e.set(1, 85); e.set(3, 60); e.prepare(FS, 208);
            std::vector<float> x = in; std::mt19937 rr(9); std::uniform_int_distribution<int> blk(2, 208);
            auto t0 = std::chrono::steady_clock::now(); size_t calls = 0;
            for (size_t o = 0; o < x.size();) { int n = std::min<int>(blk(rr), (int)(x.size() - o)); e.set(0, (float)(40 + 20 * std::sin(o / FS))); e.process(&x[o], &x[o], n); o += n; calls++; }
            double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            bool fin = true; for (float v : x) fin &= std::isfinite(v);
            char w[96]; snprintf(w, sizeof w, "%s: under 5%% of one core, finite", tapeecho::kMachines[m]);
            check(sec / 60 < 0.05 && fin, w, "%.2f%% of a core (%zu calls)", 100 * sec / 60, calls);
        }
        // reset clears a self-oscillating loop
        tapeecho::Engine e; e.set(1, 100); e.set(0, 10); e.prepare(FS, 208);
        std::vector<float> x((size_t)(5 * FS), 0.f); for (size_t i = 0; i < 2400; i++) x[i] = 0.2f * std::sin(2 * M_PI * 800 * i / FS);
        for (size_t o = 0; o < x.size(); o += 208) e.process(&x[o], &x[o], (int)std::min<size_t>(208, x.size() - o));
        e.reset(); std::vector<float> z((size_t)FS, 0.f); for (size_t o = 0; o < z.size(); o += 208) e.process(&z[o], &z[o], 208);
        check(peak(z, 0, z.size()) == 0, "reset() silences a running loop", "peak after reset %.2e", peak(z, 0, z.size()));
    }

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
