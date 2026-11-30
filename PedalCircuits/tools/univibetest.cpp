// univibetest: the Uni-Vibe -- the plugin's light engine (src/univibe.hpp) and the circuit reference it is built from
// (src/univibe_circuit.hpp) -- measured against the sources and against each other. Nothing is ever played aloud.
//   univibetest test [part]           every check below, each with a control that proves it can fail; exit 1 on a FAIL
//   univibetest bake                  run the LFO + lamp driver part by part, print the kDrive table for the header
//   univibetest calibrate             fit the four LDRs to DAFx-19 Table 1 (prints the kLdr line for the header)
//   univibetest probe                 DC points, LFO / lamp / LDR ranges, CPU
//   univibetest render in.wav out.wav [speed=40 intensity=70 volume=80 vibrato=0]   files only
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/univibetest.cpp -o univibetest
#include "univibe_circuit.hpp"
#include "audio.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <complex>
#include <cstdio>
#include <random>

using namespace univibe;
using cd = std::complex<double>;

static int fails = 0;
static bool check(const char *what, bool ok, const char *fmt, ...) {
    char buf[256]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("  %-58s %s  %s\n", what, buf, ok ? "ok" : "FAIL"); if (!ok) fails++; return ok;
}
static bool near(double got, double want, double tolRel) { return std::fabs(got - want) <= tolRel * std::fabs(want); }

// DAFx-19 Table 1: each LDR's measured min (k) / max (M) on the original unit
constexpr double kTabMin[4] = {12.7e3, 6.86e3, 7.69e3, 6.22e3}, kTabMax[4] = {2.79e6, 2.59e6, 3.32e6, 4.16e6};

// ---------------- the LFO's frequency, from its own emitter ----------------
static double countHz(const std::vector<double> &v, double dt) {
    double m = 0; for (double x : v) m += x; m /= v.size();
    std::vector<double> t;
    for (size_t i = 1; i < v.size(); i++) if (v[i - 1] < m && v[i] >= m) t.push_back((i - 1 + (m - v[i - 1]) / (v[i] - v[i - 1])) * dt);
    return t.size() < 3 ? 0 : (t.size() - 1) / (t.back() - t.front());
}
template <class E> static double lfoHz(E &e, double secs) {
    std::vector<double> v((size_t)(secs / e.sweepDt()));
    for (auto &x : v) { e.stepSweep(); x = e.lfo(); }
    return countHz(v, e.sweepDt());
}
template <class E = Engine> static E *make(double speed, double inten, double fs = 48000, bool lag = true, bool asym = true) {
    auto *e = new E; e->lampLag = lag; e->ldrAsym = asym;
    e->set(kSpeed, speed); e->set(kIntensity, inten); e->prepare(fs, 512); return e;
}

// ---------------- the frequency response, by a multi-sine lock-in ----------------
struct Resp { std::vector<double> f; std::vector<cd> H; };
template <class E> static Resp response(E &e, double fs, double lo = 12, double hi = 16000, int nTones = 170) {
    const double bin = 0.5, settle = 1.0, meas = 2.0;          // tones on 0.5 Hz bins: orthogonal over 2.0 s
    std::vector<double> f;
    for (int i = 0; i < nTones; i++) { double x = std::round(lo * std::pow(hi / lo, i / (nTones - 1.0)) / bin) * bin; if (f.empty() || x > f.back()) f.push_back(x); }
    std::mt19937 rng(7); std::uniform_real_distribution<double> U(0, 2 * M_PI);
    std::vector<double> ph(f.size()); for (auto &p : ph) p = U(rng);
    const double amp = 1e-3;                                  // 1 mV a tone: the circuit stays linear
    long nS = (long)(settle * fs), nM = (long)(meas * fs);
    std::vector<float> in(nS + nM), out;
    for (long i = 0; i < (long)in.size(); i++) { double s = 0, t = i / fs; for (size_t k = 0; k < f.size(); k++) s += std::sin(2 * M_PI * f[k] * t + ph[k]); in[i] = (float)(amp * s); }
    out = in; for (long i = 0; i < (long)out.size(); i += 208) e.process(&out[i], &out[i], (int)std::min<long>(208, out.size() - i));
    Resp r; r.f = f;
    for (size_t k = 0; k < f.size(); k++) {
        cd ai = 0, ao = 0;
        for (long i = nS; i < nS + nM; i++) { cd w = std::polar(1.0, -2 * M_PI * f[k] * i / fs); ai += (double)in[i] * w; ao += (double)out[i] * w; }
        r.H.push_back(ao / ai);
    }
    return r;
}
static double dB(cd h) { return 20 * std::log10(std::abs(h) + 1e-30); }
struct Notch { double f, depth; };
// local minima at least `minDepth` dB under the highest point within a third of an octave each side
static std::vector<Notch> notches(const std::vector<double> &f, const std::vector<double> &db, double minDepth) {
    std::vector<Notch> out;
    for (size_t i = 1; i + 1 < f.size(); i++) {
        if (!(db[i] <= db[i - 1] && db[i] <= db[i + 1])) continue;
        double nb = -1e9; for (size_t j = 0; j < f.size(); j++) if (std::fabs(std::log2(f[j] / f[i])) <= 1.0 / 3) nb = std::max(nb, db[j]);
        if (nb - db[i] < minDepth) continue;
        double a = db[i - 1], b = db[i], c = db[i + 1], d = 0.5 * (a - c) / (a - 2 * b + c);   // parabola in log f
        double lf = std::log(f[i]) + d * 0.5 * (std::log(f[i + 1]) - std::log(f[i - 1]));
        out.push_back({std::exp(lf), nb - db[i]});
    }
    return out;
}
// theory: each stage's node is the collector (-1) through Cp and the emitter (+1) through 1 uF + R' (= LDR + 4.7K),
// the DAFx-19 / Keen stage with an ideal balanced splitter; chorus = dry + the four stages in series.
// The real splitters are not balanced: measured in the circuit, each collector swings 1.06-1.14x its emitter (the
// loaded emitter vs the 4.7K collector), which DAFx-19 also models as unequal alpha/beta gains. That moves the highest
// notch most (4.6 kHz circuit vs 5.1 kHz ideal at 20K LDRs), so the comparison allows 12 %, not a tighter figure.
static cd stage(double f, double Cp, double Rp, double Cdc = 1e-6) {
    cd s(0, 2 * M_PI * f), y1 = s * Cp, y2 = s * Cdc / (1.0 + s * Cdc * Rp);
    return (-1.0 * y1 + 1.0 * y2) / (y1 + y2);
}
static std::vector<Notch> theoryNotches(const double Cp[4], const std::array<double, 4> &ldr) {
    std::vector<double> f, db;
    for (int i = 0; i < 2000; i++) {
        double x = 10 * std::pow(2000.0, i / 1999.0); cd w = 1;
        for (int k = 0; k < 4; k++) w *= stage(x, Cp[k], ldr[k] + 4.7e3);
        f.push_back(x); db.push_back(dB(1.0 + w));
    }
    return notches(f, db, 3);
}

