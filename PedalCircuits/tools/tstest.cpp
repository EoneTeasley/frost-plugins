// tssim: the Tube Screamer, TS808 / TS9 / TS10. Checks the CIRCUIT (src/tubescreamer_circuit.hpp, offline reference)
// against answers worked out by hand from the schematics, then grades the plugin's LIGHT ENGINE (src/tubescreamer.hpp)
// against the circuit, and renders audio (files only, nothing is played).
//   clang++ -std=c++17 -O3 -march=native -o tssim tools/tstest.cpp
//   ./tssim test
//   ./tssim render | render-circuit in.wav out.wav [drive tone level] [inVoltsAt0dBFS] [model 0=TS808 1=TS9 2=TS10]
#include "../src/tubescreamer_circuit.hpp"
#include "testkit.hpp"
#include <complex>
#include <chrono>
#include <random>
#include <functional>
#include <fstream>
#include <sstream>
#include <libproc.h>
#include <unistd.h>

using namespace tubescreamer;
using cd = std::complex<double>;

static int fails = 0, controls = 0;
static bool near(double got, double want, double tolRel) { return std::fabs(got - want) / std::max(1e-12, std::fabs(want)) <= tolRel; }
static void check(const char *what, double got, double want, double tolRel) {
    double err = std::fabs(got - want) / std::max(1e-12, std::fabs(want));
    bool ok = err <= tolRel; if (!ok) fails++;
    printf("  %-66s got %11.5g  want %11.5g  (%5.2f%%) %s\n", what, got, want, 100 * err, ok ? "ok" : "FAIL");
}
// a control: the same comparison with the WRONG answer must fail, or the check above it proves nothing
static void control(const char *what, double got, double wrongWant, double tolRel) {
    bool failed = !near(got, wrongWant, tolRel);
    if (!failed) fails++; else controls++;
    printf("  control: %-57s got %11.5g  wrong %9.5g  -> %s\n", what, got, wrongWant, failed ? "rejected (good)" : "ACCEPTED -- the check cannot fail FAIL");
}
using testkit::LockIn;                                   // the pedal tests' one lock-in (tools/testkit.hpp)

// small-signal response node/node at f (input sine of amp volts), each node less its settled DC (a 4.5 V DC point is
// 40,000 times a 0.1 mV signal: a lock-in over a few cycles does not reject that well enough on its own)
// ref: the node both are measured against -- "VR" for stages that return to the 4.5 V rail (it ripples through its
// 47 uF at low frequencies), "0" for stages that return to ground (Q2 into the output network)
static cd measure(Pedal *p, double fs, double f, double amp, const char *num, const char *den, double warmS = 0.12, const char *ref = "VR") {
    Circuit &k = p->c; double w = 2 * M_PI * f, t = 0;
    auto rel = [&](const char *n) { return k.V(n) - k.V(ref); };
    const double dcN = rel(num), dcD = rel(den);
    long warm = (long)(fs * warmS), meas = (long)(fs * std::ceil(0.05 * f) / f);
    LockIn a, b;
    for (long i = 0; i < warm + meas; i++) {
        t += 1 / fs; p->in->Vv = amp * std::sin(w * t); k.step();
        if (i >= warm) { a.add(rel(den) - dcD, w * t); b.add(rel(num) - dcN, w * t); }
    }
    return b.val() / a.val();
}
static const char *mname(int m) { return kModels[m]; }

static void dcChecks(int m, double fs) {
    auto *p = build((Model)m, 0.5, 0.5, 0.5); Circuit &c = p->c; powerUp(c, 1 / fs);
    printf("  DC: Vr %.3f  Q1 base %.3f emitter %.3f  IC1a + %.3f out %.3f  IC1b out %.3f  Q2 base %.3f emitter %.3f  OUT %.4f  (%d unknowns)\n",
           c.V("VR"), c.V("B1"), c.V("E1"), c.V("P1"), c.V("O1"), c.V("O2"), c.V("B2"), c.V("E2"), c.V("OUT"), c.N());
    check("Vr = half of 9 V", c.V("VR"), 4.5, 0.01);
    if (m != TS10) {
        // GGG's voltage chart for the ITS8 (built with 2N4401s): base about 3.0 V, emitter about 2.5 V; IC pins 4.5 V
        check("Q1 base vs GGG chart (about 3.0 V)", c.V("B1"), 3.0, 0.10);
        check("Q1 emitter vs GGG chart (about 2.5 V)", c.V("E1"), 2.5, 0.10);
        check("IC1b output sits at Vr", c.V("O2"), c.V("VR"), 0.005);
    } else {
        // the trace: 510k from an 8.2k / 22k divider. Thevenin Vbb = 9 * 22/30.2, Rbb = 510k + 8.2k||22k; with the
        // emitter at Ve over 10k and beta 100, the base must sit at Vbb - Rbb * Ve/10k/101
        double vbb = 9 * 22 / 30.2, rbb = 510e3 + 1 / (1 / 8.2e3 + 1 / 22e3);
        check("TS10 Q1 base = divider Vbb - Rbb * Ib (8.2k/22k, 510k)", c.V("B1"), vbb - rbb * c.V("E1") / 10e3 / 101, 0.005);
        check("TS10 divider node 9 * 22/30.2 V (less the base current)", c.V("BB"), vbb - (8.2e3 * 22e3 / 30.2e3) * c.V("E1") / 10e3 / 101, 0.005);
        printf("  (Keen: the TS10's input-buffer bias is higher -- base %.2f V here, about 3.0 V on the 808/9)\n", c.V("B1"));
        if (!(c.V("B1") > 4.0)) { printf("  TS10 input buffer is not biased higher FAIL\n"); fails++; }
        // tone stage's 10k to +9 V: node T = Vr + (9 - Vr) * 1k/11k, and IC1b follows it (no DC across the tone pot)
        check("TS10 IC1b output: Vr + 4.5 V * 1k/(1k + 10k) (R16 to +9 V)", c.V("O2"), 4.5 + 4.5 * 1e3 / 11e3, 0.005);
        control("TS10 IC1b output vs the 808/9's Vr", c.V("O2"), c.V("VR"), 0.005);
    }
    check("Q2 base vs its 510k from Vr less base current (about 3.0 V)", c.V("B2"), 3.0, 0.10);
    check("IC1a output sits at Vr (C3 blocks DC gain)", c.V("O1"), c.V("VR"), 0.005);
    if (std::fabs(c.V("OUT")) > 1e-3) { printf("  DC on the output jack FAIL\n"); fails++; }
    delete p;
}

