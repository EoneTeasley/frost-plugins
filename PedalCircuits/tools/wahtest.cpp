// wahtest: the wah. The CIRCUIT (src/wah_circuit.hpp, offline reference only) against published measurements, with a
// control that must go red when a part value changes; the plugin's LIGHT ENGINE (src/wah.hpp) against the circuit,
// with a control of its own; AUTO; and the plugin path at FL's buffer sizes and speed. Nothing is played.
//   wahtest test                 everything below; exit 1 on any failure
//   wahtest fit                  fit the light engine's table to the circuit and print it (paste into src/wah.hpp)
//   wahtest sweep <model> <pos>  the circuit's and the engine's response (dB) at one rocker position, 0 heel .. 1 toe
//                                (the wah alone, as a signal generator drives it)
//   wahtest render in.wav out.wav [model=0 pedal=50 auto=0 speed=50]   files only
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/wahtest.cpp -o wahtest
#include "wah_circuit.hpp"
#include "testkit.hpp"
#include <chrono>
#include <complex>
#include <functional>
#include <random>

using namespace wah;
using cd = std::complex<double>;

static int fails = 0;
static bool inRange(const char *what, double got, double lo, double hi, const char *src, bool count = true) {
    bool ok = got >= lo && got <= hi; if (!ok && count) fails++;
    printf("  %-48s %9.4g   want %7.4g .. %-7.4g %-4s  %s\n", what, got, lo, hi, ok ? "ok" : "FAIL", src);
    return ok;
}

// ---------------------------------------------------------------- the analysers: stepped sine, lock-in on IN and OUT
using testkit::LockIn;   // the suite's one lock-in (tools/testkit.hpp): sin -> 1, so out/in is the response with its phase

struct Rig {           // one built, settled circuit whose state is restored before every tone, so tones don't interact
    std::unique_ptr<Circuit2> p; double fs; std::vector<double> x0, xp0, xp20; std::vector<double> hist;
    Rig(const Spec &s, double wiper, double rate, const GuitarIn *g = nullptr) : fs(rate) {
        p.reset(build(s, wiper, g)); settle(p->c, 1 / fs);
        x0 = p->c.x; xp0 = p->c.xprev; xp20 = p->c.xprev2;
        for (auto *e : p->c.parts) hist.push_back(stateOf(e));
    }
    static double stateOf(Element *e) {
        if (auto *c = dynamic_cast<Cap *>(e)) return c->ihist;
        if (auto *l = dynamic_cast<Ind *>(e)) return l->iprev;
        return 0;
    }
    void restore() {
        p->c.x = x0; p->c.xprev = xp0; p->c.xprev2 = xp20;
        for (size_t i = 0; i < hist.size(); i++) {
            Element *e = p->c.parts[i];
            if (auto *c = dynamic_cast<Cap *>(e)) c->ihist = hist[i];
            if (auto *l = dynamic_cast<Ind *>(e)) { l->iprev = hist[i]; l->vprev = 0; }
        }
        for (auto *e : p->c.parts) if (auto *l = dynamic_cast<Ind *>(e)) l->vprev = p->c.vp(l->a) - p->c.vp(l->k);
    }
    cd H(double f, double amp = 2e-3) {   // P / IN at f, 2 mV in: small signal, well inside the transistors
        restore();
        double w = 2 * M_PI * f; long ramp = (long)(0.02 * fs), warm = (long)(0.08 * fs), meas = (long)(fs * std::ceil(0.04 * f) / f);
        LockIn a, b;
        for (long i = 0; i < warm + meas; i++) {
            double t = (i + 1) / fs, env = i < ramp ? 0.5 - 0.5 * std::cos(M_PI * i / ramp) : 1;
            p->in->Vv = amp * env * std::sin(w * t); p->c.step();
            if (i >= warm) { a.add(p->in->Vv, w * t); b.add(p->vout(), w * t); }
        }
        return b.val() / a.val();
    }
    double gainDb(double f) { return 20 * std::log10(std::abs(H(f))); }
};

// the plugin's engine measured the same way, through Engine::process at the host rate
struct EngineRig {
    int model; double pedal, fs; const ModelData *md;
    bool guitar = false, ignoreLoad = false; double gv = 1, gt = 1;   // default: the wah alone, as on a bench
    EngineRig(int m, double ped, double rate, const ModelData *data = kModels) : model(m), pedal(ped), fs(rate), md(data) {}
    double gainDb(double f, double amp = 2e-3) {
        Engine e; e.models = md; e.noGuitar = !guitar; e.ignoreLoad = ignoreLoad; e.set(kModel, (float)model); e.set(kPedal, (float)(pedal * 100));
        e.set(kGuitarVolume, (float)(gv * 100)); e.set(kGuitarTone, (float)(gt * 100)); e.prepare(fs, 208);
        double w = 2 * M_PI * f; long ramp = (long)(0.02 * fs), warm = (long)(0.12 * fs), meas = (long)(fs * std::ceil(0.04 * f) / f);
        LockIn a, b; float buf[1];
        for (long i = 0; i < warm + meas; i++) {
            double t = (i + 1) / fs, env = i < ramp ? 0.5 - 0.5 * std::cos(M_PI * i / ramp) : 1, x = amp * env * std::sin(w * t);
            buf[0] = (float)x; e.process(buf, buf, 1);
            if (i >= warm) { a.add(x, w * t); b.add(buf[0], w * t); }
        }
        return 20 * std::log10(std::abs(b.val()) / std::abs(a.val()));
    }
};

struct Peak { double f, db, q, flo, fhi; };
static Peak findPeak(const std::function<double(double)> &g) {
    double bestF = 0, bestG = -1e9;                            // coarse: 1/8 octave 120 Hz .. 6 kHz
    for (double f = 120; f < 6000; f *= std::pow(2.0, 1.0 / 8)) { double v = g(f); if (v > bestG) { bestG = v; bestF = f; } }
    double a = std::log(bestF) - std::log(2.0) / 8, b = std::log(bestF) + std::log(2.0) / 8, gr = (std::sqrt(5.0) - 1) / 2;
    double c = b - gr * (b - a), d = a + gr * (b - a), gc = g(std::exp(c)), gd = g(std::exp(d));
    for (int i = 0; i < 18; i++) {                             // golden section in log f over +-1/8 octave
        if (gc > gd) { b = d; d = c; gd = gc; c = b - gr * (b - a); gc = g(std::exp(c)); }
        else { a = c; c = d; gc = gd; d = a + gr * (b - a); gd = g(std::exp(d)); }
    }
    Peak pk; pk.f = std::exp((a + b) / 2); pk.db = g(pk.f);
    auto edge = [&](double dir) {                               // bisect the -3 dB point on one side
        double lo = std::log(pk.f), hi = lo, target = pk.db - 3.0103;
        for (int i = 0; i < 40; i++) { hi = lo + dir * 0.1 * (i + 1); if (g(std::exp(hi)) < target) break; }
        double in = lo; for (int i = 0; i < 22; i++) { double m = (in + hi) / 2; (g(std::exp(m)) < target ? hi : in) = m; }
        return std::exp((in + hi) / 2);
    };
    pk.flo = edge(-1); pk.fhi = edge(+1); pk.q = pk.f / (pk.fhi - pk.flo);
    return pk;
}

