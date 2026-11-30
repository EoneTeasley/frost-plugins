// fuzzfacetest: the LIGHT Fuzz Face engine (src/fuzzface.hpp, no circuit solved per sample) graded against the same
// circuit solved part by part on the house solver (tools/fuzzfaceref.hpp, offline only), and the circuit itself graded
// against hand nodal analysis and published Fuzz Face numbers. Controls prove the checks can fail.
//   fuzzfacetest test                                   every check; renders a few files (nothing is played)
//   fuzzfacetest render in.wav out.wav [type=0 fuzz=100 volume=85 guitar=100 tone=100 bias=50 temp=25 inpeak=0.25]
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/fuzzfacetest.cpp -o fuzzfacetest
#include "../tools/fuzzfaceref.hpp"
#include "../tools/testkit.hpp"
#include <chrono>
#include <complex>
#include <map>
#include <random>
#include <string>

using namespace fuzzface;
using cd = std::complex<double>;

static int fails = 0;
static bool check(const char *what, double got, double want, double tolRel, bool count = true) {
    double err = std::fabs(got - want) / std::max(1e-12, std::fabs(want));
    bool ok = err <= tolRel; if (!ok && count) fails++;
    printf("  %-70s got %10.5g  want %10.5g  (%5.2f%%) %s\n", what, got, want, 100 * err, ok ? "ok" : (count ? "FAIL" : "(out)"));
    return ok;
}
static bool inside(const char *what, double got, double lo, double hi, bool count = true) {
    bool ok = got >= lo && got <= hi; if (!ok && count) fails++;
    printf("  %-70s got %10.5g  want %g..%g  %s\n", what, got, lo, hi, ok ? "ok" : (count ? "FAIL" : "(out)"));
    return ok;
}
static void control(const char *what, bool checkPassed) {   // a control passes when the check it feeds FAILS
    if (checkPassed) fails++;
    printf("  CONTROL %-62s the check %s -> %s\n", what, checkPassed ? "passed" : "failed", checkPassed ? "FAIL (the check cannot fail)" : "ok");
}
using testkit::LockIn;
static double dB(double x) { return 20 * std::log10(x); }
static const char *kindName(int k) { return k == Germanium ? "Ge" : "Si"; }
static const double FS = 176400;   // the reference circuit's rate

// ---------------- the small-signal circuit by hand: complex nodal analysis around the DC point ----------------
enum { nP, nTn, nIN, nB1, nC1, nE2, nW, nC2, nOJ, nOC, nVO, nN };
// drive = 0: the emf through the guitar; drive = 1: IN held at 1 V (the pedal alone, for its input impedance)
static std::vector<cd> handAC(int kind, const Knobs &k, double f, int drive) {
    Pair p = devices(kind, k.tempC); DC d = designDC(kind, k.tempC, biasR1(k.bias)); const guitar::Parts &g = guitar::kStrat;
    cd s(0, 2 * M_PI * f);
    std::vector<std::vector<cd>> Y(nN, std::vector<cd>(nN, 0.0)); std::vector<cd> I(nN, 0.0);
    auto G = [&](int a, int b, cd y) { if (a >= 0) Y[a][a] += y; if (b >= 0) Y[b][b] += y; if (a >= 0 && b >= 0) { Y[a][b] -= y; Y[b][a] -= y; } };
    if (drive == 0) {
        cd yc = 1.0 / (g.Rcoil + s * g.L); Y[nP][nP] += yc; I[nP] += yc * 1.0;   // emf = 1
        G(nP, -1, s * g.Cp); G(nP, nTn, 1 / std::max(g.tonePot * audioTaper(k.tone), 10.0)); G(nTn, -1, s * g.toneC);
        double gb = potFrac(audioTaper(k.guitar));
        G(nP, nIN, 1 / (g.volPot * (1 - gb))); G(nIN, -1, 1 / (g.volPot * gb) + s * g.cable);
        G(nIN, nB1, s * kCin);
    } else {
        Y[nIN][nIN] = 1; I[nIN] = 1;
        Y[nB1][nB1] += s * kCin; I[nB1] += s * kCin * 1.0;
    }
    stampBJT(Y, p.q1, nC1, nB1, -1, d.vb1, d.vb1 - d.vc1);   // the engine's own stamp (one copy of the device math)
    G(nC1, -1, 1 / biasR1(k.bias));
    stampBJT(Y, p.q2, nC2, nC1, nE2, d.vc1 - d.ve2, d.vc1 - d.vc2);
    G(nE2, nB1, 1 / kRfb);
    double fz = potFrac(k.fuzz); G(nE2, nW, 1 / (kFuzzPot * (1 - fz))); G(nW, -1, 1 / (kFuzzPot * fz) + s * kCfuzz);
    G(nC2, nOJ, 1 / kRc2); G(nOJ, -1, 1 / p.rTop); G(nOJ, nOC, s * kCout);
    double vb = potFrac(audioTaper(k.volume)); G(nOC, nVO, 1 / (kVolPot * (1 - vb))); G(nVO, -1, 1 / (kVolPot * vb) + 1 / kLoad);
    for (int i = 0; i < nN; i++) if (std::abs(Y[i][i]) == 0) { Y[i][i] = 1; I[i] = 0; }
    return testkit::csolve(Y, I);
}