static void clippingAmp(int m, double fs) {
    // clipping amp gain, small signal (diodes barely on), vs 1 + Zf/Zg with the op-amp's own finite gain
    for (double dr : {0.0, 0.5, 1.0}) for (double f : {100.0, 720.0, 3000.0}) {
        auto *p = build((Model)m, dr, 0.5, 0.5); Circuit &c = p->c; powerUp(c, 1 / fs);
        cd H = measure(p, fs, f, 1e-4, "O1", "P1");
        double rd = std::max(1.0, 500e3 * part::logTaper(dr)), gd = 2 * parts::k1N914.Is / (parts::k1N914.n * parts::kVT);   // both diodes' slope at 0 V
        cd s(0, 2 * M_PI * f), Zf = 1.0 / (1.0 / (51e3 + rd) + s * 51e-12 + gd), Zg = 4.7e3 + 1.0 / (s * 0.047e-6);
        cd Hi = 1.0 + Zf / Zg, A = parts::kJRC4558D.A0 / (1.0 + s / (2 * M_PI * parts::kJRC4558D.gbw / parts::kJRC4558D.A0)), Hc = Hi / (1.0 + Hi / A);
        char l[96]; snprintf(l, 96, "%s clipping amp gain, drive %.1f, %4.0f Hz", mname(m), dr, f);
        check(l, std::abs(H), std::abs(Hc), 0.01);
        delete p;
    }
    // the diodes hold the clipping amp's swing near one diode drop
    auto *p = build((Model)m, 1.0, 0.5, 0.5); Circuit &c = p->c; powerUp(c, 1 / fs);
    double hi = -9, lo = 9, t = 0;
    for (long i = 0; i < (long)(fs * 0.3); i++) { t += 1 / fs; p->in->Vv = 0.3 * std::sin(2 * M_PI * 196 * t); c.step();
        if (t > 0.1) { hi = std::max(hi, c.V("O1") - c.V("VR")); lo = std::min(lo, c.V("O1") - c.V("VR")); } }
    printf("  %s: 0.3 V at 196 Hz, drive max: IC1a output swings %.3f .. %.3f V around Vr  (unconverged steps %ld)\n", mname(m), lo, hi, c.failures);
    if (!(hi > 0.4 && hi < 0.8 && lo < -0.4 && lo > -0.8)) { printf("  clipping is not about one diode drop FAIL\n"); fails++; }
    if (c.failures) fails++;
    delete p;
}

static void toneStage(int m, double fs, std::initializer_list<double> tones) {
    // tone stage, IC1a output -> IC1b output, vs nodal analysis with an ideal op-amp (R16's far end is AC ground on
    // every model, Vr or +9 V)
    for (double tn : tones) for (double f : {200.0, 1000.0, 4000.0}) {
        auto *p = build((Model)m, 0.0, tn, 0.5); Circuit &c = p->c; powerUp(c, 1 / fs);
        cd H = measure(p, fs, f, 1e-4, "O2", "O1");
        double t = std::min(0.999, std::max(0.001, tn)), Ra = 20e3 * t, Rb = 20e3 * (1 - t);
        cd s(0, 2 * M_PI * f), yQ = 1.0 / (1.0 / (s * 0.22e-6) + 220.0);          // C9 + R11 branch from the wiper
        // node T (= M by the virtual short): (T - O1)/1k + T*sC5 + T/10k + (T - W)/Ra = 0 ;
        // wiper W: (W - T)/Ra + (W - T)/Rb + W*yQ = 0  ->  W = T (1/Ra + 1/Rb) / (1/Ra + 1/Rb + yQ)
        cd kW = (1 / Ra + 1 / Rb) / (1 / Ra + 1 / Rb + yQ);
        cd T = (1.0 / 1e3) / (1.0 / 1e3 + s * 0.22e-6 + 1.0 / 10e3 + (1.0 - kW) / Ra);
        cd O2 = T + 1e3 * (T - T * kW) / Rb;                                       // M node: (M - W)/Rb = (O2 - M)/1k
        char l[96]; snprintf(l, 96, "%s tone stage gain, tone %.1f, %4.0f Hz", mname(m), tn, f);
        check(l, std::abs(H), std::abs(O2), 0.02);
        delete p;
    }
}