// ---------------------------------------------------------------- the published targets
struct Target { double lo, hi; const char *src; };
struct ModelTargets { Target f[3], q[3], db[3]; };   // heel, middle, toe
static const char *kDunlop = "Dunlop GCB95 manual spec";
static ModelTargets targetsFor(int m) {
    ModelTargets t{};
    const Target none{-1e9, 1e9, "(no published number)"};
    if (m == 0) {
        t.f[0] = {400, 480, "Helmholtz: 440 Hz (433 Hz meas.)"}; t.f[1] = none; t.f[2] = {2110, 2330, "Helmholtz: 2.22 kHz both V846s"};
        t.q[0] = {7, 14, "Helmholtz: bass peaks Q ~10"}; t.q[1] = none; t.q[2] = {1.8, 3.5, "Helmholtz: treble peaks Q ~2.5"};
        t.db[0] = none; t.db[1] = none; t.db[2] = none;
    } else {
        t.f[0] = {350, 450, kDunlop}; t.f[1] = none; t.f[2] = {1500, 2500, kDunlop};
        t.q[0] = {7, 14, "same circuit: Helmholtz heel Q ~10"}; t.q[1] = none; t.q[2] = {1.8, 3.5, "same circuit: toe Q ~2.5"};
        t.db[0] = {17.5, 21.5, "Dunlop: +19.5 dB heel"}; t.db[1] = none; t.db[2] = {17.0, 21.0, "Dunlop: +19.0 dB toe"};
    }
    return t;
}
static const char *kWhere[3] = {"heel", "middle", "toe"};

// grade three peaks (heel, middle, toe) of one pedal against the published numbers; returns how many went red
static int gradePublished(const Peak pk[3], const double wiper[3], int m, bool count) {
    ModelTargets t = targetsFor(m); int bad = 0; char l[90];
    for (int k = 0; k < 3; k++) {
        printf("  -- %s (rocker %.0f%%, wiper %.3f): peak %.1f Hz %+.2f dB, -3 dB %.0f..%.0f Hz, Q %.2f\n",
               kWhere[k], k * 50.0, wiper[k], pk[k].f, pk[k].db, pk[k].flo, pk[k].fhi, pk[k].q);
        if (k == 1) {   // nobody publishes the middle at a known wiper: grade the mechanism instead (Keen / Helmholtz:
                        // C2 looks (1 + A w) times bigger), A from this pedal's own heel and toe
            double r2 = std::pow(pk[2].f / pk[0].f, 2), A = (r2 - 1) / (wiper[0] - wiper[2] * r2);
            double want = pk[2].f * std::sqrt((1 + A * wiper[2]) / (1 + A * wiper[1]));
            printf("  %-48s %9.4g   (Electrosmash's sim: 750 Hz at \"VR1 mid\", wiper not stated: not graded)\n", "middle peak frequency (Hz)", pk[1].f);
            bad += !inRange("middle vs Miller hand calc C2(1 + A w)", pk[1].f, want * 0.92, want * 1.08, "Keen/Helmholtz mechanism", count);
        } else {
            snprintf(l, 90, "%s peak frequency (Hz)", kWhere[k]); bad += !inRange(l, pk[k].f, t.f[k].lo, t.f[k].hi, t.f[k].src, count);
        }
        if (t.q[k].lo > -1e8) { snprintf(l, 90, "%s Q", kWhere[k]); bad += !inRange(l, pk[k].q, t.q[k].lo, t.q[k].hi, t.q[k].src, count); }
        if (t.db[k].lo > -1e8) { snprintf(l, 90, "%s peak gain (dB)", kWhere[k]); bad += !inRange(l, pk[k].db, t.db[k].lo, t.db[k].hi, t.db[k].src, count); }
    }
    return bad;
}
static const double kRefRate = 88200;   // the circuit's run rate in the tests: warps 2.2 kHz by 0.2%
// heel, middle, toe = rocker 0, 0.5, 1
static void circuitPeaks(const Spec &s, Peak pk[3], double wiper[3]) {
    for (int k = 0; k < 3; k++) {
        wiper[k] = wiperFor(s.taper, k * 0.5);
        Rig r(s, wiper[k], kRefRate); pk[k] = findPeak([&](double f) { return r.gainDb(f); });
    }
}

// ---------------------------------------------------------------- 1. the circuit
static void testDC() {
    printf("\n== CIRCUIT: DC operating point ==\n");
    for (int m = 0; m < 2; m++) {
        Spec s = specFor(m); Rig r(s, 0.5, 44100); Circuit &c = r.p->c;
        printf("  %s: Q1 c %.3f  b %.3f  e %.3f   Y %.3f   Q2 b %.3f  e %.3f\n", s.name, c.V("C1"), c.V("B1"), c.V("E1"),
               c.V("Y"), c.V("B2"), c.V("E2"));
        if (s.buffer) printf("    buffer: Q0 b %.3f  e %.3f  c %.3f\n", c.V("B0"), c.V("E0"), c.V("C0"));
        inRange("Q1 collector (V)", c.V("C1"), 3.0, 5.0, "Keen: 3.0-5.0 V on real wahs");
        inRange("Q2 base below Q1 collector by R5's drop (V)", c.V("C1") - c.V("B2"), 0.2, 1.5, "Keen: ~0.5 V (4.14 -> 3.64)");
        inRange("Q2 emitter = base - one Vbe (V)", c.V("B2") - c.V("E2"), 0.5, 0.75, "emitter follower");
        if (s.buffer) inRange("buffer Q0 emitter = base - two Vbe (V)", c.V("B0") - c.V("E0"), 1.0, 1.45, "MPSA13 darlington");
    }
}