// ======================= 1. the reference circuit and the engine's design math (DC) =======================
static bool publishedGe(double vc1, double vc2, bool count) {   // Keen: Q1 collector ~0.5 V; Analog Man: Q2 ~5 V
    bool a = inside("Ge Q1 collector |V| (Keen: \"about half a volt\"; Is fitted to it)", vc1, 0.3, 0.8, count);
    bool b = inside("Ge Q2 collector |V| (predicted; Analog Man: \"SWEET SPOT ... about 5 volts\")", vc2, 4.0, 6.0, count);
    return a && b;
}
static void testDC() {
    printf("\n== DC bias: the circuit solver vs the engine's own DC solve (Bias 50%% = the stock 33k, 25 C) ==\n");
    for (int kind : {Germanium, Silicon}) {
        Knobs k; auto *f = fuzzref::build(kind, k); fuzzref::powerUp(f, 1 / FS);
        DC d = designDC(kind, 25, kR1); double s = f->s;
        printf("  %s circuit: Q1 b %.4f c %.4f | Q2 e %.4f c %.4f  (NPN-sense volts; %d unknowns)\n", kindName(kind),
               s * f->c.V("B1"), s * f->c.V("C1"), s * f->c.V("E2"), s * f->c.V("C2"), f->c.N());
        char l[100];
        snprintf(l, 100, "%s Q1 base: engine design vs circuit", kindName(kind)); check(l, d.vb1, s * f->c.V("B1"), 0.005);
        snprintf(l, 100, "%s Q1 collector: engine design vs circuit", kindName(kind)); check(l, d.vc1, s * f->c.V("C1"), 0.005);
        snprintf(l, 100, "%s Q2 emitter: engine design vs circuit", kindName(kind)); check(l, d.ve2, s * f->c.V("E2"), 0.005);
        snprintf(l, 100, "%s Q2 collector: engine design vs circuit", kindName(kind)); check(l, d.vc2, s * f->c.V("C2"), 0.005);
        if (kind == Germanium) publishedGe(s * f->c.V("C1"), s * f->c.V("C2"), true);
        else {   // no published silicon chart found: the circuit's own arithmetic, Vc1 = Vbe1 + Vbe2 + a little
            inside("Si Q1 collector |V| (two silicon junctions, ~1.1-1.4 V)", s * f->c.V("C1"), 1.0, 1.5);
            inside("Si Q2 collector |V| (not saturated, not cut off)", s * f->c.V("C2"), 1.0, 8.0);
        }
        fuzzref::destroy(f);
    }
    {
        DC bad = designDC(Germanium, 25, 3.3e3);
        printf("  control: a germanium pedal with 3.3k for Q1's 33k (Q2 collector %.3f V)\n", bad.vc2);
        control("mis-built 3.3k pedal against the published Ge window", publishedGe(bad.vc1, bad.vc2, false));
    }
    printf("\n== temperature (Bias 50%%) ==\n");
    double shift[2];
    for (int kind : {Germanium, Silicon}) {
        double v[2]; int i = 0;
        for (double T : {25.0, 40.0}) {
            Knobs k; k.tempC = T; auto *f = fuzzref::build(kind, k); fuzzref::powerUp(f, 1 / FS);
            v[i++] = designDC(kind, T, kR1).vc2;
            char l[100]; snprintf(l, 100, "%s Q2 collector at %.0f C: engine design vs circuit", kindName(kind), T);
            check(l, v[i - 1], f->s * f->c.V("C2"), 0.005); fuzzref::destroy(f);
        }
        shift[kind] = v[1] - v[0];
        printf("  %s Q2 collector: %.3f V at 25 C, %.3f V at 40 C (%+.3f V)\n", kindName(kind), v[0], v[1], shift[kind]);
    }
    inside("Ge Q2 collector moves with 15 C of heat (Fuzz Central: germanium's \"temperature instability\")", std::fabs(shift[0]), 0.5, 9);
    inside("Ge moves at least 3x as far as Si (\"Silicon ... free of\" it)", std::fabs(shift[0]) / std::max(1e-9, std::fabs(shift[1])), 3, 1e9);
    printf("\n== the Bias knob (the reissue's trimmer as Q1's collector resistor) ==\n");
    for (int kind : {Germanium, Silicon}) {
        double prev = -1, lo = 99, hi = -99; bool mono = true;
        printf("  %s Q2 collector:", kindName(kind));
        for (double b : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            double v = designDC(kind, 25, biasR1(b)).vc2; printf("  %3.0f%% %.2f V", b * 100, v);
            if (v <= prev) mono = false; prev = v; lo = std::min(lo, v); hi = std::max(hi, v);
        }
        printf("\n");
        char l[100]; snprintf(l, 100, "%s Bias raises Q2's collector voltage at every step", kindName(kind));
        inside(l, mono ? 1 : 0, 1, 1);
        if (kind == Germanium) { inside("Ge Bias range reaches below 4.5 V", lo, 0, 4.5); inside("Ge Bias range reaches above 5.5 V", hi, 5.5, 9); }
    }
}