// ---------------- checks ----------------
static void testDC() {
    printf("\n== DC: NeoVibe's printed voltages (its 15 V supply), then this pedal's 17 V ==\n");
    Signal s(15.0); Circuit &c = s.c; c.be = true; c.dt = 1e-3; c.settle(10); c.be = false; c.dt = 1 / 48000.0; c.settle(0.05);
    // Keen's article, 15 V: "the junction of the 100K/47K is about 4.8V ... the output emitter is 1.4V lower at about
    // 3.4V ... the collector sits at about 11.6V". (The NeoVibe drawing labels the same stage 4.1 / 10.9 V; Keen's text
    // is the one that names its nodes, so it is the one checked.)
    check("stage-1 bias junction (Keen: 4.8 V)", near(c.V("Bs1"), 4.8, 0.05), "%.2f V", c.V("Bs1"));
    check("stage-1 splitter emitter (Keen: 3.4 V)", near(c.V("Eo1"), 3.4, 0.10), "%.2f V", c.V("Eo1"));
    check("stage-1 splitter collector (Keen: 11.6 V)", near(c.V("Co1"), 11.6, 0.05), "%.2f V", c.V("Co1"));
    check("last stage base (label 6.1 V)", near(c.V("In4"), 6.1, 0.10), "%.2f V", c.V("In4"));
    check("last stage emitter (label 5.4 V)", near(c.V("E10"), 5.4, 0.10), "%.2f V", c.V("E10"));
    check("control: the same reading of a node it is not (Co1 as 4.1 V)", !near(c.V("Co1"), 4.1, 0.12), "%.2f V", c.V("Co1"));
    Sweep w(19.9);                                                     // the rail the 11.7 V bias label implies
    w.c.be = true; w.c.dt = 1e-3; w.c.settle(5);
    check("LFO bias divider R39/R41 (label 11.7 V)", near(w.c.V("Bb"), 11.7, 0.03), "%.2f V", w.c.V("Bb"));
    auto *e = make<CircuitEngine>(40, 70);
    double m = 0; long n = (long)(4 / e->sweepDt()); for (long i = 0; i < n; i++) { e->stepSweep(); m += e->sweep()->lfo(); } m /= n;
    printf("  (at 17 V / 21 V: stage-1 base %.2f, collector %.2f, emitter %.2f, last emitter %.2f; LFO emitter mean %.2f V vs NeoVibe's 10.0 V at its ~20 V rail)\n",
           e->signal()->c.V("In1"), e->signal()->c.V("Co1"), e->signal()->c.V("Eo1"), e->signal()->c.V("E10"), m);
    delete e;
}

static void testNotches() {
    printf("\n== Notches: the circuit's chorus notches against the four stage values (C5/C9/C12/C15 + LDR + 4.7K + 1 uF) ==\n");
    const double fs = 48000;
    const double matched[4] = {47e-9, 47e-9, 47e-9, 47e-9};          // a Phase 90's matched stages, for the control
    const double keenMod[4] = {22e-9, 47e-9, 1.5e-9, 470e-12};        // Keen's "rearranged" mod values
    std::array<std::array<double, 4>, 3> sets = {{{100e3, 100e3, 100e3, 100e3}, {405e3, 233e3, 290e3, 240e3}, {20e3, 20e3, 20e3, 20e3}}};
    const char *names[3] = {"LDRs all 100K", "LDRs at DAFx Table 1 averages", "LDRs all 20K"};
    int matchedAll = 0, wrongMatched = 0, compared = 0;
    for (int si = 0; si < 3; si++) {
        Engine e; e.set(kVolume, 100); e.prepare(fs, 512); e.freezeLdrs(sets[si]);
        Resp r = response(e, fs);
        std::vector<double> db; for (auto h : r.H) db.push_back(dB(h));
        auto sim = notches(r.f, db, 3), th = theoryNotches(kCp, sets[si]), thM = theoryNotches(matched, sets[si]), thK = theoryNotches(keenMod, sets[si]);
        printf("  %s:\n    circuit notches:", names[si]); for (auto n : sim) printf(" %.0f Hz (%.1f dB)", n.f, n.depth);
        printf("\n    stage-value theory:"); for (auto n : th) printf(" %.0f Hz", n.f);
        printf("\n    control, Phase 90 matched 47n:"); for (auto n : thM) printf(" %.0f Hz", n.f);
        printf("\n    control, Keen's mod set:"); for (auto n : thK) printf(" %.0f Hz", n.f); printf("\n");
        // every circuit notch has a theory notch within 12 %, and the controls do not all line up
        for (auto n : sim) {
            if (n.f < 40 || n.f > 10000) continue;                   // the guitar's range; below 40 Hz the coupling caps rule
            auto nearest = [&](const std::vector<Notch> &t) { double b = 1e9; for (auto m : t) b = std::min(b, std::fabs(m.f / n.f - 1)); return b; };
            double d = nearest(th); compared++;
            char what[96]; snprintf(what, sizeof what, "%s: %.0f Hz notch vs the stage values", names[si], n.f);
            if (check(what, d <= 0.12, "%.1f %% off", 100 * d)) matchedAll++;
            if (nearest(thM) <= 0.12 && nearest(thK) <= 0.12) wrongMatched++;
        }
    }
    check("at least one notch found in every LDR setting", compared >= 3, "%d notches", compared);
    check("control: wrong stage values (matched 47n and Keen's mod) both fit", wrongMatched == 0, "%d of %d fit", wrongMatched, compared);
}