static void levelPath(int m, double fs) {
    // level full up, small signal 1 kHz, IC1b out -> jack: the 1k + pot divider, Q2 follower, R15 into R13||1M
    auto *p = build((Model)m, 0.0, 0.5, 1.0); Circuit &c = p->c; powerUp(c, 1 / fs);
    cd H = measure(p, fs, 1000, 1e-4, "OUT", "O2");
    Values v = values((Model)m);
    double pot = 100e3 * 0.999, rl = 1 / (1 / v.r13 + 1 / 1e6);
    double want = pot / (pot + 1e3) * rl / (rl + v.r15) * 0.99;                    // follower about 0.99
    char l[96]; snprintf(l, 96, "%s level full up, IC1b out -> jack at 1 kHz", mname(m));
    check(l, std::abs(H), want, 0.02);
    delete p;
}

// The output stage the TS9 changed: Q2's emitter -> R15 -> 10 uF -> R13 || amp 1M. Measured from the emitter, it is
// passive and exact: H = Zl / (Zl + R15 + 1/sC), Zl = R13 || 1M.
static cd outStageMath(Model m, double f) {
    Values v = values(m); cd s(0, 2 * M_PI * f); double zl = 1 / (1 / v.r13 + 1 / 1e6);
    return zl / (zl + v.r15 + 1.0 / (s * 10e-6));
}
static void outputStage(int m, double fs) {
    for (double f : {2.0, 1000.0}) {
        auto *p = build((Model)m, 0.0, 0.5, 1.0); Circuit &c = p->c; powerUp(c, 1 / fs);
        cd H = measure(p, fs, f, f < 10 ? 0.02 : 1e-4, "OUT", "E2", f < 10 ? 7.0 : 0.12, "0");   // 20 mV at 2 Hz: the input high-passes leave µV otherwise
        char l[96]; snprintf(l, 96, "%s output stage E2 -> jack, R15 %.0f / R13 %.0fk, %4.0f Hz", mname(m), values((Model)m).r15,
                             values((Model)m).r13 / 1e3, f);
        check(l, std::abs(H), std::abs(outStageMath((Model)m, f)), f < 10 ? 0.003 : 0.0003);
        Model other = m == TS808 ? TS9 : TS808;
        snprintf(l, 96, "%s output stage at %.0f Hz vs %s's resistors", mname(m), f, mname(other));
        control(l, std::abs(H), std::abs(outStageMath(other, f)), f < 10 ? 0.003 : 0.0003);
        delete p;
    }
}

// TS10: R4 220 ohm between C2 and pin 3. From Q1's emitter: E1 -> 1 uF -> (220) -> pin 3 with 10k to Vr, so
// H = 10k / (10k + R4 + 1/sC) -- and pin 3 / the cap's far side is exactly 10k / (10k + 220)
static void ts10Input(double fs) {
    for (int m : {TS9, TS10}) {
        auto *p = build((Model)m, 0.0, 0.5, 0.5); Circuit &c = p->c; powerUp(c, 1 / fs);
        double r4 = values((Model)m).r4;
        cd H = measure(p, fs, 20, 1e-4, "P1", "E1", 0.3);
        cd s(0, 2 * M_PI * 20.0);
        char l[96]; snprintf(l, 96, "%s coupling into IC1a + (C2 1 uF, R4 %.0f, R5 10k), E1 -> pin 3, 20 Hz", mname(m), r4);
        check(l, std::abs(H), std::abs(10e3 / (10e3 + r4 + 1.0 / (s * 1e-6))), 0.003);
        double wrongR4 = m == TS10 ? 0 : 220;
        snprintf(l, 96, "%s pin-3 coupling vs R4 = %.0f", mname(m), wrongR4);
        control(l, std::abs(H), std::abs(10e3 / (10e3 + wrongR4 + 1.0 / (s * 1e-6))), 0.003);
        if (m == TS10) {
            cd D = measure(p, fs, 1000, 1e-4, "P1", "P0");
            check("TS10 R4 divider: pin 3 / C2's far side = 10k/(10k + 220) at 1 kHz", std::abs(D), 10e3 / 10.22e3, 0.001);
            control("TS10 R4 divider vs no resistor (1.0)", std::abs(D), 1.0, 0.001);
        }
        delete p;
    }
}