// ======================= 2. small signal: circuit vs hand vs engine =======================
static cd refTransfer(int kind, const Knobs &k, double f, const char *num, const char *den, double amp = 1e-5) {
    auto *p = fuzzref::build(kind, k); fuzzref::powerUp(p, 1 / FS); mna::Circuit &c = p->c;
    double w = 2 * M_PI * f, t = 0; long warm = (long)(FS * 0.4), meas = (long)(FS * std::ceil(0.05 * f) / f);
    LockIn a, b;
    for (long i = 0; i < warm + meas; i++) {
        t += 1 / FS; p->in->Vv = amp * std::sin(w * t); c.step();
        if (i >= warm) { a.add(den[0] ? c.V(den) : p->in->Vv, w * t); b.add(c.V(num), w * t); }
    }
    fuzzref::destroy(p); return b.val() / a.val();
}
static void setAll(Engine &e, int kind, const Knobs &k) {
    e.set(kTransistors, kind); e.set(kFuzz, k.fuzz * 100); e.set(kVolume, k.volume * 100); e.set(kGuitarVolume, k.guitar * 100);
    e.set(kBias, k.bias * 100); e.set(kTemperature, k.tempC); e.set(kGuitarTone, k.tone * 100);
    float none = 0; e.process(&none, nullptr, 0);   // let it redesign
}
// one tone through the engine at 48 kHz: fundamental and THD (harmonics 2..9) of the output
struct Tone { double inFund, outFund, thd; };
static Tone engTone(int kind, const Knobs &k, double amp, double f, bool ignoreLoad = false) {
    const double R = 48000; Engine e; e.ignoreLoad = ignoreLoad; e.prepare(R, 208); setAll(e, kind, k);
    double w = 2 * M_PI * f, t = 0; long warm = (long)(R * 0.3), meas = (long)(R * std::round(0.2 * f) / f); int lat = e.latency();
    LockIn h[10];
    for (long i = 0; i < warm + meas; i++) {
        t += 1 / R; double y = e.processV(amp * std::sin(w * t)), tt = t - lat / R;
        if (i >= warm) for (int n = 1; n < 10; n++) h[n].add(y, n * w * tt);
    }
    double hs = 0; for (int n = 2; n < 10; n++) hs += std::norm(h[n].val());
    return {0, std::abs(h[1].val()), std::sqrt(hs) / std::abs(h[1].val())};
}
static void testSmallSignal() {
    printf("\n== small signal (10 uV of emf): circuit vs hand nodal model vs the light engine ==\n");
    for (int kind : {Germanium, Silicon}) for (double fz : {1.0, 0.0}) for (double f : {100.0, 1000.0, 5000.0}) {
        Knobs k; k.fuzz = fz; k.volume = 1.0;
        cd sim = refTransfer(kind, k, f, "VO", ""), hand = handAC(kind, k, f, 0)[nVO];
        double eng = engTone(kind, k, 1e-5, f).outFund / 1e-5;
        char l[110]; snprintf(l, 110, "%s Fuzz %3.0f%% %4.0f Hz: circuit |out/emf| (%.1f dB) vs hand", kindName(kind), fz * 100, f, dB(std::abs(sim)));
        check(l, std::abs(sim), std::abs(hand), 0.02);
        snprintf(l, 110, "%s Fuzz %3.0f%% %4.0f Hz: ENGINE vs hand, dB difference", kindName(kind), fz * 100, f);
        inside(l, dB(eng) - dB(std::abs(hand)), -0.3, 0.3);
    }
    {   // control: the engine with the pedal's input impedance taken off the guitar
        Knobs k; k.fuzz = 0; k.volume = 1.0; double hand = std::abs(handAC(Germanium, k, 1000, 0)[nVO]);
        double eng = engTone(Germanium, k, 1e-5, 1000, true).outFund / 1e-5;
        control("engine without the pedal's load on the guitar vs hand (Fuzz 0, 1 kHz)", inside("  ... dB difference", dB(eng) - dB(hand), -0.3, 0.3, false));
    }
    {   // Keen: "the gain can vary from a low of about 8" -- the second stage at Fuzz 0
        Knobs k; k.fuzz = 0;
        double g = std::abs(refTransfer(Germanium, k, 1000, "C2", "C1"));
        inside("Ge second stage gain |Vc2/Vc1| at Fuzz 0, 1 kHz (Keen: \"a low of about 8\")", g, 6.4, 9.6);
        check("  ... and the hand model agrees", g, std::abs(handAC(Germanium, k, 1000, 0)[nC2] / handAC(Germanium, k, 1000, 0)[nC1]), 0.02);
    }
    for (int kind : {Germanium, Silicon}) for (double fz : {1.0, 0.0}) {
        Knobs k; k.fuzz = fz; auto v = handAC(kind, k, 1000, 1);
        cd iin = (1.0 - v[nB1]) * cd(0, 2 * M_PI * 1000 * kCin); double zHand = std::abs(v[nB1] / iin);
        double zEng = design(kind, k).zinAt(1000);
        char l[110]; snprintf(l, 110, "%s input impedance at 1 kHz, Fuzz %3.0f%% (Keen: \"very low\")", kindName(kind), fz * 100);
        inside(l, zEng, 100, 25e3);
        check("  ... the engine's first-order fit vs the hand model", zEng, zHand, 0.01);
    }
}

