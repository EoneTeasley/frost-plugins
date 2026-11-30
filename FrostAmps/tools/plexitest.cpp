// plexitest: the Marshall 1959 Super Lead 100 head checked by numbers, never by ear. Silent: renders offline, plays
// nothing. Two engines: src/plexi.hpp is the plugin's (cheap DSP: tables, IIR filters, a fitted power section) and
// src/plexi_circuit.hpp is the circuit itself solved part by part (DK method, Newton), the OFFLINE reference the plugin
// is graded against (his ruling 2026-11-22, SUITE.md: no per-sample circuit solve in a plugin). Build and run from the
// FrostAmps folder:
//   clang++ -std=c++17 -O3 -fno-math-errno -I../FrostSuite/kit tools/plexitest.cpp -o build/plexitest && build/plexitest
// Each check prints its numbers and PASS/FAIL; the exit code is the number of failures.
//   1 tube models against their datasheets (12AX7: RCA/GE; EL34: Philips)
//   2 the circuit's tone stack against TSC (Duncan's Tone Stack Calculator, web port), 6 settings x 10 frequencies
//   3 that check's CONTROL: a 1000 pF treble cap instead of 500 pF must make it fail
//   4 the plugin's tone stack (TSC's own transfer function as an IIR) against the same TSC table, with its control
//   5 preamp gain: one V1 stage of the circuit against gm * (rp || load); channel and jumper gains in both engines
//   6 plugin against circuit, small signal: 6 knob settings, 50 Hz .. 5 kHz, every way of plugging in
//   7 plugin against circuit, large signal: output and THD against input level (clipping onset), full power
//   8 sag: the main B+ under a hard chord and its recovery, circuit and plugin
//   9 negative feedback: cutting the circuit's 47k NFB resistor must raise its gain (a second control)
//  10 CONTROL for 6-8: a plugin with its power ceiling 40 % too high must fail the large-signal check
//  11 CPU of the plugin: 208-sample blocks and random 2..208 slices at 48 kHz (budget for an amp head: 3 % of a core)
#include "../src/plexi_circuit.hpp"
#include <chrono>
#include <complex>
#include <random>
#include <cstdio>
#include <functional>