static void testSpeed() {
    printf("\n== Speed range (Speed 0 %% = heel / slowest, 100 %% = toe / fastest) ==\n");
    std::vector<double> sine((size_t)(4 * 8000)); for (size_t i = 0; i < sine.size(); i++) sine[i] = std::sin(2 * M_PI * 3.3 * i / 8000.0);
    check("control: the counter reads a 3.3 Hz sine", near(countHz(sine, 1 / 8000.0), 3.3, 0.005), "%.3f Hz", countHz(sine, 1 / 8000.0));
    double slow[2], fast[2]; int k = 0;
    for (double in : {50.0, 100.0}) {
        Engine *a = make(0, in), *b = make(100, in);
        slow[k] = lfoHz(*a, 6); fast[k] = lfoHz(*b, 4); delete a; delete b;
        printf("  Intensity %3.0f %%: slowest %.3f Hz, fastest %.3f Hz\n", in, slow[k], fast[k]); k++;
    }
    // DAFx-19 sec. 5.2.2 set an original to 0.99 Hz (passage 3): the heel end must reach at least that slow, and the
    // breadboard of the stock values the search engines index (freestompboxes) reports 0.76 Hz with the pot at 100K
    check("slowest reaches DAFx's 0.99 Hz setting (and is above 0.5 Hz)", slow[1] <= 0.99 && slow[1] >= 0.5, "%.3f Hz", slow[1]);
    check("slowest within 15 % of a stock-value breadboard's 0.76 Hz", near(slow[1], 0.76, 0.15), "%.3f Hz", slow[1]);
    // toe end: DAFx-19 sec. 2.1 measured 7.6 Hz on their original; the stock-value breadboard reports 5 Hz
    check("fastest within 20 % of a stock-value breadboard's 5 Hz", near(fast[1], 5.0, 0.20), "%.3f Hz", fast[1]);
    printf("  KNOWN GAP: DAFx's original reached 7.6 Hz; this circuit at its schematic values reaches %.2f Hz (%.0f %%).\n"
           "  Its top speed rests on C19's lead through R40 2.2M (R40 1M alone gives ~5.4 Hz), so an original's leaky 1968\n"
           "  electrolytics and part tolerances move it; nothing here is tuned to hit 7.6 Hz.\n", fast[1], 100 * fast[1] / 7.6);
    // the speed falls with more capacitance (the clone kits' "2.2uF slows the speed range"): a physical control
    Sweep w; w.setSpeed(1); w.setIntensity(1); int n = 0; for (auto *p : w.c.parts) if (auto *c = dynamic_cast<Cap *>(p)) if (c->C == 1e-6 && ++n == 2) c->C = 2.2e-6;
    w.c.invalidate(); w.c.be = true; w.c.dt = 1e-3; w.c.settle(5); w.c.be = false; w.c.dt = 1 / 8000.0;
    w.kick->I = 20e-6; for (int i = 0; i < 16; i++) w.c.step(); w.kick->I = 0; w.c.settle(3);
    std::vector<double> v(4 * 8000); for (auto &x : v) { w.c.step(); x = w.lfo(); }
    double f22 = countHz(v, 1 / 8000.0);
    check("control: C20 2.2 uF makes the toe slower (a clone kit's note)", f22 < 0.92 * fast[1], "%.3f Hz", f22);
}

// record one quantity per sweep step for `secs`
template <class E, class F> static std::vector<double> rec(E &e, double secs, F f) {
    std::vector<double> v((size_t)(secs / e.sweepDt())); for (auto &x : v) { e.stepSweep(); x = f(e); } return v;
}
static double fundPhase(const std::vector<double> &v, double hz, double dt) {
    cd a = 0; for (size_t i = 0; i < v.size(); i++) a += v[i] * std::polar(1.0, -2 * M_PI * hz * i * dt); return std::arg(a);
}
static double wrapDeg(double r) { double d = r * 180 / M_PI; while (d > 180) d -= 360; while (d < -180) d += 360; return d; }

static void testLampLag() {
    printf("\n== The lamp's thermal lag: light behind the driver current, more so the faster ==\n");
    double lag[3], lagCtl = 0; int k = 0;
    for (double sp : {0.0, 40.0, 100.0}) {
        for (bool on : {true, false}) {
            Engine *e = make(sp, 100, 48000, on, true);
            double hz = lfoHz(*e, 4), dt = e->sweepDt();
            std::vector<double> cur, li;
            for (long i = 0, n = (long)(6 / dt); i < n; i++) { e->stepSweep(); cur.push_back(e->lampI()); li.push_back(e->light()); }
            // per cycle: how long after the current's peak the light peaks, in degrees of the cycle
            int per = (int)std::lround(1 / (hz * dt)); double sum = 0; int nc = 0;
            for (size_t s0 = per; s0 + 2 * per < cur.size(); s0 += per) {
                size_t ic = s0; for (size_t i = s0; i < s0 + per; i++) if (cur[i] > cur[ic]) ic = i;
                size_t il = ic; for (size_t i = ic >= (size_t)per / 2 ? ic - per / 2 : 0; i < ic + per / 2; i++) if (li[i] > li[il]) il = i;
                sum += ((double)il - (double)ic) * dt * hz * 360; nc++;
            }
            double d = sum / nc;
            if (on) { lag[k] = d; printf("  Speed %3.0f %% (%.2f Hz): light lags the current by %.1f deg\n", sp, hz, d); }
            else lagCtl = std::max(lagCtl, std::fabs(d));
            delete e;
        }
        k++;
    }
    check("lag grows with speed (heel < mid < toe)", lag[0] < lag[1] && lag[1] < lag[2], "%.1f < %.1f < %.1f deg", lag[0], lag[1], lag[2]);
    check("at the toe the lamp lags by more than 20 deg", lag[2] > 20, "%.1f deg", lag[2]);
    check("control: lag switched off -> no lag at any speed", lagCtl < 2, "max %.2f deg", lagCtl);
}