// ======================= 3. the guitar: closed form vs digital vs circuit =======================
static double guitarCircuit(double vol, double tone, double f) {   // |J / emf| into 1 Mohm on the solver
    const double GF = 8 * FS;   // the solver is trapezoidal: run it fine enough that its own warping is gone at 8 kHz
    auto *q = fuzzref::buildGuitar(vol, tone, 1e6); mna::Circuit &c = q->c; c.be = false; c.dt = 1 / GF;
    double w = 2 * M_PI * f, t = 0; long warm = (long)(GF * 0.1), meas = (long)(GF * std::ceil(0.05 * f) / f); LockIn a;
    for (long i = 0; i < warm + meas; i++) { t += 1 / GF; q->in->Vv = std::sin(w * t); c.step(); if (i >= warm) a.add(c.x[q->out], w * t); }
    fuzzref::destroy(q); return std::abs(a.val());
}
static double guitarDigital(guitar::Pickup &p, double rate, double f) {
    p.reset(); double w = 2 * M_PI * f; long warm = (long)(rate * 0.1), meas = (long)(rate * std::ceil(0.05 * f) / f); LockIn a;
    for (long i = 0; i < warm + meas; i++) { double y = p.process(std::sin(w * i / rate)); if (i >= warm) a.add(y, w * i / rate); }
    return std::abs(a.val());
}
static void testGuitar() {
    printf("\n== the guitar (guitar.hpp): closed form vs the circuit solver vs the digital filter, into 1 Mohm ==\n");
    const double rate = 88200; double worstA = 0, worstD = 0;
    struct KT { double vol, tone; } kt[] = {{1, 1}, {0.6, 1}, {1, 0.3}, {0.4, 0.5}};
    for (auto s : kt) {
        guitar::Pickup p; p.prepare(rate); p.set(s.vol, s.tone); p.setLoad({1e6, 0}); auto an = p.analog();
        printf("  volume %3.0f%% tone %3.0f%%:", s.vol * 100, s.tone * 100);
        for (double f : {100.0, 1000.0, 3000.0, 5000.0, 8000.0}) {
            double a = std::abs(guitar::response(an, f)), c = guitarCircuit(s.vol, s.tone, f), d = guitarDigital(p, rate, f);
            printf("  %4.0f Hz %+.2f dB", f, dB(a));
            worstA = std::max(worstA, std::fabs(dB(a) - dB(c))); worstD = std::max(worstD, std::fabs(dB(d) - dB(a)));
        }
        printf("\n");
    }
    inside("closed form vs circuit solver, worst dB over 20 points", worstA, 0, 0.1);
    inside("digital filter (88.2 kHz) vs closed form, worst dB over 20 points", worstD, 0, 0.5);
    {   // control: a guitar with half the coil against the same circuit
        guitar::Parts bad = guitar::kStrat; bad.L = 1.25; double w = 0;
        for (double f : {1000.0, 3000.0, 5000.0}) w = std::max(w, std::fabs(dB(std::abs(guitar::response(guitar::transfer(bad, 1, 1, {1e6, 0}), f))) - dB(guitarCircuit(1, 1, f))));
        control("a 1.25 H pickup against the 2.5 H circuit", inside("  ... worst dB", w, 0, 0.1, false));
    }
}