static Peak gRefPeaks[2][3]; static double gRefWiper[2][3];
static void testCircuit() {
    for (int m = 0; m < 2; m++) {
        Spec s = specFor(m);
        printf("\n== CIRCUIT %s: peak frequency, Q and gain at heel / middle / toe (solved at %.1f kHz) ==\n", s.name, kRefRate / 1000);
        circuitPeaks(s, gRefPeaks[m], gRefWiper[m]);
        gradePublished(gRefPeaks[m], gRefWiper[m], m, true);
    }
}

// the control: the same grading on a circuit with one part changed must go red, or the grading proves nothing
static void testCircuitControl() {
    printf("\n== CIRCUIT control: change one part, the grading must fail ==\n");
    struct Mut { const char *what; Spec s; int m; };
    Spec a = V846(); a.C2 = 15e-9;        // feedback cap 10n -> 15n (a "bass mod"): moves the whole sweep down
    Spec b = V846(); b.R7 = 100e3;        // Q resistor 33k -> 100k (the "vocal mod"): sharper peaks
    Spec c = GCB95(); c.L = 0.35;         // a 350 mH inductor in the Cry Baby: moves the sweep up
    Mut muts[] = {{"V846 with C2 = 15 nF", a, 0}, {"V846 with R7 = 100k", b, 0}, {"GCB-95 with L1 = 350 mH", c, 1}};
    for (auto &mu : muts) {
        printf("  [%s]\n", mu.what);
        Peak pk[3]; double w[3]; circuitPeaks(mu.s, pk, w);
        int bad = gradePublished(pk, w, mu.m, false);
        bool ok = bad > 0; if (!ok) fails++;
        printf("  => %d check(s) went red: control %s\n", bad, ok ? "ok (the grading can fail)" : "FAIL (the grading cannot see this part)");
    }
}

// ---------------------------------------------------------------- 2. the light engine against the circuit
// returns how many checks went red
static int gradeEngine(int m, double fs, const ModelData *md, bool count) {
    int bad = 0; char l[90];
    Peak pk[3];
    for (int k = 0; k < 3; k++) {
        EngineRig e(m, k * 0.5, fs, md); pk[k] = findPeak([&](double f) { return e.gainDb(f); });
        const Peak &r = gRefPeaks[m][k];
        printf("  -- %s: engine %.1f Hz %+.2f dB Q %.2f | circuit %.1f Hz %+.2f dB Q %.2f\n", kWhere[k], pk[k].f, pk[k].db, pk[k].q, r.f, r.db, r.q);
        snprintf(l, 90, "%s: engine / circuit peak frequency", kWhere[k]); bad += !inRange(l, pk[k].f / r.f, 0.98, 1.02, "within 2%", count);
        snprintf(l, 90, "%s: engine / circuit Q", kWhere[k]); bad += !inRange(l, pk[k].q / r.q, 0.93, 1.07, "within 7%", count);
        snprintf(l, 90, "%s: engine - circuit peak gain (dB)", kWhere[k]); bad += !inRange(l, pk[k].db - r.db, -0.5, 0.5, "within 0.5 dB", count);
    }
    // the whole curve at rocker positions on and between the table's points, 50 Hz .. 8 kHz
    for (double ped : {0.0, 0.2, 0.37, 0.63, 0.8, 1.0}) {
        Spec s = specFor(m); Rig r(s, wiperFor(s.taper, ped), kRefRate); EngineRig e(m, ped, fs, md);
        double worst = 0, wf = 0;
        for (double f = 50; f < 8100; f *= std::pow(2.0, 1.0 / 6)) {
            double d = e.gainDb(f) - r.gainDb(f); if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = f; }
        }
        snprintf(l, 90, "rocker %.0f%%: worst curve difference (dB) at %.0f Hz", ped * 100, wf);
        bad += !inRange(l, std::fabs(worst), 0, 1.0, "engine within 1 dB of the circuit", count);
    }
    return bad;
}

static void testEngine() {
    for (int m = 0; m < 2; m++) {
        printf("\n== ENGINE %s at 48 kHz against the circuit ==\n", kModelNames[m]);
        gradeEngine(m, 48000, kModels, true);
        printf("  .. and the engine against the published numbers directly:\n");
        Peak pk[3]; double w[3];
        for (int k = 0; k < 3; k++) { w[k] = wiperFor(kModels[m].taper, k * 0.5);
            EngineRig e(m, k * 0.5, 48000); pk[k] = findPeak([&](double f) { return e.gainDb(f); }); }
        gradePublished(pk, w, m, true);
    }
    printf("\n== ENGINE control: a table off by one part's worth must fail against the circuit ==\n");
    static ModelData bad[2]; bad[0] = kModels[0]; bad[1] = kModels[1];
    for (auto &r : bad[0].res) r.f0 *= std::sqrt(10.0 / 12.0);   // as if C2 were 12n instead of 10n: 9% lower
    printf("  [V846 table with every f0 x 0.91, as if C2 were 12 nF]\n");
    int n = gradeEngine(0, 48000, bad, false); bool ok = n > 0; if (!ok) fails++;
    printf("  => %d check(s) went red: control %s\n", n, ok ? "ok (the engine grading can fail)" : "FAIL");
    bad[0] = kModels[0]; for (auto &r : bad[0].res) r.q *= 1.25;   // a sharper table (as if R7 were raised)
    printf("  [V846 table with every Q x 1.25]\n");
    n = gradeEngine(0, 48000, bad, false); ok = n > 0; if (!ok) fails++;
    printf("  => %d check(s) went red: control %s\n", n, ok ? "ok (the engine grading can fail)" : "FAIL");
}