struct Asym { double ratio; int cycles; };
// rise (trough -> peak) over fall (peak -> trough) of stage 1's corner frequency 1 / (2 pi (LDR + 4.7K) Cp)
static Asym asymmetry(double speed, double inten, bool lag, bool ldrAsym, bool symDrive = false) {
    using E = Engine; E *e = new E; e->lampLag = lag; e->ldrAsym = ldrAsym; e->symDrive = symDrive;
    e->set(kSpeed, speed); e->set(kIntensity, inten); e->prepare(48000, 512);
    double hz = lfoHz(*e, 3), dt = e->sweepDt();
    auto g = rec(*e, 8, [](E &x) { return 1.0 / (2 * M_PI * (x.ldrState(0).R() + 4.7e3) * kCp[0]); });
    delete e;
    int per = (int)std::lround(1 / (hz * dt)); double rise = 0, fall = 0; int n = 0;
    // walk whole cycles: each window's max, then the min before and after it
    for (size_t s = per; s + 2 * per < g.size(); s += per) {
        size_t ip = s; for (size_t i = s; i < s + per; i++) if (g[i] > g[ip]) ip = i;
        size_t a = ip >= (size_t)per ? ip - per : 0, b0 = ip; size_t it1 = a; for (size_t i = a; i < ip; i++) if (g[i] < g[it1]) it1 = i;
        size_t it2 = b0; for (size_t i = b0; i < ip + per && i < g.size(); i++) if (g[i] < g[it2]) it2 = i;
        rise += (ip - it1) * dt; fall += (it2 - ip) * dt; n++;
    }
    return {rise / fall, n};
}
static void testAsymmetry() {
    printf("\n== The sweep is not a sine: stage 1's corner rises fast and falls slow (lamp lag + LDR on/off times) ==\n");
    Asym both = asymmetry(40, 100, true, true), lamp = asymmetry(40, 100, true, false), ldr = asymmetry(40, 100, false, true),
         none = asymmetry(40, 100, false, false), half = asymmetry(40, 50, true, true), flat = asymmetry(40, 100, false, false, true);
    printf("  rise / fall at Speed 40 %%: both %.2f, lamp lag only %.2f, LDR only %.2f, neither %.2f (Intensity 50 %%: %.2f)\n"
           "  (neither still leaves the driver's own current shape, baked from the circuit with its lamp lagging: %.2f)\n",
           both.ratio, lamp.ratio, ldr.ratio, flat.ratio, half.ratio, none.ratio);
    check("with the lamp and the LDRs the rise is much shorter than the fall", both.ratio < 0.7, "%.2f (%d cycles)", both.ratio, both.cycles);
    check("the lamp's lag alone makes it asymmetric", lamp.ratio < 0.9, "%.2f", lamp.ratio);
    check("the LDRs' fast-on / slow-off alone makes it asymmetric", ldr.ratio < 0.9, "%.2f", ldr.ratio);
    check("control: both off and a time-symmetric drive -> rise ~ fall", flat.ratio > 0.9 && flat.ratio < 1.1, "%.2f", flat.ratio);
    check("more Intensity, more asymmetry (DAFx sec. 4.2)", both.ratio < half.ratio, "%.2f < %.2f", both.ratio, half.ratio);
}

template <class E> static void sweepRanges(E &e, double secs, std::array<double, 4> &lo, std::array<double, 4> &hi) {
    lo.fill(1e12); hi.fill(0);
    for (long i = 0, n = (long)(secs / e.sweepDt()); i < n; i++) { e.stepSweep(); for (int k = 0; k < 4; k++) { lo[k] = std::min(lo[k], e.ldrState(k).R()); hi[k] = std::max(hi[k], e.ldrState(k).R()); } }
}
static void testLdrs() {
    printf("\n== The four LDRs against DAFx-19 Table 1 (full Intensity, toe ~4 Hz, the speed of their Figure 8) ==\n");
    Engine *e = make(100, 100); std::array<double, 4> lo, hi; lfoHz(*e, 2); sweepRanges(*e, 4, lo, hi);
    for (int k = 0; k < 4; k++) {
        char w[80]; snprintf(w, sizeof w, "LDR%d min (Table 1: %.3g k)", k + 1, kTabMin[k] / 1e3); check(w, near(lo[k], kTabMin[k], 0.06), "%.3g k", lo[k] / 1e3);
        snprintf(w, sizeof w, "LDR%d max (Table 1: %.3g M)", k + 1, kTabMax[k] / 1e6); check(w, near(hi[k], kTabMax[k], 0.06), "%.3g M", hi[k] / 1e6);
    }
    delete e;
    Engine *z = make(100, 0); sweepRanges(*z, 4, lo, hi);
    check("control: Intensity 0 -> the LDRs stand still (max/min < 1.05)", hi[0] / lo[0] < 1.05, "%.3f", hi[0] / lo[0]); delete z;
}