// ======================= 4. rolling the guitar back: circuit vs engine =======================
static Tone refTone(int kind, const Knobs &k, bool buffered, double amp, double f) {
    auto *p = fuzzref::build(kind, k, buffered); fuzzref::powerUp(p, 1 / FS); mna::Circuit &c = p->c;
    double w = 2 * M_PI * f, t = 0, g = buffered ? audioTaper(k.guitar) : 1.0;
    long warm = (long)(FS * 0.3), meas = (long)(FS * std::round(0.2 * f) / f);
    LockIn in1, h[10];
    for (long i = 0; i < warm + meas; i++) {
        t += 1 / FS; p->in->Vv = g * amp * std::sin(w * t); c.step();
        if (i >= warm) { in1.add(c.V("IN"), w * t); for (int n = 1; n < 10; n++) h[n].add(p->vout(), n * w * t); }
    }
    fuzzref::destroy(p);
    double hs = 0; for (int n = 2; n < 10; n++) hs += std::norm(h[n].val());
    return {std::abs(in1.val()), std::abs(h[1].val()), std::sqrt(hs) / std::abs(h[1].val())};
}
// the clean-up checks on a set of tones (guitar 100, 80, 60, 50, 40) and a hard pick at 60
static bool cleanUpChecks(const char *who, const Tone *t, const Tone &hard, bool count) {
    char l[120]; bool ok = true;
    snprintf(l, 120, "%s fuzzy at guitar 100%% (THD)", who); ok &= inside(l, t[0].thd, 0.3, 10, count);
    snprintf(l, 120, "%s guitar 60%%: THD under a third of guitar 100%% (cleans up)", who); ok &= inside(l, t[2].thd / t[0].thd, 0, 1.0 / 3, count);
    snprintf(l, 120, "%s guitar 60%%: a hard pick has 3x the THD of a medium one (touch)", who); ok &= inside(l, hard.thd / t[2].thd, 3, 1e9, count);
    return ok;
}
static void testCleanUp() {
    printf("\n== rolling the guitar's volume back (30 mV of emf at 196 Hz; a hard pick 240 mV; Fuzz 100%%) ==\n");
    const double amp = 0.03, f = 196; const double gv[5] = {1.0, 0.8, 0.6, 0.5, 0.4};
    for (int kind : {Germanium, Silicon}) {
        Tone r[5], e[5]; Knobs k;
        for (int i = 0; i < 5; i++) { k.guitar = gv[i]; r[i] = refTone(kind, k, false, amp, f); e[i] = engTone(kind, k, amp, f);
            printf("  %s guitar %3.0f%%: circuit out %.4f V THD %5.1f%%  |  engine out %.4f V THD %5.1f%%\n", kindName(kind), gv[i] * 100,
                   r[i].outFund, 100 * r[i].thd, e[i].outFund, 100 * e[i].thd); }
        k.guitar = 0.6; Tone rh = refTone(kind, k, false, 8 * amp, f), eh = engTone(kind, k, 8 * amp, f);
        printf("  %s guitar  60%%, hard pick: circuit THD %.1f%%  |  engine THD %.1f%%\n", kindName(kind), 100 * rh.thd, 100 * eh.thd);
        char l[120];
        double extra = dB(r[0].inFund / r[2].inFund) + dB(audioTaper(0.6));
        snprintf(l, 120, "%s circuit, guitar 60%%: the pedal's low input impedance drops it past the pot alone (dB)", kindName(kind));
        inside(l, extra, 6, 60);
        snprintf(l, 120, "%s circuit", kindName(kind)); cleanUpChecks(l, r, rh, true);
        snprintf(l, 120, "%s ENGINE", kindName(kind)); cleanUpChecks(l, e, eh, true);
        double wl = 0, wt = 0;
        for (int i = 0; i < 5; i++) { wl = std::max(wl, std::fabs(dB(e[i].outFund / r[i].outFund))); wt = std::max(wt, std::fabs(e[i].thd - r[i].thd)); }
        snprintf(l, 120, "%s engine vs circuit: worst output level difference (dB)", kindName(kind)); inside(l, wl, 0, 1.0);
        snprintf(l, 120, "%s engine vs circuit: worst THD difference (percentage points)", kindName(kind)); inside(l, 100 * wt, 0, 15);
    }
    {
        printf("  control: the engine with the guitar NOT loaded by the pedal (as if a buffer sat between them)\n");
        Tone e[5]; Knobs k; for (int i = 0; i < 5; i++) { k.guitar = gv[i]; e[i] = engTone(Germanium, k, amp, f, true); }
        k.guitar = 0.6; Tone eh = engTone(Germanium, k, 8 * amp, f, true);
        printf("  Ge unloaded: THD at guitar 100 / 60: %.1f%% / %.1f%%\n", 100 * e[0].thd, 100 * e[2].thd);
        control("engine without the loading against the clean-up checks", cleanUpChecks("Ge ENGINE unloaded", e, eh, false));
    }
}