// ---------------------------------------------------------------- 3. hot signals: the circuit's compression and clip
struct Harm { double f1, h2, h3; };
static Harm harmonics(const std::vector<double> &y, double f, double fs) {
    double h[4][2] = {}; long n = (long)y.size();
    for (long i = 0; i < n; i++) for (int k = 1; k < 4; k++) { double ph = 2 * M_PI * f * k * i / fs; h[k][0] += y[i] * std::sin(ph); h[k][1] += y[i] * std::cos(ph); }
    double a[4]; for (int k = 1; k < 4; k++) a[k] = 2 * std::hypot(h[k][0], h[k][1]) / n;
    return {a[1], a[2] / a[1], a[3] / a[1]};
}
// the circuit driven by a sine of A volts at f; asym gets (max + min) / (max - min) of the output
static Harm circuitHot(int m, double ped, double f, double A, double *asym = nullptr, double fs = 176400) {
    Spec s = specFor(m); std::unique_ptr<Circuit2> p(build(s, wiperFor(s.taper, ped))); settle(p->c, 1 / fs);
    long warm = (long)(0.3 * fs), meas = (long)(fs * std::ceil(0.1 * f) / f); std::vector<double> y; double dc = 0;
    for (long i = 0; i < warm + meas; i++) { double t = (i + 1) / fs; p->in->Vv = A * std::min(1.0, i / (0.05 * fs)) * std::sin(2 * M_PI * f * t);
        p->c.step(); if (i >= warm) { y.push_back(p->vout()); dc += p->vout(); } }
    dc /= y.size(); double mx = -1e9, mn = 1e9; for (double &v : y) { v -= dc; mx = std::max(mx, v); mn = std::min(mn, v); }
    if (asym) *asym = (mx + mn) / (mx - mn);
    return harmonics(y, f, fs);
}
static Harm engineHot(int m, double ped, double f, double A, double fs = 48000) {
    Engine e; e.noGuitar = true; e.set(kModel, (float)m); e.set(kPedal, (float)(ped * 100)); e.prepare(fs, 208);
    long warm = (long)(0.3 * fs), meas = (long)(fs * std::ceil(0.1 * f) / f); std::vector<double> y; float b[1];
    for (long i = 0; i < warm + meas; i++) { double t = (i + 1) / fs; b[0] = (float)(A * std::min(1.0, i / (0.05 * fs)) * std::sin(2 * M_PI * f * t));
        e.process(b, b, 1); if (i >= warm) y.push_back(b[0]); }
    return harmonics(y, f, fs);
}
static void testHot() {
    printf("\n== HOT signals at the peak: the engine's compression and clip against the circuit ==\n");
    for (int m = 0; m < 2; m++) for (int k : {0, 2}) {
        double ped = k * 0.5, f = gRefPeaks[m][k].f;
        printf("  -- %s %s, %.0f Hz:\n", kModelNames[m], kWhere[k], f);
        for (double A : {0.1, 0.4, 1.0}) {
            Harm c = circuitHot(m, ped, f, A), e = engineHot(m, ped, f, A);
            double thdC = std::hypot(c.h2, c.h3), thdE = std::hypot(e.h2, e.h3);
            printf("     %.1f V in: circuit %.2f V out, h2 %5.2f%% h3 %5.2f%% | engine %.2f V out, h2 %5.2f%% h3 %5.2f%%\n",
                   A, c.f1, 100 * c.h2, 100 * c.h3, e.f1, 100 * e.h2, 100 * e.h3);
            char l[90]; snprintf(l, 90, "%.1f V: engine - circuit fundamental (dB)", A);
            inRange(l, 20 * std::log10(e.f1 / c.f1), -1.5, 1.5, "compression within 1.5 dB");
            if (A >= 0.4) { snprintf(l, 90, "%.1f V: engine / circuit distortion (h2+h3)", A);
                inRange(l, thdE / thdC, 0.4, 2.5, "same order (static shaper vs in-loop)"); }
        }
    }
}

// ---------------------------------------------------------------- 3b. the guitar in front (src/guitar.hpp)
// what a guitar sees: the circuit's input impedance, against the load the engine hands guitar.hpp
static cd circuitZin(int m, double wiper, double f, double fs = 176400) {
    Spec s = specFor(m); std::unique_ptr<Circuit2> p(build(s, wiper)); settle(p->c, 1 / fs);
    long warm = (long)(0.15 * fs), meas = (long)(fs * std::ceil(0.05 * f) / f); LockIn a, b; int r = p->c.bi(p->in->e);
    for (long i = 0; i < warm + meas; i++) { double t = (i + 1) / fs; p->in->Vv = 2e-3 * std::min(1.0, i / (0.03 * fs)) * std::sin(2 * M_PI * f * t);
        p->c.step(); if (i >= warm) { a.add(p->in->Vv, 2 * M_PI * f * t); b.add(p->c.x[r], 2 * M_PI * f * t); } }
    return -a.val() / b.val();
}
static cd loadZ(const guitar::Load &l, double f) {
    cd s(0, 2 * M_PI * f);
    if (l.yd != std::array<double, 3>{}) return (l.yd[0] + l.yd[1] * s + l.yd[2] * s * s) / (l.yn[0] + l.yn[1] * s + l.yn[2] * s * s);
    return l.C > 0 ? l.R + 1.0 / (s * l.C) : cd(l.R);
}
// guitar.hpp's OWN digital error at 48 kHz against its exact analog response (its owner's file; not this test's to fix):
// taken out of the chain comparison below, so what is graded is the wah and the load it hands the guitar
static double guitarDigitalErrDb(int m, double gv, double gt, double f, double fs = 48000) {
    guitar::Pickup p; p.prepare(fs); p.setLoad(inputLoad(m)); p.set(gv, gt);
    double s = 0, c = 0, si = 0, ci = 0; long warm = (long)(0.3 * fs), n = (long)(fs * std::ceil(0.05 * f) / f);
    for (long i = 0; i < warm + n; i++) { double ph = 2 * M_PI * f * i / fs, x = std::sin(ph), y = p.process(x);
        if (i >= warm) { s += y * std::sin(ph); c += y * std::cos(ph); si += x * std::sin(ph); ci += x * std::cos(ph); } }
    return 20 * std::log10(std::hypot(s, c) / std::hypot(si, ci)) - 20 * std::log10(std::abs(guitar::response(p.analog(), f)));
}
static int gradeGuitarChain(int m, double gv, double gt, bool ignoreLoad, bool count) {
    int bad = 0; char l[110]; GuitarIn g{gv, gt};
    printf("     (guitar.hpp's own 48 kHz error, guitar %.0f/%.0f into the %s: %+.2f dB at 6.4 kHz, %+.2f dB at 8 kHz)\n", gv * 100, gt * 100,
           m ? "GCB-95" : "V846", guitarDigitalErrDb(m, gv, gt, 6400), guitarDigitalErrDb(m, gv, gt, 8063));
    for (double ped : {0.0, 0.5, 1.0}) {
        Spec s = specFor(m); Rig r(s, wiperFor(s.taper, ped), kRefRate, &g);
        EngineRig e(m, ped, 48000); e.guitar = true; e.ignoreLoad = ignoreLoad; e.gv = gv; e.gt = gt;
        double worst = 0, wf = 0;
        for (double f = 50; f < 8100; f *= std::pow(2.0, 1.0 / 6)) {
            double d = e.gainDb(f) - r.gainDb(f) - guitarDigitalErrDb(m, gv, gt, f); if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = f; } }
        snprintf(l, 110, "guitar %.0f/%.0f, rocker %.0f%%: worst (dB) at %.0f Hz", gv * 100, gt * 100, ped * 100, wf);
        bad += !inRange(l, std::fabs(worst), 0, 1.0, "wah + its load within 1 dB of the circuit (guitar.hpp's own error out)", count);
    }
    return bad;
}
static void testGuitar() {
    printf("\n== GUITAR in front (src/guitar.hpp): the load each wah puts on it, and the whole chain against the circuit ==\n");
    for (int m = 0; m < 2; m++) {
        double worst = 0, wf = 0;
        for (double w : {0.0, 0.5, 1.0}) for (double f : {40.0, 100.0, 300.0, 1000.0, 3000.0, 8000.0}) {
            double d = 20 * std::log10(std::abs(loadZ(inputLoad(m), f)) / std::abs(circuitZin(m, w, f)));
            if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = f; } }
        char l[110]; snprintf(l, 110, "%s: input impedance, engine's load vs circuit (dB) at %.0f Hz", m ? "GCB-95" : "V846", wf);
        inRange(l, std::fabs(worst), 0, 1.0, "|Z| within 1 dB, 40 Hz-8 kHz, 3 rocker positions");
    }
    for (int m = 0; m < 2; m++) {
        printf("  -- %s\n", kModelNames[m]);
        gradeGuitarChain(m, 1.0, 1.0, false, true);
        gradeGuitarChain(m, 0.5, 1.0, false, true);
        gradeGuitarChain(m, 1.0, 0.0, false, true);
    }
    printf("  [control: the V846 chain with the guitar into 1 Mohm instead of the wah's 68k + 10 nF]\n");
    int n = gradeGuitarChain(0, 1.0, 1.0, true, false); bool ok = n > 0; if (!ok) fails++;
    printf("  => %d check(s) went red: control %s\n", n, ok ? "ok (the wah's loading is audible and graded)" : "FAIL (the load does not matter to the grade)");
}