static void testModes() {
    printf("\n== CHORUS / VIBRATO and Volume ==\n");
    const double fs = 48000; std::array<double, 4> avg = {405e3, 233e3, 290e3, 240e3};
    double depth[2];
    for (int m = 0; m < 2; m++) {
        Engine e; e.set(kVolume, 100); e.set(kMode, m); e.prepare(fs, 512); e.freezeLdrs(avg);
        Resp r = response(e, fs, 100, 5000, 90); double mx = -1e9, mn = 1e9;
        for (auto h : r.H) { mx = std::max(mx, dB(h)); mn = std::min(mn, dB(h)); }
        depth[m] = mx - mn; printf("  %s: response spread 100 Hz-5 kHz %.1f dB\n", kModeNames[m], depth[m]);
    }
    check("chorus notches (dry + wet) at least 12 dB deep", depth[0] >= 12, "%.1f dB", depth[0]);
    check("vibrato (wet only) has no notch: spread < a third of chorus", depth[1] < depth[0] / 3, "%.1f dB", depth[1]);
    auto level = [&](double vol, int mode) {
        Engine e; e.set(kVolume, vol); e.set(kMode, mode); e.prepare(fs, 512); e.freezeLdrs(avg);
        std::vector<float> b((size_t)(1.0 * fs)); double ph = 0; for (auto &x : b) { x = (float)(0.1 * std::sin(ph)); ph += 2 * M_PI * 440 / fs; }
        for (size_t i = 0; i < b.size(); i += 208) e.process(&b[i], &b[i], (int)std::min<size_t>(208, b.size() - i));
        double s = 0; for (size_t i = b.size() / 2; i < b.size(); i++) s += b[i] * b[i]; return std::sqrt(s / (b.size() / 2)) / (0.1 / std::sqrt(2.0));
    };
    double v100 = level(100, 1), v50 = level(50, 1), v0 = level(0, 1), c100 = level(100, 0);
    printf("  440 Hz, 0.1 V in, Volume 100 %%: vibrato gain %.2f dB; chorus %.2f dB (440 Hz sits in its notch with these LDRs)\n", 20 * std::log10(v100), 20 * std::log10(c100));
    check("Volume 50 % on its log pot is ~-20 dB (10 % of the track)", near(20 * std::log10(v50 / v100), -20.0, 0.10), "%.1f dB", 20 * std::log10(v50 / v100));
    check("Volume 0 % is silent", 20 * std::log10(v0 + 1e-12) < -80, "%.0f dB", 20 * std::log10(v0 + 1e-12));
}