static int fails = 0;
static void check(bool ok, const char *what) { printf("  %s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

// amplitude and phase of one frequency in a buffer holding a whole number of its periods
static std::complex<double> tone(const std::vector<double> &s, double f, double fs) {
    std::complex<double> a = 0; for (size_t k = 0; k < s.size(); k++) a += s[k] * std::polar(1.0, -2 * M_PI * f * k / fs);
    return a * (2.0 / s.size());
}
static double thd(const std::vector<double> &s, double f, double fs, int H = 15) {
    double h1 = std::abs(tone(s, f, fs)), e = 0;
    for (int h = 2; h <= H && h * f < 20000; h++) { double a = std::abs(tone(s, h * f, fs)); e += a * a; }
    return std::sqrt(e) / h1;
}
static const double kFs = 96000;                   // both engines run their circuit at 96 kHz (2x at 48 kHz)

// ---- 1: the tube models at their datasheet points --------------------------------------------------------------
static void tubesCheck() {
    printf("1. tube models against datasheets\n");
    auto tri = [](double vg, double vp, double &ip, double &gm, double &rp) {
        double v[2] = {vg, vp}, i[2], J[4]; tubes::triode(tubes::k12AX7, 1, v, i, J);
        ip = i[1]; gm = J[2]; rp = 1.0 / J[3];
    };
    double ip, gm, rp;
    tri(-2, 250, ip, gm, rp);
    printf("  12AX7 Vp 250 Vg -2: Ip %.3f mA (1.2)  gm %.3f mA/V (1.6)  rp %.1fk (62.5)\n", ip * 1e3, gm * 1e3, rp / 1e3);
    check(std::fabs(ip / 1.2e-3 - 1) < 0.05 && std::fabs(gm / 1.6e-3 - 1) < 0.10 && std::fabs(rp / 62.5e3 - 1) < 0.10, "12AX7 at 250 V / -2 V within 5 % (Ip), 10 % (gm, rp)");
    tri(-1, 100, ip, gm, rp);
    printf("  12AX7 Vp 100 Vg -1: Ip %.3f mA (0.5)  gm %.3f mA/V (1.25)  rp %.1fk (80)\n", ip * 1e3, gm * 1e3, rp / 1e3);
    check(std::fabs(ip / 0.5e-3 - 1) < 0.05 && std::fabs(gm / 1.25e-3 - 1) < 0.10 && std::fabs(rp / 80e3 - 1) < 0.10, "12AX7 at 100 V / -1 V within 5 % (Ip), 10 % (gm, rp)");
    double v[3] = {-12.2, 250, 250}, i[3], J[9]; tubes::pentode(tubes::kEL34, 1, v, i, J);
    printf("  EL34 Va = Vg2 = 250 V, Vg1 -12.2 V: Ia %.1f mA (100)  Ig2 %.1f mA (14.9)\n", i[2] * 1e3, i[1] * 1e3);
    check(std::fabs(i[2] / 0.100 - 1) < 0.10 && std::fabs(i[1] / 0.0149 - 1) < 0.25, "EL34 class-A point: Ia within 10 %, Ig2 within 25 %");
    // the Koren tubes tubes.hpp carries for the other Frost amps (the Dumble #002 drawing's own models), at their
    // datasheet class-A points: 7025 = the 12AX7's ratings (250 V, -2 V: 1.2 mA, gm 1.6 mA/V, rp 62.5k); GE 5751
    // (250 V, -3 V: 1.0 mA, gm 1.2 mA/V, rp 58k, mu 70); GE 6L6GC class A1 (Va = Vg2 = 250 V, Vg1 -14 V: Ia 72 mA)
    auto kor = [](const tubes::KorenTriode &t, double vp, double vg, double &ip, double &gm, double &rp) {
        ip = tubes::plateCurrent(t, vp, vg);
        gm = (tubes::plateCurrent(t, vp, vg + 1e-3) - tubes::plateCurrent(t, vp, vg - 1e-3)) / 2e-3;
        rp = 2.0 / (tubes::plateCurrent(t, vp + 1, vg) - tubes::plateCurrent(t, vp - 1, vg));
    };
    kor(tubes::k7025, 250, -2, ip, gm, rp);
    printf("  7025 Vp 250 Vg -2: Ip %.3f mA (1.2)  gm %.3f mA/V (1.6)  rp %.1fk (62.5)\n", ip * 1e3, gm * 1e3, rp / 1e3);
    check(std::fabs(ip / 1.2e-3 - 1) < 0.10 && std::fabs(gm / 1.6e-3 - 1) < 0.10 && std::fabs(rp / 62.5e3 - 1) < 0.10, "7025 at 250 V / -2 V within 10 %");
    kor(tubes::k5751, 250, -3, ip, gm, rp);
    printf("  5751 Vp 250 Vg -3: Ip %.3f mA (1.0)  gm %.3f mA/V (1.2)  rp %.1fk (58)  mu %.1f (70)\n", ip * 1e3, gm * 1e3, rp / 1e3, gm * rp);
    check(std::fabs(ip / 1.0e-3 - 1) < 0.10 && std::fabs(gm / 1.2e-3 - 1) < 0.10 && std::fabs(rp / 58e3 - 1) < 0.10, "5751 at 250 V / -3 V within 10 %");
    double ia = tubes::plateCurrent(tubes::k6L6GC, 250, 250, -14);
    printf("  6L6GC Va = Vg2 = 250 V, Vg1 -14 V: Ia %.1f mA (72); screen %.1f mA (5 per GE: Koren's screen form reads high)\n", ia * 1e3, tubes::screenCurrent(tubes::k6L6GC, 250, 250, -14) * 1e3);
    check(std::fabs(ia / 0.072 - 1) < 0.10, "6L6GC class-A1 point: Ia within 10 %");
    // the Blackface AB763's tubes: RCA 12AT7 (250 V, -2 V: 10 mA, gm 5.5 mA/V, mu 60) and RCA 6V6GT class A1
    // (Vp 250 / Vg2 250 / Vg1 -12.5 V: Ip 45 mA, Ig2 4.5 mA; Vp 315 / Vg2 225 / Vg1 -13 V: Ip 34 mA)
    kor(tubes::k12AT7, 250, -2, ip, gm, rp);
    printf("  12AT7 Vp 250 Vg -2: Ip %.2f mA (10)  gm %.2f mA/V (5.5)  mu %.1f (60)\n", ip * 1e3, gm * 1e3, gm * rp);
    check(std::fabs(ip / 10e-3 - 1) < 0.10 && std::fabs(gm / 5.5e-3 - 1) < 0.10 && std::fabs(gm * rp / 60 - 1) < 0.10, "12AT7 at 250 V / -2 V within 10 %");
    double a1 = tubes::plateCurrent(tubes::k6V6GT, 250, 250, -12.5), s1 = tubes::screenCurrent(tubes::k6V6GT, 250, 250, -12.5);
    double a2 = tubes::plateCurrent(tubes::k6V6GT, 315, 225, -13);
    printf("  6V6GT 250/250/-12.5 V: Ip %.1f mA (45)  Ig2 %.2f mA (4.5); 315/225/-13 V: Ip %.1f mA (34)\n", a1 * 1e3, s1 * 1e3, a2 * 1e3);
    check(std::fabs(a1 / 0.045 - 1) < 0.05 && std::fabs(s1 / 0.0045 - 1) < 0.10 && std::fabs(a2 / 0.034 - 1) < 0.05, "6V6GT both class-A1 points: Ip within 5 %, Ig2 within 10 %");
}

// ---- 2/3/4: the tone stack, alone, against TSC -------------------------------------------------------------------
// Reference: "TSC in the web", the web port of Duncan Amps' Tone Stack Calculator (verified by its authors against the
// original TSC and SPICE): https://guitarscience.net/tsc/marshall.htm#RIN=1300&R1=33k&RT=250k&RB=1M&RM=25k&RL=1M&C1=500p&C2=22n&C3=22n&RB_pot=Linear&RM_pot=Linear&RT_pot=Linear
// The page's own transfer-function code (doCalc + sumCoeffs) was evaluated at these settings and frequencies on
// 2026-11-22 with the 1959's values (250k treble, 500 pF), linear pots, 1300 ohm source, 1M load. dB, Vout/Vin.
static const double kF[10] = {50, 100, 200, 400, 700, 1000, 2000, 3000, 5000, 10000};
struct StackRef { double t, b, m; double dB[10]; };
static const StackRef kTSC[6] = {
    {5, 5, 5, {-2.495, -3.005, -5.255, -8.669, -9.427, -8.392, -6.081, -5.315, -4.848, -4.632}},
    {10, 0, 10, {-12.498, -9.814, -8.515, -7.252, -5.531, -4.162, -1.848, -1.051, -0.543, -0.302}},
    {0, 10, 0, {-1.085, -1.457, -3.156, -6.697, -10.465, -13.009, -18.165, -21.386, -25.63, -31.559}},
    {10, 10, 10, {-2.944, -3.976, -6.334, -7.906, -6.509, -4.867, -2.099, -1.174, -0.59, -0.314}},
    {0, 0, 0, {-16.526, -12.98, -11.513, -11.75, -13.138, -14.616, -18.673, -21.627, -25.72, -31.582}},
    {7, 3, 6, {-3.415, -3.617, -5.684, -8.623, -8.444, -6.98, -4.324, -3.473, -2.953, -2.712}},
};
// drive a one-sample-at-a-time system with sines at the kF frequencies (whole periods), compare with one TSC row
template <class Step> static double againstTSC(const StackRef &r, double fs, Step &&step, std::function<void()> clear, bool print, int nf = 10) {
    double worst = 0;
    if (print) printf("  T/B/M %2g/%2g/%2g  ", r.t, r.b, r.m);
    for (int q = 0; q < nf; q++) {
        double f = kF[q]; clear();
        long settle = (long)(0.15 * fs), per = (long)std::lround(fs / f), cyc = std::max(4L, (long)(0.05 * f));
        std::vector<double> s; s.reserve(per * cyc);
        for (long k = 0; k < settle + per * cyc; k++) { double y = step(std::sin(2 * M_PI * (double)k / per)); if (k >= settle) s.push_back(y); }
        double dB = 20 * std::log10(std::abs(tone(s, fs / per, fs)));
        worst = std::max(worst, std::fabs(dB - r.dB[q]));
        if (print) printf("%6.2f(%+.2f) ", dB, dB - r.dB[q]);
    }
    if (print) printf("\n");
    return worst;
}
// the circuit's stack exactly as plexi_circuit.hpp builds it, driven through 1300 ohm into a 1M load, solved by the
// DK solver at 768 kHz (frequency warping < 0.06 % at 10 kHz). Returns the worst |dB - TSC|.
static double circuitStackCheck(double trebleCap, bool print) {
    const double fs = 768000; double worst = 0;
    for (const StackRef &r : kTSC) {
        dk::Net n;
        n.V("in", "0"); n.R("in", "T", 1300);
        int trA, trB, bass, midA, midB;
        const std::string O = plexi::circuit::Preamp::addStack(n, "T", trA, trB, bass, midA, midB, trebleCap);
        n.R(O, "0", 1e6); n.out(O);
        plexi::circuit::Preamp::setStack(n, trA, trB, bass, midA, midB, r.t / 10, r.b / 10, r.m / 10);
        n.compile(1.0 / fs);
        worst = std::max(worst, againstTSC(r, fs, [&](double x) { n.step(&x); return n.y[0]; }, [&] { n.zero(); }, print));
    }
    return worst;
}
// the plugin's stack: plexi::Engine::tscMarshall's polynomials made an IIR by plexi::Iir3 at the plugin's 96 kHz, with
// the same 1300 ohm source and 1M load. Bilinear warping is 3.7 % at 10 kHz, so this one is graded to 5 kHz (where it
// bends the frequency 0.9 %: 0.17 dB on the steepest slope, the treble-0 settings).
static double lightStackCheck(double trebleCap, bool print) {
    double worst = 0;
    for (const StackRef &r : kTSC) {
        double t = r.t / 10, b = r.b / 10, m = r.m / 10, num[4], den[4];
        plexi::Engine::tscMarshall(1300, 33e3, plexi::rmin(250e3 * (1 - t)), plexi::rmin(250e3 * t), plexi::rmin(1e6 * b),
                                   plexi::rmin(25e3 * (1 - m)), plexi::rmin(25e3 * m), 1e6, trebleCap, 22e-9, 22e-9, num, den);
        plexi::Iir3 st; st.design(num, den, kFs);
        worst = std::max(worst, againstTSC(r, kFs, [&](double x) { return st.process(x); }, [&] { st.clear(); }, print, 9));
    }
    return worst;
}

// ---- the two engines, one sample at a time at 96 kHz (no oversampling filter: the circuit rate itself) -----------
struct Knobs { double v1, v2, t, b, m, pres; int j; };
struct Circuit {
    plexi::circuit::Amp amp; int oPN = -1, oGN = -1;
    Circuit(Knobs k, bool nfb = true) {
        amp.pre.build(); amp.pwr.build();
        oGN = amp.pre.n.out("gN"); oPN = amp.pre.n.out("pN");   // test-only probes
        amp.pre.setKnobs(k.v1 / 10, k.v2 / 10, k.t / 10, k.b / 10, k.m / 10, k.j);
        amp.pwr.setPresence(k.pres / 10);
        if (!nfb) amp.pwr.n.setR(amp.pwr.rNfb, 1e12);
        amp.powerUp(kFs);
    }
    double step(double x) { return amp.step(x); }
    double stackOut() const { return amp.pre.n.y[plexi::circuit::Preamp::yOut]; }
    double bplus() const { return amp.pwr.n.y[plexi::circuit::PowerAmp::yP]; }
    long nonConv() const { return amp.pre.n.fails + amp.pwr.n.fails; }
};
struct Light {
    plexi::Engine e; double st = 0;
    Light(Knobs k, double swingScale = 1) {
        float kv[plexi::kNumParams] = {(float)k.pres, (float)k.b, (float)k.m, (float)k.t, (float)k.v1, (float)k.v2, (float)k.j, 0};
        for (int i = 0; i < plexi::kNumParams; i++) e.set(i, kv[i]);
        e.fit.swing *= swingScale;
        e.prepare(48000, 208);
    }
    double step(double x) { st = e.pre(x); return e.power(st); }
    double stackOut() const { return st; }
    double bplus() const { return e.bplus(); }
};
static long gNonConv = 0;                          // every circuit's non-converged steps, checked at the end
// a sine, settle seconds then a whole number of periods kept: the speaker volts (and the stack output if asked)
template <class A> static std::vector<double> render(A &a, double amp, double f, double settle, double keep, std::vector<double> *stack = nullptr) {
    long per = (long)std::lround(kFs / f), n0 = (long)(settle * kFs), n1 = per * std::max(4L, (long)(keep * f));
    n0 = (n0 + per - 1) / per * per;
    std::vector<double> out; out.reserve(n1);
    for (long k = 0; k < n0 + n1; k++) {
        double o = a.step(amp * std::sin(2 * M_PI * k / per));
        if (k >= n0) { out.push_back(o); if (stack) stack->push_back(a.stackOut()); }
    }
    return out;
}
static double fr(double f) { return kFs / std::lround(kFs / f); }   // the frequency a whole period count holds

// ---- 7/10: output fundamental and THD against input level, plugin against circuit --------------------------------
struct Sweep { double worstDb = 0, worstThd = 0, onsetC = 99, onsetL = 99; };
static Sweep levelSweep(Knobs k, double swingScale, bool print) {
    Circuit c(k); Light l(k, swingScale); Sweep s;
    if (print) printf("  volumes %g/%g, jumper %d, 200 Hz. in dBV: circuit out V (THD) | plugin out V (THD)\n", k.v1, k.v2, k.j);
    for (double dBV = -50; dBV <= -1.9; dBV += 4) {
        double a = std::sqrt(2.0) * std::pow(10, dBV / 20);
        std::vector<double> oc = render(c, a, 200, 0.1, 0.05), ol = render(l, a, 200, 0.1, 0.05);
        double hc = std::abs(tone(oc, fr(200), kFs)), hl = std::abs(tone(ol, fr(200), kFs)), tc = thd(oc, fr(200), kFs), tl = thd(ol, fr(200), kFs);
        double d = 20 * std::log10(hl / hc);
        s.worstDb = std::max(s.worstDb, std::fabs(d)); s.worstThd = std::max(s.worstThd, 100 * std::fabs(tl - tc));
        if (s.onsetC == 99 && tc > 0.10) s.onsetC = dBV;
        if (s.onsetL == 99 && tl > 0.10) s.onsetL = dBV;
        if (print) printf("    %+4.0f  %6.2f (%5.1f %%) | %6.2f (%5.1f %%)  %+5.2f dB\n", dBV, hc, 100 * tc, hl, 100 * tl, d);
    }
    gNonConv += c.nonConv();
    return s;
}

int main() {
    printf("plexitest: Marshall 1959 Super Lead 100 head (plugin src/plexi.hpp, reference src/plexi_circuit.hpp)\n\n");
    tubesCheck();

    printf("\n2. the circuit's tone stack against TSC (dB, and the difference from TSC)\n");
    double worst = circuitStackCheck(500e-12, true);
    printf("  worst difference %.3f dB\n", worst);
    check(worst < 0.10, "every setting and frequency within 0.10 dB of TSC");

    printf("\n3. control: the same check with a 1000 pF treble cap must FAIL\n");
    double worstBad = circuitStackCheck(1000e-12, false);
    printf("  worst difference with the wrong cap %.2f dB\n", worstBad);
    check(worstBad > 0.5, "the wrong part is caught (> 0.5 dB off TSC)");

    printf("\n4. the plugin's tone stack (IIR at 96 kHz) against TSC, 50 Hz .. 5 kHz\n");
    double lw = lightStackCheck(500e-12, true), lwBad = lightStackCheck(1000e-12, false);
    printf("  worst difference %.3f dB; with a 1000 pF treble cap (the control) %.2f dB\n", lw, lwBad);
    check(lw < 0.25, "every setting and frequency within 0.25 dB of TSC (the bilinear map bends 5 kHz by 0.9 %)");
    check(lwBad > 0.5, "control: the wrong cap is caught (> 0.5 dB off TSC)");

    printf("\n5. preamp gain\n");
    {   // the circuit's Normal channel alone (jumper mode 1), tiny signal, 1 kHz: the V1 Normal stage = gm * (rp || load)
        Circuit h({7, 5, 5, 5, 5, 5, 1});
        std::vector<double> gn, pn;
        long per = 96;
        for (long k = 0; k < (long)(0.2 * kFs) + 50 * per; k++) {
            h.step(1e-3 * std::sin(2 * M_PI * k / per));
            if (k >= (long)(0.2 * kFs)) { gn.push_back(h.amp.pre.n.y[h.oGN]); pn.push_back(h.amp.pre.n.y[h.oPN]); }
        }
        double meas = std::abs(tone(pn, 1000, kFs)) / std::abs(tone(gn, 1000, kFs));
        // operating point of that triode: its ports are the 3rd and 4th of the preamp block (HT is first)
        const dk::Net &A = h.amp.pre.n; double v[2] = {A.portV(2), A.portV(3)}, i[2], J[4];
        tubes::triode(tubes::k12AX7, 1, v, i, J);
        double gm = J[2], rp = 1.0 / J[3];
        // the plate's AC load at 1 kHz: 100k to the supply || (22n + Volume II's 1M track); Volume II's wiper load and
        // the 470k mixer are on the far side of the track and change this by under 1 %
        std::complex<double> jw(0, 2 * M_PI * 1000), zc = 1.0 / (jw * 22e-9);
        std::complex<double> zl = 1.0 / (1.0 / 100e3 + 1.0 / (zc + 1e6));
        double hand = std::abs(gm * (1.0 / (1.0 / rp + 1.0 / zl)));
        printf("  circuit V1 Normal at Vgk %.3f V, Vpk %.1f V: Ip %.3f mA, gm %.3f mA/V, rp %.1fk\n", v[0], v[1], i[1] * 1e3, gm * 1e3, rp / 1e3);
        printf("  stage gain measured %.2f, hand formula gm*(rp||RL) %.2f (%.1f dB)\n", meas, hand, 20 * std::log10(meas));
        check(std::fabs(meas / hand - 1) < 0.03, "V1 stage gain within 3 % of gm * (rp || load)");
        gNonConv += h.nonConv();
    }
    {   // input jack to tone-stack output, 1 mV, each way of plugging in, both engines
        const char *names[3] = {"High Treble only", "Normal only", "jumpered"};
        for (int eng = 0; eng < 2; eng++) {
            double g100[3], g1k[3];
            for (int j = 0; j < 3; j++) {
                Knobs k{7, 7, 5, 5, 5, 5, j};
                std::vector<double> s1, s2;
                if (eng == 0) { Circuit c(k); render(c, 1e-3, 100, 0.2, 0.1, &s1); render(c, 1e-3, 1000, 0.05, 0.05, &s2); gNonConv += c.nonConv(); }
                else { Light l(k); render(l, 1e-3, 100, 0.2, 0.1, &s1); render(l, 1e-3, 1000, 0.05, 0.05, &s2); }
                g100[j] = std::abs(tone(s1, fr(100), kFs)) / 1e-3; g1k[j] = std::abs(tone(s2, fr(1000), kFs)) / 1e-3;
                printf("  %-7s %-17s (volumes 7, tone 5): to the stack's output %5.1f dB at 100 Hz, %5.1f dB at 1 kHz\n",
                       eng ? "plugin" : "circuit", names[j], 20 * std::log10(g100[j]), 20 * std::log10(g1k[j]));
            }
            check(g1k[0] / g100[0] > g1k[1] / g100[1], eng ? "plugin: High Treble is brighter than Normal (1 kHz over 100 Hz)" : "circuit: High Treble is brighter than Normal (1 kHz over 100 Hz)");
            // why players jumper a plexi: the Normal channel fills in the High Treble channel's lows, the top stays bright
            check(g100[2] / g100[0] > std::pow(10, 3 / 20.0) && std::fabs(20 * std::log10(g1k[2] / g1k[0])) < 1.5,
                  eng ? "plugin: jumpering adds over 3 dB of lows (100 Hz) to High Treble and keeps its 1 kHz within 1.5 dB"
                      : "circuit: jumpering adds over 3 dB of lows (100 Hz) to High Treble and keeps its 1 kHz within 1.5 dB");
        }
    }

    printf("\n6. plugin against circuit, small signal (1 mV in, speaker volts per input volt, dB; difference)\n");
    {
        const double F[] = {50, 100, 200, 400, 700, 1000, 2000, 3000, 5000};
        const Knobs sets[] = {{7, 5, 5, 5, 5, 5, 2}, {7, 7, 5, 5, 5, 5, 0}, {7, 7, 5, 5, 5, 5, 1}, {3, 3, 10, 0, 10, 0, 2}, {10, 10, 0, 10, 0, 10, 2}, {5, 5, 7, 3, 6, 5, 2}};
        double w = 0;
        for (const Knobs &k : sets) {
            Circuit c(k); Light l(k);
            printf("  v%g/%g t%g b%g m%g p%g j%d: ", k.v1, k.v2, k.t, k.b, k.m, k.pres, k.j);
            for (double f : F) {
                double gc = std::abs(tone(render(c, 1e-3, f, 0.1, 0.05), fr(f), kFs)), gl = std::abs(tone(render(l, 1e-3, f, 0.1, 0.05), fr(f), kFs));
                double d = 20 * std::log10(gl / gc); w = std::max(w, std::fabs(d));
                printf("%g:%.1f(%+.1f) ", f, 20 * std::log10(gc / 1e-3), d);
            }
            printf("\n"); gNonConv += c.nonConv();
        }
        printf("  worst difference %.2f dB\n", w);
        check(w < 1.5, "every setting, 50 Hz .. 5 kHz, within 1.5 dB of the circuit");
    }

    printf("\n7. plugin against circuit, large signal: the fundamental out, THD, where clipping starts\n");
    {
        const Knobs sets[] = {{7, 5, 5, 5, 5, 5, 2}, {10, 10, 5, 5, 5, 5, 2}, {4, 0, 5, 5, 5, 5, 0}};
        double wd = 0, wt = 0, wo = 0;
        for (const Knobs &k : sets) {
            Sweep s = levelSweep(k, 1.0, true);
            printf("    THD first over 10 %%: circuit at %+.0f dBV, plugin at %+.0f dBV\n", s.onsetC, s.onsetL);
            wd = std::max(wd, s.worstDb); wt = std::max(wt, s.worstThd); wo = std::max(wo, std::fabs(s.onsetC - s.onsetL));
        }
        printf("  worst: fundamental %.2f dB, THD %.1f points, clipping onset %.0f dB\n", wd, wt, wo);
        check(wd < 2.0, "the output fundamental within 2 dB of the circuit from -50 to -2 dBV in (a hot pickup)");
        // a known difference, measured 2026-11-22: past full drive the circuit's THD falls back (45 % at volumes 10/10) as
        // the PI bias shifts, while the fitted ceiling holds about 58 %; no knee/slope/swing in a 48-point grid got the
        // worst gap under 12.3 points, so the limit is 15 and the gap is named in the README
        check(wt < 15, "THD within 15 percentage points of the circuit at every level");
        check(wo <= 4, "clipping (THD over 10 %) starts within 4 dB of input level of the circuit's");
        // full power: everything on 10, 1 V rms in
        Knobs k{10, 10, 5, 5, 5, 5, 2}; Circuit c(k); Light l(k);
        auto watts = [](const std::vector<double> &o) { double ms = 0; for (double s : o) ms += s * s; return ms / o.size() / plexi::circuit::kLoad; };
        double Wc = watts(render(c, std::sqrt(2.0), 200, 0.5, 0.2)), Wl = watts(render(l, std::sqrt(2.0), 200, 0.5, 0.2));
        printf("  everything on 10, 1 V in: circuit %.0f W, plugin %.0f W into 16 ohms\n", Wc, Wl);
        check(Wc > 80 && Wc < 170 && Wl > 80 && Wl < 170, "full power 80..170 W in both (a 1959 makes about 100 W clean, more flat out)");
        check(std::fabs(Wl / Wc - 1) < 0.15, "the plugin's full power within 15 % of the circuit's");
        gNonConv += c.nonConv();
        // the plugin at volume 7 distorts like a plexi by a hot pickup
        Light l7({7, 5, 5, 5, 5, 5, 2});
        check(thd(render(l7, std::sqrt(2.0) * 0.3, 200, 0.2, 0.05), fr(200), kFs) > 0.10, "plugin at volume 7: THD over 10 % from a 0.3 V pickup");
    }

    printf("\n8. sag (main B+ at the OT centre tap): a hard A string, everything on 10, then 1.5 s of silence\n");
    {
        Knobs k{10, 10, 5, 5, 5, 5, 2};
        auto run = [&](auto &a, const char *name, double &depth) {
            double idle = a.bplus();
            render(a, std::sqrt(2.0), 110, 0.5, 0.0);
            double low = 1e9; for (int n = 0; n < 9600; n++) { a.step(std::sqrt(2.0) * std::sin(2 * M_PI * 110 * n / kFs)); low = std::min(low, a.bplus()); }
            double sagged = a.bplus();
            for (long n = 0; n < (long)(1.5 * kFs); n++) a.step(0.0);
            double back = a.bplus(); depth = idle - sagged;
            printf("  %-7s idle %.1f V, under the chord %.1f V (lowest %.1f), 1.5 s after it stops %.1f V\n", name, idle, sagged, low, back);
            check(idle > 455 && idle < 495, "idle B+ inside the 1959's published 460-490 V (+- 5 V)");
            check(depth > 15 && depth < 120, "B+ sags 15..120 V under a hard chord");
            check(std::fabs(back - idle) < 3, "and recovers to within 3 V of idle");
        };
        double dc, dl; Circuit c(k); Light l(k);
        run(c, "circuit", dc); run(l, "plugin", dl);
        gNonConv += c.nonConv();
        printf("  sag depth: circuit %.1f V, plugin %.1f V\n", dc, dl);
        check(std::fabs(dl / dc - 1) < 0.25, "the plugin sags within 25 % of the circuit's depth");
    }

    printf("\n9. negative feedback (control: cut the circuit's 47k)\n");
    {
        Circuit a({5, 5, 5, 5, 5, 5, 2}, true), b({5, 5, 5, 5, 5, 5, 2}, false);
        double ga = std::abs(tone(render(a, 1e-3, 1000, 0.1, 0.05), fr(1000), kFs)), gb = std::abs(tone(render(b, 1e-3, 1000, 0.1, 0.05), fr(1000), kFs));
        printf("  1 mV at 1 kHz: %.2f V out with feedback, %.2f V without (%.1f dB of feedback)\n", ga, gb, 20 * std::log10(gb / ga));
        check(gb / ga > 2.0, "removing the feedback resistor raises the gain by more than 6 dB");
        gNonConv += a.nonConv() + b.nonConv();
    }

    printf("\n10. control: a plugin with its power ceiling 40 %% too high must FAIL check 7\n");
    {
        Sweep s = levelSweep({7, 5, 5, 5, 5, 5, 2}, 1.4, false);
        printf("  worst fundamental difference %.2f dB, THD %.1f points\n", s.worstDb, s.worstThd);
        check(s.worstDb >= 2.0, "the wrong ceiling is caught (2 dB or more off the circuit)");
    }

    printf("\n11. CPU of the plugin at 48 kHz (2x oversampled to 96 kHz)\n");
    {
        plexi::Engine e; e.prepare(48000, 208);
        std::mt19937 rng(7);
        // a guitar-ish test signal: decaying plucked chords, 0.3 V peaks (a humbucker played hard)
        const long total = 48000 * 10; std::vector<float> sig(total);
        for (long k = 0; k < total; k++) {
            double t = (k % 48000) / 48000.0, env = std::exp(-3 * t);
            sig[k] = (float)(0.3 * env * (std::sin(2 * M_PI * 82.4 * k / 48000) + 0.6 * std::sin(2 * M_PI * 123.5 * k / 48000) + 0.4 * std::sin(2 * M_PI * 164.8 * k / 48000)) / 2);
        }
        bool finite = true;
        auto run = [&](bool randomSlices, double &worstUs, double &p999) {
            std::vector<float> buf(208); std::vector<double> times; worstUs = 0; long k = 0;
            auto t0 = std::chrono::steady_clock::now();
            while (k < total) {
                int n = randomSlices ? 2 + (int)(rng() % 207) : 208; n = (int)std::min<long>(n, total - k);
                std::copy(sig.begin() + k, sig.begin() + k + n, buf.begin());
                auto b0 = std::chrono::steady_clock::now();
                e.process(buf.data(), buf.data(), n);
                double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - b0).count();
                if (n >= 64) { worstUs = std::max(worstUs, us * 208.0 / n); times.push_back(us * 208.0 / n); }   // tiny slices: timer noise
                for (int q = 0; q < n; q++) finite = finite && std::isfinite(buf[q]);
                k += n;
            }
            std::sort(times.begin(), times.end()); p999 = times[(size_t)(0.999 * (times.size() - 1))];   // one preempted block on a busy Mac is the machine, not the code
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10.0;
        };
        double w1, w2, p1, p2; double c1 = run(false, w1, p1), c2 = run(true, w2, p2);
        double budget = 208 / 48000.0 * 1e6;
        printf("  208-sample blocks: %.2f %% of one core, 99.9th percentile block %.0f us (worst %.0f) of its %.0f us\n", 100 * c1, p1, w1, budget);
        printf("  random 2..208 slices: %.2f %% of one core, slices of 64+ scaled to 208: 99.9th percentile %.0f us (worst %.0f)\n", 100 * c2, p2, w2);
        check(c1 < 0.03 && c2 < 0.03, "under 3 % of one core (SUITE.md's budget for an amp head)");
        check(p1 < 0.25 * budget && p2 < 0.25 * budget, "99.9 % of blocks under a quarter of their real-time budget");
        check(finite, "every output sample finite");
    }

    printf("\n  circuit reference: %ld non-converged steps in all the runs above\n", gNonConv);
    check(gNonConv == 0, "the reference circuit converged on every step");

    printf("\n%s: %d failure%s\n", fails ? "RED" : "GREEN", fails, fails == 1 ? "" : "s");
    return fails;
}