// ---------------------------------------------------------------- 4. AUTO and the plugin path
static std::vector<double> bands(const std::vector<float> &x, int rate) {   // third-octave band energies, 50 Hz .. 16 kHz
    std::vector<double> out;
    for (double fc = 50; fc < 16500; fc *= std::pow(2.0, 1.0 / 3)) {
        double w = 2 * M_PI * fc / rate, q = 4.32, al = std::sin(w) / (2 * q), a0 = 1 + al;
        double b0 = al / a0, b2 = -al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0, z1 = 0, z2 = 0, e = 0;
        for (float v : x) { double y = b0 * v + z1; z1 = -a1 * y + z2; z2 = b2 * v - a2 * y; e += y * y; }
        out.push_back(e);
    }
    return out;
}
// a plucked-string-ish test note: harmonics with a decay, so AUTO has something to follow
static std::vector<float> pluckTrain(double fs, double secs, double peak, unsigned seed = 1) {
    std::vector<float> x((size_t)(fs * secs), 0.f); std::mt19937 rng(seed);
    double notes[] = {110, 146.8, 196, 164.8, 220, 82.4};
    for (int n = 0; n * 0.5 < secs; n++) {
        double f0 = notes[n % 6]; size_t t0 = (size_t)(n * 0.5 * fs);
        for (size_t i = 0; t0 + i < x.size() && i < (size_t)(0.5 * fs); i++) {
            double t = i / fs, v = 0;
            for (int k = 1; k <= 12; k++) v += std::sin(2 * M_PI * f0 * k * t) * std::exp(-t * (3 + 1.5 * k)) / k;
            x[t0 + i] += (float)(peak * 0.5 * v);
        }
    }
    return x;
}
static double centroid(const std::vector<float> &y, size_t a, size_t b, double fs) {   // spectral centroid by a DFT
    double num = 0, den = 0; size_t n = b - a;
    for (double f = 100; f < 5000; f *= std::pow(2.0, 1.0 / 12)) {
        cd s = 0; for (size_t i = 0; i < n; i++) { double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / n); s += (double)y[a + i] * w * std::polar(1.0, -2 * M_PI * f * i / fs); }
        double p = std::norm(s); num += p * f; den += p;
    }
    return num / den;
}

static void testAuto() {
    printf("\n== AUTO: playing moves the pedal, silence lets it fall back ==\n");
    double fs = 44100; auto x = pluckTrain(fs, 3.0, 0.3);
    for (int speedPct : {0, 100}) {
        Engine e; e.set(kPedal, 0); e.set(kAuto, 100); e.set(kSpeed, (float)speedPct); e.set(kModel, 0); e.prepare(fs, 208);
        std::vector<float> y = x; std::vector<double> pos(y.size());
        for (size_t i = 0; i < y.size(); i++) { e.process(&y[i], &y[i], 1); pos[i] = e.position(); }
        double maxPos = 0; for (size_t i = 0; i < (size_t)(0.5 * fs); i++) maxPos = std::max(maxPos, pos[i]);
        double lateNote = pos[(size_t)(0.45 * fs)];
        char l[90];
        snprintf(l, 90, "speed %d%%: highest rocker position on a pick", speedPct);
        inRange(l, maxPos, 0.5, 1.0, "AUTO 100% from heel must reach past the middle");
        snprintf(l, 90, "speed %d%%: position 0.45 s into a fading note", speedPct);
        if (speedPct == 100) inRange(l, lateNote, 0.0, maxPos * 0.8, "fast speed falls back as the note fades");
        else printf("  %-48s %9.4g   (slow speed: a swell, not graded)\n", l, lateNote);
    }
    {   // the sound follows: the attack of a note is brighter than its tail with AUTO on, and not with AUTO off
        double c[2][2];
        for (int au = 0; au < 2; au++) {
            Engine e; e.set(kPedal, 0); e.set(kAuto, au ? 100.f : 0.f); e.set(kSpeed, 100); e.prepare(fs, 208);
            std::vector<float> y = x; e.process(y.data(), y.data(), (int)y.size());
            size_t n0 = (size_t)(2.0 * fs), win = 2048;
            c[au][0] = centroid(y, n0 + 200, n0 + 200 + win, fs); c[au][1] = centroid(y, n0 + (size_t)(0.38 * fs), n0 + (size_t)(0.38 * fs) + win, fs);
            printf("  AUTO %s: spectral centroid attack %.0f Hz, tail %.0f Hz\n", au ? "100%" : "  0%", c[au][0], c[au][1]);
        }
        inRange("AUTO on: attack / tail centroid ratio", c[1][0] / c[1][1], 1.15, 100, "brighter on the pick");
        inRange("AUTO off: attack / tail centroid ratio", c[0][0] / c[0][1], 0.0, 1.15, "the rocker alone does not move");
    }
}