// Level wiper -> output buffer coupling: TS808/TS9 C10 0.1 uF, TS10 C11 1 uF. Node B2 (ground-referenced phasors,
// the Vr rail's own ripple measured, not assumed): (B2 - VW) sC + (B2 - Vr)/510k + B2/Zin = 0, with the follower's
// Zin = rpi + (beta+1) * (R14 || (R15 + 1/sC + R13||1M)).
static std::vector<cd> phasors(Pedal *p, double fs, double f, double amp, std::vector<const char *> nodes, double warmS) {
    Circuit &k = p->c; double w = 2 * M_PI * f, t = 0;
    long warm = (long)(fs * warmS), meas = (long)(fs * std::ceil(0.05 * f) / f);
    std::vector<double> dc; for (auto *n : nodes) dc.push_back(k.V(n));
    std::vector<LockIn> li(nodes.size());
    for (long i = 0; i < warm + meas; i++) {
        t += 1 / fs; p->in->Vv = amp * std::sin(w * t); k.step();
        if (i >= warm) for (size_t j = 0; j < nodes.size(); j++) li[j].add(k.V(nodes[j]) - dc[j], w * t);
    }
    std::vector<cd> out; for (auto &l : li) out.push_back(l.val());
    return out;
}
static void levelCoupling(double fs) {
    const double f = 10;
    for (int m : {TS808, TS10}) {
        auto *p = build((Model)m, 0.0, 0.5, 1.0); Circuit &c = p->c; powerUp(c, 1 / fs);
        const double bf = parts::k2N4401.Bf; double ic = c.V("E2") / 10e3 * bf / (bf + 1), rpi = bf * parts::kVT / ic;
        Values v = values((Model)m); cd s(0, 2 * M_PI * f);
        cd ze = 1.0 / (1.0 / 10e3 + 1.0 / (v.r15 + 1.0 / (s * 10e-6) + 1 / (1 / v.r13 + 1 / 1e6)));
        cd zin = rpi + (bf + 1) * ze;
        auto ph = phasors(p, fs, f, 0.02, {"VW", "VR", "B2"}, 2.0);             // 20 mV: 10 Hz arrives here at µV from 0.1 mV
        auto want = [&](double cap) { cd y = s * cap; return std::abs((ph[0] * y + ph[1] / 510e3) / (y + 1.0 / 510e3 + 1.0 / zin) / ph[0]); };
        double got = std::abs(ph[2] / ph[0]);
        char l[96]; snprintf(l, 96, "%s Level -> output buffer coupling (%.1f uF) at %.0f Hz", mname(m), v.c10 * 1e6, f);
        check(l, got, want(v.c10), 0.01);
        snprintf(l, 96, "%s coupling vs the other model's cap", mname(m));
        control(l, got, want(m == TS10 ? 0.1e-6 : 1e-6), 0.01);
        delete p;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The plugin's light engine (src/tubescreamer.hpp), graded against the circuit above.

// a plucked-string-like test signal: decaying harmonics of E2 and A2, guitar volts (about 0.3 V peak)
static std::vector<double> pluck(int rate, double secs) {
    std::vector<double> x((size_t)(rate * secs));
    for (size_t i = 0; i < x.size(); i++) {
        double t = i / (double)rate, v = 0;
        for (int h = 1; h <= 8; h++) v += std::exp(-t * (1.5 + h)) / h * (std::sin(2 * M_PI * 82.41 * h * t) + 0.7 * std::sin(2 * M_PI * 110.0 * h * t + h));
        x[i] = 0.08 * v;
    }
    return x;
}

// the circuit, offline: volts in at the host rate -> 8x polyphase up -> circuit -> 8x down
static std::vector<double> circuitRender(const std::vector<double> &x, int rate, Model m, double dr, double tn, double lv, int os = 8, bool exact = false) {
    std::vector<float> xf(x.begin(), x.end());
    audio::Oversampler O(os); auto up = O.up(xf);
    auto *p = build(m, dr, tn, lv); Circuit &c = p->c; powerUp(c, 1.0 / (rate * os));
    if (exact) { c.oneIterOk = false; c.tol = 1e-11; }       // µV signals: never accept a predicted step unsolved
    std::vector<double> y(up.size());
    for (size_t i = 0; i < up.size(); i++) { p->in->Vv = up[i]; c.step(); y[i] = p->vout(); }
    if (c.failures) printf("  (circuit: %ld unconverged steps)\n", c.failures);
    delete p;
    auto d = O.down(y); return std::vector<double>(d.begin(), d.end());
}
static std::vector<double> engineRender(const std::vector<double> &x, int rate, Model m, double dr, double tn, double lv) {
    Engine e; e.prepare(rate, 208);
    e.set(kDrive, (float)(dr * 100)); e.set(kTone, (float)(tn * 100)); e.set(kLevel, (float)(lv * 100)); e.set(kModel, (float)m);
    std::vector<double> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = e.processV(x[i]);
    return y;
}
// amplitude (volts) of y at f over [from, from + n), lock-in; n should hold whole cycles
static double ampAt(const std::vector<double> &y, int rate, double f, size_t from, size_t n) {
    LockIn l; for (size_t i = from; i < from + n; i++) l.add(y[i], 2 * M_PI * f * i / rate);
    return std::abs(l.val());
}
static double db(double a) { return 20 * std::log10(std::max(1e-30, a)); }

// 1. the clipper: closed form against the two-diode equation solved by bisection
static void clipperChecks() {
    // Wright omega's error as the diode voltage it moves: dw = (w + ln w - x) w / (1 + w), dV = nVt dw
    const double nvt0 = parts::k1N914.n * parts::kVT;
    auto omegaVolts = [&](double scale) {
        double worst = 0;
        for (double x = -40; x <= 60; x += 0.0373) { double w = wrightOmega(x) * scale, r = w + std::log(w) - x; worst = std::max(worst, nvt0 * std::fabs(r * w / (1 + w))); }
        return worst;
    };
    double worstW = omegaVolts(1.0), ctlW = omegaVolts(1 + 1e-4);
    printf("  Wright omega: worst error as diode volts over x = -40..60: %.2g V (control, w off by 1e-4: %.2g V)\n", worstW, ctlW);
    if (!(worstW < 1e-7)) { printf("  Wright omega not accurate FAIL\n"); fails++; }
    if (ctlW >= 1e-7) controls++; else fails++;
    printf("  control: w off by one part in 10^4 -> %s\n", ctlW >= 1e-7 ? "rejected (good)" : "ACCEPTED FAIL");
    double worst = 0;
    for (double dr : {0.0, 0.5, 1.0}) {
        double rf = part::R7 + part::driveOhms(dr), nvt = parts::k1N914.n * parts::kVT, is = parts::k1N914.Is;
        DiodePair d; d.setRf(rf);
        for (double u = 1e-4; u < 20; u *= 1.15) {
            double lo = 0, hi = u;                              // u/Rf = V/Rf + 2 Is sinh(V/nVt)
            for (int it = 0; it < 200; it++) { double v = 0.5 * (lo + hi); (v / rf + 2 * is * std::sinh(v / nvt) > u / rf ? hi : lo) = v; }
            worst = std::max(worst, std::fabs(d(u) - 0.5 * (lo + hi)));
            worst = std::max(worst, std::fabs(d(-u) + 0.5 * (lo + hi)));
        }
    }
    printf("  diode pair closed form vs the exact two-diode equation: worst error %.3f mV (drive 0/50/100, 0.1 mV..20 V)\n", worst * 1e3);
    if (!(worst < 2e-3)) { printf("  diode pair off by more than 2 mV FAIL\n"); fails++; }
}

// 2. small-signal frequency response, IN -> OUT, engine vs circuit, ten tones at once (10 µV each, multiples of 50 Hz)
static const double kTones[] = {50, 100, 200, 400, 700, 1000, 2000, 3000, 5000, 8000};
static std::vector<double> response(bool circuit, Model m, double dr, double tn, double lv) {
    const int rate = 44100; const double warm = 0.6, win = 0.2, a = 1e-5;
    std::vector<double> x((size_t)(rate * (warm + win)));
    for (size_t i = 0; i < x.size(); i++) { double t = (double)i / rate, v = 0; for (double f : kTones) v += a * std::sin(2 * M_PI * f * t); x[i] = v; }
    auto y = circuit ? circuitRender(x, rate, m, dr, tn, lv, 8, true) : engineRender(x, rate, m, dr, tn, lv);
    std::vector<double> H; size_t from = (size_t)(rate * warm), n = (size_t)(rate * win);
    for (double f : kTones) H.push_back(db(ampAt(y, rate, f, from, n) / a));
    return H;
}
static double kResp1k[3][2];   // [model][circuit, engine] dB at 1 kHz, drive 0 tone 50 level 100
static void responseChecks() {
    struct K { double dr, tn, lv; } ks[] = {{0, 0.5, 1}, {0.5, 0.5, 0.75}, {1, 0.5, 0.75}, {0.5, 0, 0.75}, {0.5, 1, 0.75}, {0.5, 0.5, 0.3}};
    for (int m = 0; m < 3; m++) for (auto k : ks) {
        auto hc = response(true, (Model)m, k.dr, k.tn, k.lv), he = response(false, (Model)m, k.dr, k.tn, k.lv);
        double worst = 0; int wf = 0;
        for (size_t i = 0; i < hc.size(); i++) if (std::fabs(he[i] - hc[i]) > worst) { worst = std::fabs(he[i] - hc[i]); wf = (int)kTones[i]; }
        printf("  %-5s drive %3.0f tone %3.0f level %3.0f: circuit 100 Hz %6.2f  1k %6.2f  5k %6.2f dB; engine worst off %.3f dB (at %d Hz) %s\n",
               mname(m), k.dr * 100, k.tn * 100, k.lv * 100, hc[1], hc[5], hc[8], worst, wf, worst <= 0.5 ? "ok" : "FAIL");
        if (worst > 0.5) fails++;
        if (k.dr == 0 && k.lv == 1) { kResp1k[m][0] = hc[5]; kResp1k[m][1] = he[5]; }
    }
    // the model's own level: what the output stage changes (Keen: a divider 0.990 vs 0.995 + the follower's load)
    for (int m : {TS9, TS10}) {
        double dc = kResp1k[m][0] - kResp1k[0][0], de = kResp1k[m][1] - kResp1k[0][1];
        printf("  %s vs TS808 at 1 kHz: circuit %+.3f dB, engine %+.3f dB  %s\n", mname(m), dc, de, std::fabs(dc - de) <= 0.03 ? "ok" : "FAIL");
        if (std::fabs(dc - de) > 0.03) fails++;
    }
    double off = std::fabs(kResp1k[0][1] - kResp1k[0][0]), offWrong = std::fabs(kResp1k[0][1] - kResp1k[1][0]);
    printf("  TS808 engine vs TS808 circuit at 1 kHz: %.3f dB %s\n", off, off <= 0.05 ? "ok" : "FAIL"); if (off > 0.05) fails++;
    bool rej = offWrong > 0.05; if (rej) controls++; else fails++;
    printf("  control: TS808 engine vs the TS9 circuit at 1 kHz: %.3f dB -> %s\n", offWrong, rej ? "rejected (good)" : "ACCEPTED FAIL");
}

// 3. clipping: a 196 Hz sine (G3), harmonics 1..9 at the output, engine vs circuit
static std::vector<double> harmonics(bool circuit, Model m, double dr, double amp) {
    const int rate = 44100; const double f = 196, warm = 0.3, win = 0.25;   // 0.25 s = 49 cycles
    std::vector<double> x((size_t)(rate * (warm + win)));
    for (size_t i = 0; i < x.size(); i++) x[i] = amp * std::sin(2 * M_PI * f * i / rate);
    auto y = circuit ? circuitRender(x, rate, m, dr, 0.5, 0.75) : engineRender(x, rate, m, dr, 0.5, 0.75);
    std::vector<double> H; size_t from = (size_t)(rate * warm), n = (size_t)(rate * win);
    for (int k = 1; k <= 9; k++) H.push_back(ampAt(y, rate, k * f, from, n));
    return H;
}
static double harmonicsOff(const std::vector<double> &a, const std::vector<double> &b, double &thdA, double &thdB) {
    double worst = std::fabs(db(a[0]) - db(b[0])); double sa = 0, sb = 0;
    for (int k = 1; k < 9; k++) {
        sa += a[k] * a[k]; sb += b[k] * b[k];
        if (db(a[k] / a[0]) > -45) worst = std::max(worst, std::fabs(db(a[k] / a[0]) - db(b[k] / b[0])));
    }
    thdA = 100 * std::sqrt(sa) / a[0]; thdB = 100 * std::sqrt(sb) / b[0];
    return worst;
}
static void clippingChecks() {
    struct C { int m; double dr, amp; } cs[] = {{TS808, 0.5, 0.1}, {TS808, 1.0, 0.5}, {TS9, 1.0, 0.5}, {TS10, 0.5, 0.1}, {TS10, 1.0, 0.5}};
    std::vector<double> ref808full;
    for (auto c : cs) {
        auto hc = harmonics(true, (Model)c.m, c.dr, c.amp), he = harmonics(false, (Model)c.m, c.dr, c.amp);
        double tc, te, worst = harmonicsOff(hc, he, tc, te);
        printf("  %-5s drive %3.0f, %.1f V at 196 Hz: THD circuit %5.1f%% engine %5.1f%%; H3 %6.1f / %6.1f dBc, H5 %6.1f / %6.1f; worst harmonic off %.2f dB %s\n",
               mname(c.m), c.dr * 100, c.amp, tc, te, db(hc[2] / hc[0]), db(he[2] / he[0]), db(hc[4] / hc[0]), db(he[4] / he[0]), worst,
               worst <= 0.5 && std::fabs(tc - te) <= 0.05 * tc ? "ok" : "FAIL");
        if (worst > 0.5 || std::fabs(tc - te) > 0.05 * tc) fails++;
        if (c.m == TS808 && c.dr == 1.0) ref808full = hc;
    }
    // control: the engine at drive 70 must not pass as the circuit at drive 100
    auto wrong = harmonics(false, TS808, 0.7, 0.5); double tc, te, worst = harmonicsOff(ref808full, wrong, tc, te);
    bool rej = worst > 0.5 || std::fabs(tc - te) > 0.05 * tc; if (rej) controls++; else fails++;
    printf("  control: engine drive 70 vs circuit drive 100: worst %.2f dB, THD %.1f vs %.1f%% -> %s\n", worst, te, tc, rej ? "rejected (good)" : "ACCEPTED FAIL");
}

// 4. real playing: the plucked chord, third-octave band levels, engine vs circuit
static void bandChecks() {
    const int rate = 44100; auto x = pluck(rate, 1.5);
    struct C { int m; double dr; } cs[] = {{TS808, 0.5}, {TS808, 1.0}, {TS9, 0.5}, {TS10, 0.5}};
    for (auto c : cs) {
        auto yc = circuitRender(x, rate, (Model)c.m, c.dr, 0.5, 0.75), ye = engineRender(x, rate, (Model)c.m, c.dr, 0.5, 0.75);
        int lat = Engine().latency(); (void)lat;
        Engine tmp; tmp.prepare(rate, 208); lat = tmp.latency();
        double worst = 0, wf = 0;
        for (double fc = 63; fc <= 8001; fc *= std::pow(2.0, 1.0 / 3)) {
            // band energy by a bank of lock-ins (1/3 octave, 12 tones each) -- the same measure on both
            double ec = 0, ee = 0;
            for (int j = 0; j < 12; j++) {
                double f = fc * std::pow(2.0, (j - 5.5) / 36.0);
                size_t from = rate / 4, n = x.size() - rate / 4 - lat;
                double ac = ampAt(yc, rate, f, from, n), ae = 0;
                LockIn l; for (size_t i = from; i < from + n; i++) l.add(ye[i + lat], 2 * M_PI * f * i / rate); ae = std::abs(l.val());
                ec += ac * ac; ee += ae * ae;
            }
            if (db(std::sqrt(ec)) < -90) continue;
            double d = std::fabs(10 * std::log10(ee / ec)); if (d > worst) { worst = d; wf = fc; }
        }
        double rc = 0, re = 0; for (size_t i = rate / 4; i + lat < x.size(); i++) { rc += yc[i] * yc[i]; re += ye[i + lat] * ye[i + lat]; }
        printf("  %-5s drive %3.0f, plucked E2+A2: level circuit %.2f dB engine %.2f dB; worst third-octave band off %.2f dB (%.0f Hz) %s\n",
               mname(c.m), c.dr * 100, 10 * std::log10(rc), 10 * std::log10(re), worst, wf, worst <= 1.0 ? "ok" : "FAIL");
        if (worst > 1.0) fails++;
    }
}

// 5. the engine as FL drives it: kParams units through set(), 2..208-sample calls, in place, its cost, MODEL switching
static std::vector<float> runEngine(Engine &e, const std::vector<float> &x, double &took, std::function<void(size_t)> atBlock = nullptr) {
    std::vector<float> y(x); std::mt19937 rng(7); std::uniform_int_distribution<int> bs(2, 208);
    auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < y.size();) {
        int n = std::min<int>(bs(rng), (int)(y.size() - i));
        if (atBlock) atBlock(i);
        e.process(y.data() + i, y.data() + i, n); i += n;
    }
    took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return y;
}
// the suite's register (FrostSuite/suite.json): the name its row gives this subtype, "" if none. The test never types
// the plugin's name -- it holds kInfo to the register, so a rename has to be made there too, on purpose.
static std::string registryName(const char *subtype) {
    std::string src = __FILE__, dir = src.substr(0, src.find_last_of('/') + 1);
    std::ifstream f(dir + "../../FrostSuite/suite.json"); std::stringstream ss; ss << f.rdbuf(); std::string j = ss.str();
    size_t at = j.find(std::string("\"subtype\": \"") + subtype + "\""); if (at == std::string::npos) return "";
    size_t end = j.find('}', at), k = j.find("\"name\": \"", at); if (k == std::string::npos || k > end) return "";
    k += 9; return j.substr(k, j.find('"', k) - k);
}
static void hostChecks() {
    const std::string reg = registryName(kInfo.subtype);
    if (kParams[kModel].def != 0 || std::string(kModels[0]) != "TS808" || kInfo.paramCount != 5 ||
        reg.empty() || std::string(kInfo.name) != reg || std::string(kInfo.subtype) != "TS80") {
        printf("  kParams / kInfo are not what saved projects and FL expect (register's name for %s: \"%s\") FAIL\n", kInfo.subtype, reg.c_str()); fails++;
    } else printf("  kInfo: \"%s\" %s (as FrostSuite/suite.json registers it), %zu params, Model default %s (a project saved\n"
                  "  before it opens as the 808)\n", kInfo.name, kInfo.subtype, kInfo.paramCount, kModels[(int)kParams[kModel].def]);
    {   // control: a renamed plugin must not pass the register check
        bool caught = (std::string(kInfo.name) + " (renamed)") != reg; if (caught) controls++; else fails++;
        printf("  control: kInfo renamed against the register -> %s\n", caught ? "rejected (good)" : "ACCEPTED FAIL");
    }
    const int rate = 48000; auto xd = pluck(rate, 4.0); std::vector<float> x(xd.size());
    for (size_t i = 0; i < x.size(); i++) x[i] = (float)(xd[i] / 2.0);
    // slicing: FL's 2..208 calls give exactly what one big call gives
    {
        Engine a, b; a.prepare(rate, 4096); b.prepare(rate, 4096); a.set(kModel, TS10); b.set(kModel, TS10);
        double took; auto ya = runEngine(a, x, took); std::vector<float> yb(x);
        for (size_t i = 0; i < yb.size(); i += 4096) b.process(yb.data() + i, yb.data() + i, (int)std::min<size_t>(4096, yb.size() - i));
        double d = 0; for (size_t i = 0; i < ya.size(); i++) d = std::max(d, (double)std::fabs(ya[i] - yb[i]));
        printf("  2..208-sample slices vs 4096-sample calls: worst difference %.3g %s\n", d, d == 0 ? "ok" : "FAIL"); if (d != 0) fails++;
    }
    // cost at 48 kHz. Wall-clock time on this shared Mac swings 0.8..1.5 % with the neighbours' load for the same
    // code, so the budget is judged on CPU CYCLES this process spent (the kernel's per-process counter, what
    // `/usr/bin/time -l` prints), as a share of one M4 Pro performance core at its 4.5 GHz; wall-clock is printed too.
    auto cycles = []() { rusage_info_v4 ri{}; proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri); return (double)ri.ri_cycles; };
    const double kCoreHz = 4.5e9, secs = x.size() / (double)rate;
    double best[3] = {1e9, 1e9, 1e9}, cyc[3] = {1e300, 1e300, 1e300};
    for (int round = 0; round < 5; round++) for (int m = 0; m < 3; m++) {
        Engine e; e.prepare(rate, 208); e.set(kModel, (float)m); e.set(kDrive, 100);
        double took, c0 = cycles(); runEngine(e, x, took); double c1 = cycles();
        best[m] = std::min(best[m], 100 * took / secs); cyc[m] = std::min(cyc[m], 100 * (c1 - c0) / (kCoreHz * secs));
    }
    printf("  share of one core at 48 kHz, FL slices, by cycles: TS808 %.2f%%, TS9 %.2f%%, TS10 %.2f%% (budget 1%%; the circuit engine it\n"
           "  replaces cost 15.9%% in FL). Wall clock, best of 5: %.2f / %.2f / %.2f %%\n", cyc[0], cyc[1], cyc[2], best[0], best[1], best[2]);
    if (*std::max_element(cyc, cyc + 3) > 1.0) { printf("  over the 1%% budget FAIL\n"); fails++; }
    // control: the counter must count -- twice the audio must cost about twice the cycles (a dead counter reads 0)
    {
        Engine e; e.prepare(rate, 208); e.set(kDrive, 100); double took;
        double c0 = cycles(); runEngine(e, x, took); double c1 = cycles(); runEngine(e, x, took); runEngine(e, x, took); double c2 = cycles();
        double ratio = (c2 - c1) / std::max(1.0, c1 - c0); bool ok = c1 - c0 > 1e6 && ratio > 1.5 && ratio < 2.5;
        if (ok) controls++; else fails++;
        printf("  control: the cycle counter counts (one pass %.3g cycles, two passes %.2fx) -> %s\n", c1 - c0, ratio, ok ? "ok" : "BROKEN FAIL");
    }
    // switching MODEL while playing: finite, no jump, and on the new model's sound right away. The chord is struck
    // again every second (one pluck dies away to nothing in 1.5 s, which would leave only the coupling caps' slow
    // settling to compare). The three models differ by little, so the switched engine must sit much nearer the TS10
    // than the 808 it left does (that distance is printed as the yardstick).
    {
        std::vector<float> xs(x.size()); for (size_t i = 0; i < xs.size(); i++) xs[i] = x[i % rate];
        Engine e, ref, old; e.prepare(rate, 208); ref.prepare(rate, 208); old.prepare(rate, 208); ref.set(kModel, TS10);
        size_t sw = rate + rate / 3; double took;
        auto y = runEngine(e, xs, took, [&](size_t i) { if (i >= sw) e.set(kModel, TS10); });
        auto yr = runEngine(ref, xs, took), yo = runEngine(old, xs, took);
        bool finite = true; double jump = 0, maxStep = 0;
        for (size_t i = 1; i < y.size(); i++) { finite &= std::isfinite(y[i]); double s = std::fabs(y[i] - y[i - 1]); (i > sw - 300 && i < sw + 300 ? jump : maxStep) = std::max(i > sw - 300 && i < sw + 300 ? jump : maxStep, s); }
        // differences taken above 20 Hz (two one-pole high-passes): the TS10's output cap (10 uF into 100k, 0.9 s)
        // still holds a little of the 808's charge, which is below hearing and settles on its own
        double diff = 0, dOld = 0, sig = 0; OnePole a1, a2, b1, b2; a1.hp(1 / (2 * M_PI * 20), rate); a2 = b1 = b2 = a1;
        for (size_t i = 0; i < y.size(); i++) {
            double d = a2.run(a1.run(y[i] - yr[i])), dO = b2.run(b1.run(yo[i] - yr[i]));
            if (i >= sw + rate / 2) { diff += d * d; dOld += dO * dO; sig += yr[i] * yr[i]; }
        }
        double snr = 10 * std::log10(sig / std::max(1e-30, diff)), snrOld = 10 * std::log10(sig / std::max(1e-30, dOld));
        printf("  MODEL 808 -> TS10 at 1.33 s while playing: biggest sample step near the switch %.4f (elsewhere %.4f); from 0.5 s later it\n"
               "  matches TS10 alone by %.0f dB above 20 Hz (the 808 left playing: %.0f dB)\n", jump, maxStep, snr, snrOld);
        if (!finite || jump > 2 * maxStep || !(snr > snrOld + 15)) { printf("  model switch misbehaves FAIL\n"); fails++; }
    }
}