// ======================= 5. music-like input: plucks, engine vs circuit; speed =======================
static std::vector<float> plucks(int rate, double secs, double peak) {   // decaying plucked notes, emf volts
    std::vector<float> x((size_t)(rate * secs), 0.f); double notes[] = {82.41, 110, 146.83, 196, 246.94, 329.63, 196, 98};
    for (int n = 0; n < 8; n++) {
        size_t s0 = (size_t)(n * secs / 8 * rate);
        for (size_t i = s0; i < x.size(); i++) { double t = (i - s0) / (double)rate, v = 0;
            for (int hm = 1; hm <= 12; hm++) v += std::sin(2 * M_PI * notes[n] * hm * t) / hm * std::exp(-t * (2 + 0.6 * hm));
            x[i] += (float)(0.6 * peak * v); }
    }
    double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v)); for (auto &v : x) v = (float)(v * peak / pk);
    return x;
}
static std::vector<double> bands(const std::vector<float> &x, int rate) {   // third-octave energies, 25 Hz .. 16 kHz
    std::vector<double> e;
    for (double fc = 25; fc < 16500; fc *= std::pow(2.0, 1.0 / 3)) {
        double w = 2 * M_PI * fc / rate, al = std::sin(w) / (2 * 4.32), a0 = 1 + al, b0 = al / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - al) / a0;
        double z1 = 0, z2 = 0, s = 0;
        for (float v : x) { double y = b0 * v + z1; z1 = -a1 * y + z2; z2 = -b0 * v - a2 * y; s += y * y; }
        e.push_back(s);
    }
    return e;
}
static double worstBand(const std::vector<float> &a, const std::vector<float> &b, int rate, double floor, double &at) {
    auto A = bands(a, rate), B = bands(b, rate); double tot = 0; for (double v : A) tot += v;
    double worst = 0, fc = 25; at = 0;
    for (size_t i = 0; i < A.size(); i++, fc *= std::pow(2.0, 1.0 / 3)) {
        if (A[i] < tot * floor) continue;
        double d = 10 * std::log10(B[i] / A[i]); if (!std::isfinite(d)) d = 999;
        if (std::fabs(d) > std::fabs(worst)) { worst = d; at = fc; }
    }
    return worst;
}
static std::vector<float> refRender(const std::vector<float> &x, int rate, int kind, const Knobs &k) {
    audio::Oversampler O(4); auto up = O.up(x);
    auto *p = fuzzref::build(kind, k); fuzzref::powerUp(p, 1.0 / (rate * 4)); p->c.tol = 1e-5;
    std::vector<double> y(up.size());
    for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i]; p->c.step(); y[i] = p->vout(); }
    fuzzref::destroy(p);
    return O.down(y);
}
static std::vector<float> engRender(const std::vector<float> &x, int rate, int kind, const Knobs &k) {
    Engine e; e.prepare(rate, 208); setAll(e, kind, k);
    std::vector<float> y(x); e.process(y.data(), y.data(), (int)y.size());
    return std::vector<float>(y.begin() + e.latency(), y.end());
}
static void testMusic() {
    printf("\n== plucked notes, engine vs circuit (4x oversampled), worst third-octave band 25 Hz - 16 kHz ==\n");
    const int rate = 44100;
    for (int kind : {Germanium, Silicon}) for (double peak : {0.25, 0.05}) for (double g : {1.0, 0.6}) {
        Knobs k; k.guitar = g; auto x = plucks(rate, 4.0, peak);
        auto a = refRender(x, rate, kind, k), b = engRender(x, rate, kind, k); a.resize(b.size());
        double at, w = worstBand(a, b, rate, 1e-4, at);
        char l[120]; snprintf(l, 120, "%s pick %.2f V, guitar %3.0f%%: worst band (dB, at %.0f Hz)", kindName(kind), peak, g * 100, at);
        inside(l, std::fabs(w), 0, kind == Germanium ? 3.5 : 6.0);
    }
    {   // control: the engine at the wrong Fuzz setting against the circuit at Fuzz 100
        Knobs k; auto x = plucks(rate, 4.0, 0.05); auto a = refRender(x, rate, Germanium, k);
        Knobs w0 = k; w0.fuzz = 0.5; auto b = engRender(x, rate, Germanium, w0); a.resize(b.size());
        double at, w = worstBand(a, b, rate, 1e-4, at);
        control("engine at Fuzz 50 against the circuit at Fuzz 100", inside("  ... worst band (dB)", std::fabs(w), 0, 3.5, false));
    }

    printf("\n== the plugin path: speed (FL's 208-sample buffers sliced 2..208), knob moves, switching ==\n");
    for (int r : {44100, 48000}) {
        auto xr = plucks(r, 4.0, 0.25); Engine e; e.prepare(r, 208);
        std::mt19937 rng(7); std::uniform_int_distribution<int> blk(2, 208);
        double worst = 0, sum = 0; size_t i = 0; std::vector<float> y(xr); bool finite = true; int sw = 0;
        while (i < y.size()) {
            int n = std::min<int>(blk(rng), (int)(y.size() - i));
            if (++sw % 300 == 0) e.set(kGuitarVolume, (sw / 300) % 2 ? 60 : 100);
            auto t0 = std::chrono::steady_clock::now(); e.process(y.data() + i, y.data() + i, n);
            double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            sum += s; worst = std::max(worst, s / (n / (double)r)); i += n;
        }
        for (float v : y) if (!std::isfinite(v)) finite = false;
        double load = sum / (y.size() / (double)r);
        printf("  %d Hz (%dx around the clipping): %.2f%% of one core on average, worst single call %.0f%% of its own duration\n", r, e.oversample(), 100 * load, 100 * worst);
        char l[100]; snprintf(l, 100, "%d Hz: at most 1%% of one core (the suite's pedal budget)", r); inside(l, load, 0, 0.01);
        inside("output finite", finite ? 1 : 0, 1, 1);
    }
    {   // automation: a knob moving on EVERY call (each move redesigns from the circuit numbers)
        const int r = 48000; auto xr = plucks(r, 2.0, 0.25); Engine e; e.prepare(r, 208);
        double sum = 0; std::vector<float> y(xr); int calls = 0;
        for (size_t i = 0; i < y.size(); i += 64, calls++) {
            int n = (int)std::min<size_t>(64, y.size() - i); e.set(kFuzz, 50 + 50 * std::sin(calls * 0.01));
            auto t0 = std::chrono::steady_clock::now(); e.process(y.data() + i, y.data() + i, n);
            sum += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        }
        double load = sum / (y.size() / (double)r), per = sum / calls;
        printf("  Fuzz automated on every 64-sample call at 48 kHz: %.2f%% of one core (%.1f us per call incl. the redesign)\n", 100 * load, 1e6 * per);
        inside("automated knob: under 2% of one core (redesigns at most every 256 samples)", load, 0, 0.02);
    }
    {   // switching transistors in FL: the switch makes sound at once
        auto x = plucks(44100, 1.0, 0.25); Engine e; e.prepare(44100, 208); std::vector<float> y(x);
        e.process(y.data(), y.data(), 22050); e.set(kTransistors, Silicon); e.process(y.data() + 22050, y.data() + 22050, 22050);
        double pa = 0, pb = 0; for (int i = 11025; i < 22050; i++) pa = std::max(pa, (double)std::fabs(y[i])); for (int i = 33075; i < 44100; i++) pb = std::max(pb, (double)std::fabs(y[i]));
        printf("  switch Ge -> Si mid-note: peak %.3f before, %.3f after\n", pa, pb);
        inside("silicon makes sound right after the switch", pb, 0.01, 5);
    }
}