static void testPlugin() {
    printf("\n== plugin path: FL's slices at 48 kHz, CPU, the host rate, model switch ==\n");
    double fs = 48000, secs = 6.0; auto x = pluckTrain(fs, secs, 0.5, 7);
    {   // FL hands 2..208-sample slices; the result must not depend on the slicing
        Engine a, b; for (Engine *e : {&a, &b}) { e->set(kPedal, 40); e->set(kAuto, 60); e->set(kSpeed, 70); e->prepare(fs, 208); }
        std::vector<float> ya = x, yb = x; std::mt19937 rng(3);
        double best = 1e9;
        for (int rep = 0; rep < 5; rep++) {   // best of five: the machine is shared, the engine's cost is the floor
            std::vector<float> yr = x; Engine c; c.set(kPedal, 40); c.set(kAuto, 60); c.set(kSpeed, 70); c.prepare(fs, 208); std::mt19937 rr(3);
            auto t0 = std::chrono::steady_clock::now();
            for (size_t i = 0; i < yr.size();) { int n = (int)std::min<size_t>(2 + rr() % 207, yr.size() - i); c.process(&yr[i], &yr[i], n); i += n; }
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        }
        for (size_t i = 0; i < ya.size();) { int n = (int)std::min<size_t>(2 + rng() % 207, ya.size() - i); a.process(&ya[i], &ya[i], n); i += n; }
        for (size_t i = 0; i < yb.size(); i += 208) b.process(&yb[i], &yb[i], (int)std::min<size_t>(208, yb.size() - i));
        double d = 0, pk = 0; bool finite = true;
        for (size_t i = 0; i < ya.size(); i++) { d = std::max(d, (double)std::fabs(ya[i] - yb[i])); pk = std::max(pk, (double)std::fabs(ya[i])); finite &= std::isfinite(ya[i]); }
        inRange("random 2-208 slices vs 208 blocks: max difference", d, 0, 1e-6, "slicing must not matter");
        inRange("output finite (1 = yes)", finite ? 1 : 0, 1, 1, "");
        inRange("CPU at 48 kHz, 2-208 slices: share of one core", best / secs, 0, 0.01, "SUITE.md: 1% or less for a pedal");
        printf("  (%.3f%% of a core; output peak %.3f, latency %d samples)\n", 100 * best / secs, pk, a.latency());
    }
    // the host rate: 44.1 kHz against 96 kHz on the same loud playing, heel / toe / AUTO moving, by third-octave band
    // power (what you hear). Each band is the wah's OUTPUT over its INPUT at that rate: the band filters themselves warp
    // near Nyquist (the input alone reads -0.8 dB at 8 kHz, 44.1 against 96 kHz), and that is the instrument, not the wah
    for (int setting = 0; setting < 3; setting++) {
        int ped = setting == 1 ? 100 : 0, au = setting == 2 ? 100 : 0;
        auto ratio = [&](double rate) { auto xx = pluckTrain(rate, secs, 0.5, 7); auto bi = bands(xx, (int)rate);
            Engine e; e.set(kPedal, (float)ped); e.set(kAuto, (float)au); e.prepare(rate, 208);
            e.process(xx.data(), xx.data(), (int)xx.size()); auto bo = bands(xx, (int)rate);
            std::vector<double> r(bo.size()); for (size_t k = 0; k < r.size(); k++) r[k] = bo[k] / std::max(bi[k], 1e-30); return std::make_pair(r, bo); };
        auto [r96, o96] = ratio(96000); auto [r44, o44] = ratio(44100); (void)o44;
        double tot = 0; for (double v : o96) tot += v;
        double worst = 0, wf = 0, fc = 50;
        for (size_t k = 0; k < r96.size(); k++, fc *= std::pow(2.0, 1.0 / 3)) { if (o96[k] < tot * 1e-6 || fc > 13000) continue;
            double d = 10 * std::log10(r44[k] / r96[k]); if (std::fabs(d) > std::fabs(worst)) { worst = d; wf = fc; } }
        char l[90]; snprintf(l, 90, "%s: 44.1 vs 96 kHz, worst band 50 Hz-12.8 kHz at %.0f Hz", setting == 0 ? "heel" : setting == 1 ? "toe " : "AUTO", wf);
        inRange(l, std::fabs(worst), 0, 0.5, "the host rate does not change the tone");
    }
    {   // switching model mid-note: no step bigger than the playing's own
        Engine e; e.set(kPedal, 50); e.prepare(fs, 208); std::vector<float> y = x;
        size_t sw = (size_t)(1.1 * fs); double jump = 0, normal = 0;
        for (size_t i = 0; i < y.size(); i += 64) {
            if (i >= sw && i < sw + 64) e.set(kModel, 1);
            e.process(&y[i], &y[i], (int)std::min<size_t>(64, y.size() - i));
        }
        for (size_t i = 1; i < y.size(); i++) { double d = std::fabs(y[i] - y[i - 1]); if (i > sw && i < sw + (size_t)(0.03 * fs)) jump = std::max(jump, d); else if (i > fs * 0.6) normal = std::max(normal, d); }
        inRange("model switch: biggest sample step / normal biggest", jump / normal, 0, 1.2, "the 20 ms fade hides the switch");
    }
}