static void test() {
    double fs = 44100 * 8.0;
    printf("THE CIRCUIT (offline reference, src/tubescreamer_circuit.hpp) against hand math from the schematics\n");
    for (int m = 0; m < 3; m++) {
        printf("\n== %s ==\n", mname(m));
        dcChecks(m, fs);
        clippingAmp(m, fs);
        if (m == TS808) printf("  (ideal gain 1 + (51k + drive)/4k7: drive 0 -> %.1f, max -> %.1f; C3/R6 high-pass at %.0f Hz)\n",
                               1 + 51e3 / 4.7e3, 1 + 551e3 / 4.7e3, 1 / (2 * M_PI * 4.7e3 * 0.047e-6));
        if (m == TS808) toneStage(m, fs, {0.0, 0.5, 1.0}); else toneStage(m, fs, {0.5});
        levelPath(m, fs);
        outputStage(m, fs);
    }
    printf("\n== the TS10's own changes ==\n");
    ts10Input(fs);
    levelCoupling(fs);
    printf("\nTHE PLUGIN'S LIGHT ENGINE (src/tubescreamer.hpp) against the circuit\n");
    printf("\n== the diode clipper ==\n"); clipperChecks();
    printf("\n== small-signal response, IN -> OUT ==\n"); responseChecks();
    printf("\n== clipping ==\n"); clippingChecks();
    printf("\n== plucked chord, third-octave bands ==\n"); bandChecks();
    printf("\n== as FL runs it ==\n"); hostChecks();
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "test") { test(); printf("\n%d failed, %d controls rejected as they should be\n", fails, controls); return fails ? 1 : 0; }
    if ((mode == "render" || mode == "render-circuit") && argc >= 4) {     // render: the plugin's engine; render-circuit: the reference
        auto w = audio::readWav(argv[2]);
        double dr = argc > 4 ? atof(argv[4]) : 0.5, tn = argc > 5 ? atof(argv[5]) : 0.5, lv = argc > 6 ? atof(argv[6]) : 0.75;
        double vin = argc > 7 ? atof(argv[7]) : 2.0; int m = argc > 8 ? std::min(2, std::max(0, atoi(argv[8]))) : 0;
        std::vector<double> x(w.mono.begin(), w.mono.end()); for (auto &v : x) v *= vin;
        auto t0 = std::chrono::steady_clock::now();
        auto y = mode == "render" ? engineRender(x, w.rate, (Model)m, dr, tn, lv) : circuitRender(x, w.rate, (Model)m, dr, tn, lv, 4);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::vector<float> out(y.size()); double pk = 0;
        for (size_t i = 0; i < y.size(); i++) { out[i] = (float)(y[i] / vin); pk = std::max(pk, std::fabs((double)out[i])); }   // same volts in and out
        audio::writeWav(argv[3], out, w.rate);
        printf("rendered %s (%s) %.1f s in %.2f s, peak %.1f dBFS\n", mname(m), mode == "render" ? "engine" : "circuit", w.mono.size() / (double)w.rate, secs, db(pk));
        return 0;
    }
    printf("usage: tssim test | render|render-circuit in.wav out.wav [drive tone level] [volts] [model 0=TS808 1=TS9 2=TS10]\n"); return 2;
}