// ---------------- the light engine graded against the circuit it was built from ----------------
template <class E> static double tone(E &e, double amp, double f, double fs, double &thd) {   // gain and THD at f
    long nS = (long)(0.5 * fs), nM = (long)(1.0 * fs); std::vector<float> b(nS + nM);
    for (long i = 0; i < (long)b.size(); i++) b[i] = (float)(amp * std::sin(2 * M_PI * f * i / fs));
    for (size_t i = 0; i < b.size(); i += 208) e.process(&b[i], &b[i], (int)std::min<size_t>(208, b.size() - i));
    cd h[6] = {}; for (long i = nS; i < nS + nM; i++) for (int k = 1; k <= 5; k++) h[k] += (double)b[i] * std::polar(2.0 / nM, -2 * M_PI * f * k * i / fs);
    double s = 0; for (int k = 2; k <= 5; k++) s += std::norm(h[k]); thd = 100 * std::sqrt(s) / std::abs(h[1]); return std::abs(h[1]) / amp;
}
static void testVsCircuit() {
    printf("\n== The light engine against the circuit reference (src/univibe_circuit.hpp), part by part on the solver ==\n");
    const double fs = 48000;
    std::array<std::array<double, 4>, 3> sets = {{{100e3, 100e3, 100e3, 100e3}, {405e3, 233e3, 290e3, 240e3}, {20e3, 20e3, 20e3, 20e3}}};
    const char *names[3] = {"LDRs 100K", "LDRs Table-1 avg", "LDRs 20K"};
    double worst = 0, ctl = 1e9;
    for (int m = 0; m < 2; m++) for (int si = 0; si < 3; si++) for (double vol : {100.0, 50.0}) {
        Engine l; l.set(kVolume, vol); l.set(kMode, m); l.prepare(fs, 512); l.freezeLdrs(sets[si]);
        CircuitEngine c; c.set(kVolume, vol); c.set(kMode, m); c.prepare(fs, 512); c.freezeLdrs(sets[si]);
        Resp a = response(l, fs, 40, 10000, 120), b = response(c, fs, 40, 10000, 120);
        double mx = 0, err = 0; for (auto h : b.H) mx = std::max(mx, std::abs(h));
        for (size_t k = 0; k < a.H.size(); k++) err = std::max(err, std::abs(a.H[k] - b.H[k]) / mx);
        worst = std::max(worst, err);
        printf("  %-8s %-17s Volume %3.0f %%: largest difference 40 Hz-10 kHz %.1f dB under the response's top\n", kModeNames[m], names[si], vol, dB(err));
        if (m == 0 && vol == 100) {                    // control: the light engine with Keen's rearranged caps
            Engine w; w.cp = {22e-9, 47e-9, 1.5e-9, 470e-12}; w.set(kVolume, vol); w.prepare(fs, 512); w.freezeLdrs(sets[si]);
            Resp r = response(w, fs, 40, 10000, 120); double e2 = 0; for (size_t k = 0; k < r.H.size(); k++) e2 = std::max(e2, std::abs(r.H[k] - b.H[k]) / mx);
            ctl = std::min(ctl, e2);
        }
    }
    check("every response within -30 dB of the circuit's (12 settings)", worst <= std::pow(10, -30 / 20.0), "worst %.1f dB", dB(worst));
    check("control: the wrong stage caps miss by more than -20 dB", ctl > 0.1, "closest %.1f dB", dB(ctl));
    // level and the preamp's clipping: 440 Hz, Vibrato, the Table-1 LDRs
    printf("  440 Hz, Vibrato, Volume 100 %%:   gain light / circuit      THD light / circuit\n");
    double gWorst = 0, tWorst = 0, gOver = 0;
    for (double amp : {0.1, 0.3, 0.6, 1.0, 1.5, 3.0}) {
        Engine l; l.set(kVolume, 100); l.set(kMode, 1); l.prepare(fs, 512); l.freezeLdrs(sets[1]);
        CircuitEngine c; c.set(kVolume, 100); c.set(kMode, 1); c.prepare(fs, 512); c.freezeLdrs(sets[1]);
        double tl, tc, gl = tone(l, amp, 440, fs, tl), gc = tone(c, amp, 440, fs, tc);
        printf("    %.1f V in: %6.2f / %6.2f dB    %5.2f / %5.2f %%\n", amp, 20 * std::log10(gl), 20 * std::log10(gc), tl, tc);
        if (amp > 1.0) { gOver = std::max(gOver, std::fabs(20 * std::log10(gl / gc))); continue; }   // past 0 dBFS
        gWorst = std::max(gWorst, std::fabs(20 * std::log10(gl / gc)));
        tWorst = std::max(tWorst, std::fabs(tl - tc) / std::max(1.0, 0.3 * tc));
    }
    check("up to 0 dBFS (1 V): gain within 0.5 dB of the circuit", gWorst <= 0.5, "worst %.2f dB", gWorst);
    check("up to 0 dBFS (1 V): THD within 1 point or 30 % of the circuit's", tWorst <= 1.0, "worst %.2f of the allowance", tWorst);
    printf("  KNOWN GAP: past 0 dBFS (1.5-3 V in) the circuit's stages saturate as well as Q3's emitter; the light engine\n"
           "  clips only Q3's emitter and the followers' cut-off, so it compresses less, by up to %.1f dB at 3 V.\n", gOver);
    // the sweep: each LDR's swing at four knob settings, two of them between the baked points
    double sw = 0;
    for (auto kn : std::vector<std::array<double, 2>>{{40, 70}, {100, 100}, {0, 100}, {70, 30}}) {
        auto *l = make(kn[0], kn[1]); auto *c = make<CircuitEngine>(kn[0], kn[1]);
        std::array<double, 4> lo1, hi1, lo2, hi2; sweepRanges(*l, 4, lo1, hi1); sweepRanges(*c, 4, lo2, hi2);
        for (int k = 0; k < 4; k++) sw = std::max({sw, std::fabs(std::log(lo1[k] / lo2[k])), std::fabs(std::log(hi1[k] / hi2[k]))});
        printf("  Speed %3.0f %% Intensity %3.0f %%: LFO %.3f / %.3f Hz, LDR1 %.3gk-%.3gM / %.3gk-%.3gM\n", kn[0], kn[1], lfoHz(*l, 4), lfoHz(*c, 4),
               lo1[0] / 1e3, hi1[0] / 1e6, lo2[0] / 1e3, hi2[0] / 1e6);
        delete l; delete c;
    }
    check("each LDR's min and max within 6 % of the circuit's", sw <= std::log(1.06), "worst %.1f %%", 100 * (std::exp(sw) - 1));
}

static void testRates() {
    printf("\n== Sample rates: 44.1 and 96 kHz against 48 kHz ==\n");
    std::array<double, 4> avg = {405e3, 233e3, 290e3, 240e3}; double worstDb = 0, worstLdr = 0, ctlDb = 0;
    Engine r; r.set(kVolume, 100); r.prepare(48000, 512); r.freezeLdrs(avg); Resp ref = response(r, 48000, 40, 8000, 60);
    auto *m48 = make(40, 70, 48000); std::array<double, 4> lo0, hi0; sweepRanges(*m48, 4, lo0, hi0); delete m48;
    for (double fs : {44100.0, 96000.0}) {
        Engine e; e.set(kVolume, 100); e.prepare(fs, 512); e.freezeLdrs(avg); Resp x = response(e, fs, 40, 8000, 60);
        for (size_t k = 0; k < x.H.size(); k++) worstDb = std::max(worstDb, std::fabs(dB(x.H[k]) - dB(ref.H[k])));
        auto *m = make(40, 70, fs); std::array<double, 4> lo, hi; sweepRanges(*m, 4, lo, hi); delete m;
        for (int k = 0; k < 4; k++) worstLdr = std::max({worstLdr, std::fabs(std::log(lo[k] / lo0[k])), std::fabs(std::log(hi[k] / hi0[k]))});
    }
    Engine c; c.set(kVolume, 100); c.prepare(48000, 512); auto moved = avg; moved[0] *= 1.1; c.freezeLdrs(moved);   // control: LDR1 10 % off
    Resp y = response(c, 48000, 40, 8000, 60); for (size_t k = 0; k < y.H.size(); k++) ctlDb = std::max(ctlDb, std::fabs(dB(y.H[k]) - dB(ref.H[k])));
    auto *m75 = make(40, 75, 48000); std::array<double, 4> lo5, hi5; sweepRanges(*m75, 4, lo5, hi5); delete m75; double ctlLdr = 0;
    for (int k = 0; k < 4; k++) ctlLdr = std::max({ctlLdr, std::fabs(std::log(lo5[k] / lo0[k])), std::fabs(std::log(hi5[k] / hi0[k]))});
    check("chorus response 40 Hz-8 kHz within 0.1 dB of 48 kHz's", worstDb <= 0.1, "worst %.3f dB", worstDb);
    check("control: LDR1 10 % off at 48 kHz misses by more than 0.1 dB", ctlDb > 0.1, "%.2f dB", ctlDb);
    check("each LDR's swing within 3 % of 48 kHz's", worstLdr <= std::log(1.03), "worst %.2f %%", 100 * (std::exp(worstLdr) - 1));
    check("control: Intensity 75 % instead of 70 % moves a swing more than 3 %", ctlLdr > std::log(1.03), "%.1f %%", 100 * (std::exp(ctlLdr) - 1));
}