// ---------------------------------------------------------------- fit: the light engine's table from the circuit
static std::vector<double> lsq(const std::vector<std::vector<double>> &A, const std::vector<double> &b) {   // the suite's one dense solve (testkit::csolve), real in, real out
    std::vector<std::vector<cd>> Ac(A.size()); for (size_t i = 0; i < A.size(); i++) Ac[i].assign(A[i].begin(), A[i].end());
    auto x = testkit::csolve(Ac, std::vector<cd>(b.begin(), b.end()));
    std::vector<double> r(x.size()); for (size_t i = 0; i < x.size(); i++) r[i] = x[i].real(); return r;
}
static std::vector<cd> roots(const std::vector<double> &c) {    // Durand-Kerner
    int n = (int)c.size() - 1; std::vector<cd> z(n);
    for (int i = 0; i < n; i++) z[i] = std::pow(cd(0.4, 0.9), i);
    for (int it = 0; it < 800; it++) for (int i = 0; i < n; i++) {
        cd v = 0, sp = 1; for (int j = 0; j <= n; j++) { v += c[j] / c[n] * sp; sp *= z[i]; }
        cd d = 1; for (int j = 0; j < n; j++) if (j != i) d *= z[i] - z[j];
        z[i] -= v / d;
    }
    return z;
}
// Sanathanan-Koerner fit of N(s)/D(s), orders nb/na (D monic), s normalised to 1 kHz, relative-error weights; with
// `pre`, fits H / pre(s) (a known factor held fixed)
static void skFit(const std::vector<double> &F, const std::vector<cd> &H, int nb, int na, std::vector<double> &bb, std::vector<double> &aa,
                  const std::function<cd(cd)> &pre = nullptr) {
    const double wn = 2 * M_PI * 1000; int K = (int)F.size(), U = nb + 1 + na; std::vector<double> wt(K, 1.0);
    bb.assign(nb + 1, 0); aa.assign(na + 1, 0);
    for (int it = 0; it < 15; it++) {
        std::vector<std::vector<double>> N(U, std::vector<double>(U, 0)); std::vector<double> R(U, 0);
        for (int k = 0; k < K; k++) {
            cd sk(0, 2 * M_PI * F[k] / wn), Hk = pre ? H[k] / pre(sk) : H[k]; std::vector<cd> row(U); cd sp = 1;
            for (int j = 0; j <= nb; j++) { row[j] = sp; sp *= sk; }
            sp = 1; for (int j = 0; j < na; j++) { row[nb + 1 + j] = -Hk * sp; sp *= sk; }
            cd rhs = Hk * std::pow(sk, na); double g = wt[k] / std::abs(Hk); g *= g;
            for (int a = 0; a < U; a++) { for (int b = 0; b < U; b++) N[a][b] += g * (row[a] * std::conj(row[b])).real(); R[a] += g * (row[a] * std::conj(rhs)).real(); }
        }
        auto x = lsq(N, R); for (int j = 0; j <= nb; j++) bb[j] = x[j]; for (int j = 0; j < na; j++) aa[j] = x[nb + 1 + j]; aa[na] = 1;
        for (int k = 0; k < K; k++) { cd sk(0, 2 * M_PI * F[k] / wn), D = 0, sp = 1; for (int j = 0; j <= na; j++) { D += aa[j] * sp; sp *= sk; } wt[k] = 1 / std::abs(D); }
    }
}
static double median(std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }

// the hot-signal stage on a steady sine of amplitude a (the linear output), as the engine does it
static Harm shaperHarm(double a, const Drive &d, double *asym) {
    const int N = 128; std::vector<double> y(N); double dc = 0, mx = -1e9, mn = 1e9;
    double r = a / d.va, r2 = r * r; a /= std::sqrt(std::sqrt(1 + r2 * r2));
    for (int i = 0; i < N; i++) { double v = a * std::sin(2 * M_PI * i / N), u = v + d.b * v * v; y[i] = u > 0 ? d.vp * std::tanh(u / d.vp) : d.vn * std::tanh(u / d.vn); dc += y[i] / N; }
    for (double &v : y) { v -= dc; mx = std::max(mx, v); mn = std::min(mn, v); }
    if (asym) *asym = (mx + mn) / (mx - mn);
    static double tab[4][2][N]; static bool made = false;          // the grid calls this millions of times
    if (!made) { for (int k = 1; k < 4; k++) for (int i = 0; i < N; i++) { tab[k][0][i] = std::sin(2 * M_PI * k * i / N); tab[k][1][i] = std::cos(2 * M_PI * k * i / N); } made = true; }
    double h[4]; for (int k = 1; k < 4; k++) { double s = 0, c = 0; for (int i = 0; i < N; i++) { s += y[i] * tab[k][0][i]; c += y[i] * tab[k][1][i]; } h[k] = 2 * std::hypot(s, c) / N; }
    return {h[1], h[2] / h[1], h[3] / h[1]};
}
static Drive fitDrive(int m, double ped, double f) {
    const double As[] = {0.02, 0.1, 0.2, 0.4, 0.7, 1.0, 1.5}; Harm r[7]; double ra[7];
    for (int i = 0; i < 7; i++) r[i] = circuitHot(m, ped, f, As[i], &ra[i]);
    double G = r[0].f1 / As[0], best = 1e18; Drive bd{};
    for (double va : {1.5, 1.75, 2.0, 2.25, 2.5, 2.75, 3.0, 3.25, 3.5, 3.75, 4.0, 4.5, 5.0, 6.0, 8.0, 1e3})
        for (double vp = 1.5; vp <= 12.01; vp += 0.25) for (double vn = 1.5; vn <= 12.01; vn += 0.25) for (double b = -0.1; b <= 0.1001; b += 0.005) {
            Drive d{va, vp, vn, b}; double e = 0;
            for (int i = 1; i < 7; i++) {
                double as; Harm s = shaperHarm(As[i] * G, d, &as);
                double d1 = 20 * std::log10(s.f1 / r[i].f1), d2 = 20 * std::log10((s.h2 + 1e-5) / (r[i].h2 + 1e-5)), d3 = 20 * std::log10((s.h3 + 5e-4) / (r[i].h3 + 5e-4));
                e += d1 * d1 + 0.05 * d2 * d2 + 0.05 * d3 * d3 + (as * ra[i] < 0 ? 40 * std::fabs(ra[i]) : 0.0);   // lopsided the same way
            }
            if (e < best) { best = e; bd = d; }
        }
    printf("// drive fit %s %s at %.0f Hz: va %.2f vp %.2f vn %.2f b %+.3f\n", kModelNames[m], ped > 0.5 ? "toe" : "heel", f, bd.va, bd.vp, bd.vn, bd.b);
    for (int i = 0; i < 7; i++) { double as; Harm s = shaperHarm(As[i] * G, bd, &as);
        printf("//   %.2f V: circuit %.3f V h2 %5.2f%% h3 %5.2f%% lopsided %+.2f | shaper %.3f V (%+.2f dB) h2 %5.2f%% h3 %5.2f%% lopsided %+.2f\n",
               As[i], r[i].f1, 100 * r[i].h2, 100 * r[i].h3, ra[i], s.f1, 20 * std::log10(s.f1 / r[i].f1), 100 * s.h2, 100 * s.h3, as); }
    return bd;
}