static void writeRenders() {
    std::string dir = "renders/fuzzface"; system(("mkdir -p " + dir).c_str());
    const int rate = 44100; auto x = plucks(rate, 4.0, 0.25);
    audio::writeWav(dir + "/input-plucks.wav", x, rate);
    for (int kind : {Germanium, Silicon}) for (double g : {1.0, 0.6}) {
        Engine e; e.prepare(rate, 208); e.set(kTransistors, kind); e.set(kGuitarVolume, g * 100); e.set(kVolume, 100);
        std::vector<float> y(x); e.process(y.data(), y.data(), (int)y.size());
        double pk = 0; for (float v : y) pk = std::max(pk, (double)std::fabs(v));
        char nm[120]; snprintf(nm, 120, "%s/%s-guitar%02d-volume100.wav", dir.c_str(), kind == Germanium ? "germanium" : "silicon", (int)(g * 100));
        audio::writeWav(nm, y, rate); printf("  wrote %s (peak %.3f V)\n", nm, pk);
    }
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "test") {
        auto t0 = std::chrono::steady_clock::now();
        testDC(); testSmallSignal(); testGuitar(); testCleanUp(); testMusic();
        printf("\n== renders (files only, nobody has listened) ==\n"); writeRenders();
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails ? 1 : 0;
    }
    if (mode == "render" && argc >= 4) {
        std::map<std::string, double> kv{{"type", 0}, {"fuzz", 100}, {"volume", 85}, {"guitar", 100}, {"tone", 100}, {"bias", 50}, {"temp", 25}, {"inpeak", 0.25}};
        for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto e = a.find('='); kv[a.substr(0, e)] = atof(a.c_str() + e + 1); }
        auto w = audio::readWav(argv[2]); double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        for (auto &v : w.mono) v = (float)(v * kv["inpeak"] / pk);
        Engine e; e.prepare(w.rate, 208);
        e.set(kTransistors, kv["type"]); e.set(kFuzz, kv["fuzz"]); e.set(kVolume, kv["volume"]); e.set(kGuitarVolume, kv["guitar"]);
        e.set(kGuitarTone, kv["tone"]); e.set(kBias, kv["bias"]); e.set(kTemperature, kv["temp"]);
        e.process(w.mono.data(), w.mono.data(), (int)w.mono.size());
        audio::writeWav(argv[3], w.mono, w.rate); printf("rendered %s (files only, nothing is played)\n", argv[3]);
        return 0;
    }
    fprintf(stderr, "usage: fuzzfacetest test | render in.wav out.wav [type= fuzz= volume= guitar= tone= bias= temp= inpeak=]\n");
    return 2;
}