static void testReset() {
    printf("\n== reset() is a fresh start (SUITE.md rule 3; FrostCab cabtest 3b) ==\n");
    const double fs = 48000; long n = (long)(2.0 * fs);
    std::vector<float> noise(n), pl(n); std::mt19937 rng(11); std::uniform_real_distribution<float> U(-0.5f, 0.5f);
    for (auto &x : noise) x = U(rng);
    for (long i = 0; i < n; i++) pl[i] = (float)(0.4 * std::exp(-3.0 * i / fs) * std::sin(2 * M_PI * 110 * i / fs));
    auto run = [&](Engine &e, std::vector<float> v) { for (long i = 0; i < n; i += 512) e.process(&v[i], &v[i], (int)std::min<long>(512, n - i)); return v; };
    auto diff = [&](const std::vector<float> &a, const std::vector<float> &b) { double d = 0; for (long i = 0; i < n; i++) d = std::max(d, (double)std::fabs(a[i] - b[i])); return d; };
    // knobs set after prepare (as the AU adapter does), Vibrato, a fast sweep
    Engine a; a.prepare(fs, 512); a.set(kSpeed, 85); a.set(kIntensity, 90); a.set(kMode, 1);
    run(a, noise); a.reset(); auto ya = run(a, pl);
    Engine b; b.set(kSpeed, 85); b.set(kIntensity, 90); b.set(kMode, 1); b.prepare(fs, 512); b.reset(); auto yb = run(b, pl);
    check("played, reset, pluck == a fresh engine's pluck", diff(ya, yb) == 0, "max diff %.3g", diff(ya, yb));
    // control: the same without the reset differs
    Engine c; c.prepare(fs, 512); c.set(kSpeed, 85); c.set(kIntensity, 90); c.set(kMode, 1); run(c, noise); auto yc = run(c, pl);
    check("control: without reset() the pluck differs", diff(yc, yb) > 1e-3, "max diff %.3g", diff(yc, yb));
    // the warm-up's cost, once, at the first block after prepare / reset
    Engine w; w.prepare(fs, 512); std::vector<float> blk(512, 0.f);
    auto t0 = std::chrono::steady_clock::now(); w.process(blk.data(), blk.data(), 512);
    double ms = 1e3 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    check("the lamp's warm-up in the first block takes under 10 ms", ms < 10, "%.2f ms", ms);
}

static void testRealtime() {
    printf("\n== Real time: FL's 208-sample buffers, sliced into 2-208 sample calls ==\n");
    const double fs = 48000; long total = (long)(10 * fs);
    std::vector<float> in(total); double ph = 0; for (auto &x : in) { ph += 2 * M_PI * 196 / fs; x = (float)(0.3 * std::sin(ph) + 0.1 * std::sin(3.01 * ph)); }
    Engine a; a.prepare(fs, 208); std::vector<float> A = in;
    auto t0 = std::chrono::steady_clock::now();
    for (long i = 0; i < total; i += 208) a.process(&A[i], &A[i], (int)std::min<long>(208, total - i));
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Engine b; b.prepare(fs, 208); std::vector<float> B = in; std::mt19937 rng(3);
    for (long i = 0; i < total;) { int n = std::min<long>(2 + rng() % 207, total - i); b.process(&B[i], &B[i], n); i += n; }
    double maxd = 0; for (long i = 0; i < total; i++) maxd = std::max(maxd, (double)std::fabs(A[i] - B[i]));
    long nf = 0; for (float x : A) if (!std::isfinite(x)) nf++;
    check("10 s of guitar-level audio: at most 1 % of one core (SUITE.md budget)", 10 * s <= 1.0, "%.2f %%", 10 * s);
    check("sliced 2-208 calls give the same samples as 208 blocks", maxd == 0, "max diff %.2g", maxd);
    check("no NaN / inf out", nf == 0, "%ld", nf);
}

// ---------------- bake the lamp drive from the circuit ----------------
static void bake() {
    printf("inline constexpr DrivePoint kDrive[kDriveSpeeds][kDriveInts] = {   // `univibetest bake`, from src/univibe_circuit.hpp\n");
    for (int i = 0; i < kDriveSpeeds; i++) {
        printf("    {");
        for (int j = 0; j < kDriveInts; j++) {
            auto *e = make<CircuitEngine>(100.0 * i / (kDriveSpeeds - 1), 100.0 * j / (kDriveInts - 1));
            double hz = lfoHz(*e, 4), dt = e->sweepDt();
            int cyc = std::max(4, (int)std::ceil(4 * hz)); long n = std::lround(cyc / (hz * dt));
            std::vector<double> I(n); for (auto &x : I) { e->stepSweep(); x = e->lampI(); }
            delete e;
            double dc = 0; for (double x : I) dc += x; dc /= n;
            cd c[kDriveHarm];
            for (int h = 0; h < kDriveHarm; h++) { c[h] = 0; for (long t = 0; t < n; t++) c[h] += I[t] * std::polar(2.0 / n, -2 * M_PI * (h + 1) * t / (double)n * cyc); }
            double th = std::arg(c[0]);
            for (int h = 0; h < kDriveHarm; h++) c[h] *= std::polar(1.0, -(h + 1) * th);
            // how well the harmonics rebuild the cycle (clamped at 0 as the engine does)
            double err = 0, pk = 0;
            for (long t = 0; t < n; t++) {
                double w = 2 * M_PI * t / (double)n * cyc, y = dc; for (int h = 0; h < kDriveHarm; h++) y += std::real(c[h] * std::polar(1.0, (h + 1) * (w + th)));
                err = std::max(err, std::fabs(std::max(0.0, y) - I[t])); pk = std::max(pk, I[t]);
            }
            fprintf(stderr, "speed %3.0f%% intensity %3.0f%%: %.3f Hz, lamp %.2f mA mean, %.2f mA peak, rebuild error %.2f %% of peak\n",
                    100.0 * i / (kDriveSpeeds - 1), 100.0 * j / (kDriveInts - 1), hz, 1e3 * dc, 1e3 * pk, 100 * err / pk);
            printf("{%.6g, %.6g, {", hz, dc); for (int h = 0; h < kDriveHarm; h++) printf("%.5g%s", std::real(c[h]), h + 1 < kDriveHarm ? ", " : "}, {");
            for (int h = 0; h < kDriveHarm; h++) printf("%.5g%s", std::imag(c[h]), h + 1 < kDriveHarm ? ", " : "}}");
            printf("%s", j + 1 < kDriveInts ? ",\n     " : "");
        }
        printf("}%s\n", i + 1 < kDriveSpeeds ? "," : "");
    }
    printf("};\n");
}