static void fitAll() {
    const double rate = 176400, wn = 2 * M_PI * 1000;
    printf("// fitted by \"wahtest fit\" from src/wah_circuit.hpp (circuit solved at %.1f kHz)\n", rate / 1000);
    std::string out = "inline constexpr ModelData kModels[2] = {\n";
    for (int m = 0; m < 2; m++) {
        Spec s = specFor(m);
        std::vector<double> F; for (double f = 20; f < 17000; f *= std::pow(2.0, 1.0 / 8)) F.push_back(f);
        std::vector<std::vector<cd>> H(kN);
        std::vector<double> zl, zm, zh, p1, p2;
        for (int i = 0; i < kN; i++) {   // the full 4/4 fit at each wiper: which poles and zeros move?
            Rig r(s, (double)i / (kN - 1), rate); for (double f : F) H[i].push_back(r.H(f));
            std::vector<double> bb, aa; skFit(F, H[i], 4, 4, bb, aa);
            std::vector<double> rp, rz;
            for (cd z : roots(aa)) if (std::fabs(z.imag()) < 1e-6 * std::abs(z) + 1e-9) rp.push_back(-z.real() * 1000);
            for (cd z : roots(bb)) if (std::fabs(z.imag()) < 1e-6 * std::abs(z) + 1e-9) rz.push_back(std::fabs(z.real()) * 1000);
            std::sort(rp.begin(), rp.end()); std::sort(rz.begin(), rz.end());
            if (rp.size() != 2 || rz.size() != 4) { printf("// wiper %d: %zu real poles, %zu real zeros -- the shape changed, stop\n", i, rp.size(), rz.size()); exit(1); }
            p1.push_back(rp[0]); p2.push_back(rp[1]); zl.push_back(rz[1]); zm.push_back(rz[2]); zh.push_back(rz[3]);   // rz[0]: the DC zero
            printf("// %s wiper %.4f: real poles %.2f %.2f Hz, zeros (DC %.2f) %.2f %.2f %.0f Hz\n", s.name, (double)i / (kN - 1), rp[0], rp[1], rz[0], rz[1], rz[2], rz[3]);
        }
        double Zl = median(zl), Zm = median(zm), Zh = median(zh), P1 = median(p1), P2 = median(p2);
        char b[400];
        snprintf(b, 400, "    {Taper::%s, %.5g, %.5g, %.5g, %.5g, %.5g,   // %s\n     {", s.taper == Taper::S ? "S" : "Linear", Zl, Zm, P1, P2, Zh, s.name); out += b;
        double worstAll = 0;
        auto fixedPart = [&](cd sw) { return sw * (1.0 + sw / (2 * M_PI * Zh)) * (sw + 2 * M_PI * Zl) * (sw + 2 * M_PI * Zm) / ((sw + 2 * M_PI * P1) * (sw + 2 * M_PI * P2)); };
        for (int i = 0; i < kN; i++) {   // the fixed part held: refit only the moving pair, K / (s^2 + b s + c) in s / 1 kHz
            std::vector<double> bb, aa; skFit(F, H[i], 0, 2, bb, aa, [&](cd sn) { return fixedPart(sn * wn); });
            double w0 = std::sqrt(aa[0]) * wn, q = w0 / (aa[1] * wn);
            double K = bb[0] * wn * wn, g = K / w0;   // H = fixed * K / D (rad/s); K / D = (K / w0) * (w0 / D) -> the SVF band out / s
            double worst = 0;
            for (size_t k = 0; k < F.size(); k++) { if (F[k] > 16000) continue;
                cd sw(0, 2 * M_PI * F[k]); cd Hm = fixedPart(sw) * K / (sw * sw + w0 / q * sw + w0 * w0);
                worst = std::max(worst, std::fabs(20 * std::log10(std::abs(Hm) / std::abs(H[i][k])))); }
            worstAll = std::max(worstAll, worst);
            snprintf(b, 400, "{%.6g, %.5g, %.6g}%s", w0 / (2 * M_PI), q, g, i + 1 < kN ? (i % 3 == 2 ? ",\n      " : ", ") : "}"); out += b;
        }
        printf("// %s: fixed zeros %.3f %.3f Hz, poles %.3f %.3f Hz, high zero %.0f Hz; worst fit error over the 17 wipers %.3f dB (20 Hz .. 16 kHz)\n",
               s.name, Zl, Zm, P1, P2, Zh, worstAll);
        Rig rt(s, wiperFor(s.taper, 1.0), 88200), rh(s, wiperFor(s.taper, 0.0), 88200);
        double ft = findPeak([&](double f) { return rt.gainDb(f); }).f, fh = findPeak([&](double f) { return rh.gainDb(f); }).f;
        Drive toe = fitDrive(m, 1.0, ft), heel = fitDrive(m, 0.0, fh);
        snprintf(b, 400, ",\n     {%.3g, %.3g, %.3g, %.3g}, {%.3g, %.3g, %.3g, %.3g}}%s\n", toe.va, toe.vp, toe.vn, toe.b, heel.va, heel.vp, heel.vn, heel.b, m == 0 ? "," : ""); out += b;
    }
    out += "};\n";
    printf("%s", out.c_str());
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "fit") { fitAll(); return 0; }
    if (mode == "sweep" && argc > 3) {
        int m = atoi(argv[2]); double pos = atof(argv[3]); Spec s = specFor(m); Rig r(s, wiperFor(s.taper, pos), kRefRate); EngineRig e(m, pos, 48000);
        printf("    Hz   circuit  engine\n");
        for (double f = 50; f < 10000; f *= std::pow(2.0, 1.0 / 6)) printf("%8.1f %+7.2f %+7.2f\n", f, r.gainDb(f), e.gainDb(f));
        return 0;
    }
    if (mode == "render" && argc > 3) {
        auto w = audio::readWav(argv[2]); Engine e;
        e.set(kModel, argc > 4 ? (float)atof(argv[4]) : 0.f); e.set(kPedal, argc > 5 ? (float)atof(argv[5]) : 50.f);
        e.set(kAuto, argc > 6 ? (float)atof(argv[6]) : 0.f); e.set(kSpeed, argc > 7 ? (float)atof(argv[7]) : 50.f); e.prepare(w.rate, 208);
        std::vector<float> y = w.mono; for (size_t i = 0; i < y.size(); i += 208) e.process(&y[i], &y[i], (int)std::min<size_t>(208, y.size() - i));
        audio::writeWav(argv[3], y, w.rate); printf("wrote %s (nothing played)\n", argv[3]); return 0;
    }
    auto t0 = std::chrono::steady_clock::now();
    testDC();
    testCircuit();
    testCircuitControl();
    testEngine();
    testHot();
    testGuitar();
    testAuto();
    testPlugin();
    printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    return fails ? 1 : 0;
}