// ---------------- calibration of the four LDRs ----------------
static void calibrate() {
    auto *e = make<CircuitEngine>(100, 100); double hz = lfoHz(*e, 2), dt = e->sweepDt();
    auto li = rec(*e, 6, [](CircuitEngine &x) { return x.light(); });
    printf("toe at full Intensity: %.3f Hz; lamp light %.4g .. %.4g of rated\n", hz, *std::min_element(li.begin(), li.end()), *std::max_element(li.begin(), li.end()));
    printf("inline constexpr LdrFit kLdr[4] = {");
    for (int k = 0; k < 4; k++) {
        double want = (1 / kTabMin[k] - kLdrDark) / (1 / kTabMax[k] - kLdrDark);
        auto run = [&](double sens, double &nmin, double &nmax) {
            Ldr l; l.sens = sens; for (int pass = 0; pass < 2; pass++) { nmin = 1e300; nmax = 0; for (double x : li) { l.step(x, dt); nmin = std::min(nmin, l.n); nmax = std::max(nmax, l.n); } }
        };
        double lo = std::log(1e-2), hi = std::log(1e7), nmin, nmax;
        run(std::exp(lo), nmin, nmax); double rlo = nmax / nmin; run(std::exp(hi), nmin, nmax); double rhi = nmax / nmin;
        bool up = rhi > rlo;
        for (int i = 0; i < 80; i++) { double m = 0.5 * (lo + hi); run(std::exp(m), nmin, nmax); ((nmax / nmin < want) == up ? lo : hi) = m; }
        double sens = std::exp(0.5 * (lo + hi)); run(sens, nmin, nmax);
        double gs = (1 / kTabMin[k] - kLdrDark) / nmax;
        printf("{%.6g, %.6g}%s", sens, gs, k < 3 ? ", " : "};\n");
        fprintf(stderr, "  LDR%d: ratio wanted %.1f got %.1f (ratio range %.1f..%.1f)\n", k + 1, want, nmax / nmin, std::min(rlo, rhi), std::max(rlo, rhi));
    }
    delete e;
}

static void probe() {
    double fs = 48000;
    for (double in : {0.0, 50.0, 100.0}) for (double sp : {0.0, 40.0, 100.0}) {
        Engine *e = make(sp, in, fs); double hz = lfoHz(*e, 4); std::array<double, 4> lo, hi; double tmin = 1e9, tmax = 0;
        for (long i = 0; i < (long)(2.0 / e->sweepDt()); i++) { e->stepSweep(); tmin = std::min(tmin, e->lampT()); tmax = std::max(tmax, e->lampT()); }
        sweepRanges(*e, 2, lo, hi);
        printf("intensity %3.0f%% speed %3.0f%%: LFO %.3f Hz, lamp %.0f..%.0f K, LDR1 %.3gk..%.3gM\n", in, sp, hz, tmin, tmax, lo[0] / 1e3, hi[0] / 1e6);
        delete e;
    }
}

static int render(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "render in.wav out.wav [speed intensity volume vibrato]\n"); return 2; }
    auto w = audio::readWav(argv[2]);
    Engine e; e.set(kSpeed, argc > 4 ? atof(argv[4]) : 40); e.set(kIntensity, argc > 5 ? atof(argv[5]) : 70);
    e.set(kVolume, argc > 6 ? atof(argv[6]) : 80); e.set(kMode, argc > 7 ? atof(argv[7]) : 0); e.prepare(w.rate, 208);
    std::vector<float> x = w.mono; for (size_t i = 0; i < x.size(); i += 208) e.process(&x[i], &x[i], (int)std::min<size_t>(208, x.size() - i));
    audio::writeWav(argv[3], x, w.rate); printf("wrote %s (%zu samples)\n", argv[3], x.size()); return 0;
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "calibrate") { calibrate(); return 0; }
    if (cmd == "bake") { bake(); return 0; }
    if (cmd == "probe") { probe(); return 0; }
    if (cmd == "render") return render(argc, argv);
    std::string only = argc > 2 ? argv[2] : "";
    auto want = [&](const char *n) { return only.empty() || only == n; };
    if (want("dc")) testDC();
    if (want("notch")) testNotches();
    if (want("speed")) testSpeed();
    if (want("lamp")) testLampLag();
    if (want("asym")) testAsymmetry();
    if (want("ldr")) testLdrs();
    if (want("modes")) testModes();
    if (want("vs")) testVsCircuit();
    if (want("rates")) testRates();
    if (want("reset")) testReset();
    if (want("rt")) testRealtime();
    printf("\n%s: %d failed\n", fails ? "FAIL" : "ALL OK", fails);
    return fails ? 1 : 0;
}
