// ce2test: the BOSS CE-2 Chorus. The circuit part by part (tools/ce2ref.hpp, the offline reference) against published
// CE-2 numbers and answers worked out by hand; the plugin's light engine (src/ce2.hpp) against the same numbers and
// graded against the reference; and the light engine's cost.
//   ce2test test                                       every check (exit 1 if any fails); nothing is played
//   ce2test table                                      print the clock table for src/ce2.hpp (kClock) from the reference
//   ce2test render in.wav out.wav [rate=50 depth=50 inpeak=0.5]   files only, nothing is played
// Build: clang++ -std=c++17 -O3 -arch arm64 -I src tools/ce2test.cpp -o ce2test
//
// Published numbers used (sources):
//  [ES]  ElectroSmash, "Boss CE-2 Analysis" (web.archive.org copy of 2024-12-26): pre-emphasis 0 dB below 410 Hz,
//        +15 dB (x5.7) above 2.341 kHz; anti-aliasing / reconstruction low-pass poles 6.6 kHz and 6.9 kHz, high-pass
//        48.2 Hz (R8 C5) and 14.6 Hz (R15 C10); LFO 3.5 Hz at full Rate (f = R30 / (4 C19 R29 R32)); dry : wet
//        50 % (R21 = R22 = R24 = 47k); MN3007: S/N 80 dB, THD 0.5 % at 0.78 Vrms (its MN3007 page).
//  [F3D] DIYstompboxes, "BOSS CE-2: clock frequencies (and maybe more)", topic 89044, reply #6 by Fender3D,
//        2011-01-05, a real CE-2 measured at MN3007 pins 2-6: "DEPTH=0 ~110KHz / DEPTH middle from 100KHz to
//        128KHz". Same thread: the MN3101 outputs half its oscillator frequency.
//  [U2]  DIYstompboxes topic 120428 "CE-2 clock range" (as quoted by a web search; the forum page itself is behind a
//        browser check): another unit, Depth 0 148-152 kHz, Depth 50 % 128-185 kHz, Depth 100 % 113-233 kHz. Printed
//        beside ours, not a check: it sits 37 % above [F3D]'s unit at Depth 0, so no one set of parts meets both.
// Controls: each family of checks is run once more against a deliberately broken pedal and MUST go red there, or the
// check is not able to fail and its green means nothing.
#include "ce2ref.hpp"
#include "testkit.hpp"
#include <chrono>
#include <complex>
#include <map>
#include <numeric>
#include <random>
#include <type_traits>

using namespace ce2;
namespace ref = ce2ref;
using namespace testkit;                 // cd, LockIn, csolve: the pedal tests' one copy (tools/testkit.hpp)

static int fails = 0;
static bool check(const char *what, double got, double want, double tolRel, bool quiet = false) {
    double err = std::fabs(got - want) / std::max(1e-12, std::fabs(want));
    bool ok = err <= tolRel;
    if (!quiet) { if (!ok) fails++; printf("  %-66s got %11.5g  want %11.5g  (%6.2f%%) %s\n", what, got, want, 100 * err, ok ? "ok" : "FAIL"); }
    return ok;
}
static void control(const char *what, bool checkPassed) {    // a control must make its check FAIL
    printf("  CONTROL %-58s %s\n", what, checkPassed ? "still green: the check cannot fail  FAIL" : "went red, as it must  ok");
    if (checkPassed) fails++;
}
// the Sallen-Key filter by nodal analysis with Q2 / Q3 as a hybrid-pi transistor (independent of SKFilter's states)
static cd skByHand(const SKParts &p, double f) {
    cd s(0, 2 * M_PI * f); Follower fo = followerAt(p);
    double ic = fo.ie * kBetaQ732 / (kBetaQ732 + 1), gm = ic / mna::VT, rpi = kBetaQ732 / gm;
    enum { P, A, B, C, E, N };
    std::vector<std::vector<cd>> Y(N, std::vector<cd>(N, 0.0)); std::vector<cd> I(N, 0.0);
    auto G = [&](int a, int b, cd y) { if (a >= 0) Y[a][a] += y; if (b >= 0) Y[b][b] += y; if (a >= 0 && b >= 0) { Y[a][b] -= y; Y[b][a] -= y; } };
    Y[P][P] += s * p.Cin; I[P] += s * p.Cin;                    // driven at 1 V through Cin
    G(P, -1, 1 / p.Rb); G(P, A, 1 / p.Ra); G(A, -1, s * p.C1); G(A, B, 1 / p.Rm); G(B, C, 1 / p.Rc);
    G(B, E, s * p.C2); G(C, -1, s * p.C3); G(C, E, 1 / rpi); G(E, -1, 1 / p.Re);
    Y[E][C] -= gm; Y[E][E] += gm;                                 // collector current gm*vbe into the emitter
    return csolve(Y, I)[E];
}
// poles of SKFilter's A (characteristic polynomial by Faddeev-LeVerrier, roots by Durand-Kerner), in Hz
static std::vector<cd> poles(const SKFilter &F) {
    double M[16], AM[16], c[5]; c[4] = 1; for (int i = 0; i < 16; i++) M[i] = 0;
    for (int k = 1; k <= 4; k++) {
        double t[16];
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { double v = 0; for (int m = 0; m < 4; m++) v += F.A[i * 4 + m] * M[m * 4 + j]; t[i * 4 + j] = v; }
        for (int i = 0; i < 4; i++) t[i * 4 + i] += c[5 - k];
        for (int i = 0; i < 16; i++) M[i] = t[i];
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { double v = 0; for (int m = 0; m < 4; m++) v += F.A[i * 4 + m] * M[m * 4 + j]; AM[i * 4 + j] = v; }
        double tr = 0; for (int i = 0; i < 4; i++) tr += AM[i * 4 + i];
        c[4 - k] = -tr / k;
    }
    std::vector<cd> r = {cd(-1e3, 1e3), cd(-3e4, 2e4), cd(-4e4, -3e4), cd(-200, 10)};
    auto poly = [&](cd z) { return (((z + c[3]) * z + c[2]) * z + c[1]) * z + c[0]; };
    for (int it = 0; it < 2000; it++) for (int i = 0; i < 4; i++) { cd d = 1; for (int j = 0; j < 4; j++) if (j != i) d *= r[i] - r[j]; r[i] -= poly(r[i]) / d; }
    for (auto &z : r) z /= 2 * M_PI;
    return r;
}

// ---- hand models of the op-amp stages (4558: A0 1e5, GBW 3 MHz) ----
static bool idealOps = false;            // the light engine leaves the 4558's gain-bandwidth out; its hand models do too
static cd opA(cd s) { return idealOps ? cd(1e30) : 1e5 / (1.0 + s / (2 * M_PI * 3e6 / 1e5)); }
static cd preByHand(double f) {          // PRE / n2 (IC1a, inverting)
    cd s(0, 2 * M_PI * f), Zin = 1.0 / (1.0 / 47e3 + 1.0 / (10e3 + 1.0 / (s * 6.8e-9))), Zf = 1.0 / (1.0 / 47e3 + s * 100e-12);
    cd H = -Zf / Zin; return H / (1.0 + (1.0 - H) / opA(s));
}
// The Front / Back circuits run on the solver at the HOST rate, and its trapezoidal step answers at f exactly what
// the circuit answers at the bilinear-warped frequency (fs/pi) tan(pi f / fs): +0.5 % at 2 kHz, +5 % at 6 kHz, +52 %
// at 15 kHz on 48 kHz. Pre- and de-emphasis are mirror shelves warped alike, so through the pedal the pair still
// cancels (the dry check below); the hand models are therefore evaluated at the warped frequency.
static double warp(double f, double fs = 48000) { return fs / M_PI * std::tan(M_PI * f / fs); }
// input -> the C2 side of IC1a's input network: C1 47n, R1 1k, R2 470k, Q1 (hybrid-pi), R3 10k, C2 0.47u into
// R4 || (R5 + C3) at IC1a's virtual ground
static cd frontByHand(double f) {
    cd s(0, 2 * M_PI * f);
    double ie = 3.9e-4;
    for (int i = 0; i < 200; i++) { double ic = ie * kBetaQ732 / (kBetaQ732 + 1), vb = 4.5 - ie / (kBetaQ732 + 1) * 470e3; ie = (vb - mna::VT * std::log(ic / kIsQ732 + 1)) / 10e3; }
    double gm = ie * kBetaQ732 / (kBetaQ732 + 1) / mna::VT, rpi = kBetaQ732 / gm;
    enum { A1, B1, E1, N2, N };
    std::vector<std::vector<cd>> Y(N, std::vector<cd>(N, 0.0)); std::vector<cd> I(N, 0.0);
    auto G = [&](int a, int b, cd y) { if (a >= 0) Y[a][a] += y; if (b >= 0) Y[b][b] += y; if (a >= 0 && b >= 0) { Y[a][b] -= y; Y[b][a] -= y; } };
    Y[A1][A1] += s * 47e-9; I[A1] += s * 47e-9;
    G(A1, B1, 1 / 1e3); G(B1, -1, 1 / 470e3); G(B1, E1, 1 / rpi); Y[E1][B1] -= gm; Y[E1][E1] += gm; G(E1, -1, 1 / 10e3);
    G(E1, N2, s * 0.47e-6); G(N2, -1, 1.0 / 47e3 + 1.0 / (10e3 + 1.0 / (s * 6.8e-9)));
    return csolve(Y, I)[N2];
}
static cd zfDe(cd s) { return 1.0 / (1.0 / 47e3 + 1.0 / (10e3 + 1.0 / (s * 6.8e-9)) + s * 100e-12); }
static cd ywet(cd s) {                    // current into SUM per volt at Q3's emitter (C14, R20 1M, R22 + Q9)
    double Rw = 47e3 + kSwitchOn; cd Z = 1.0 / (s * 0.033e-6) + 1.0 / (1.0 / 1e6 + 1.0 / Rw); return (1.0 / Z) * (1e6 / (1e6 + Rw));
}
static cd outStage(cd s) { double Rl = 1.0 / (1.0 / 100e3 + 1.0 / 1e6); return Rl / (Rl + 470.0 + 1.0 / (s * 1e-6)); }
static cd deByHand(double f, cd ySources) {   // OUT per amp into SUM
    cd s(0, 2 * M_PI * f), Zf = zfDe(s); return -Zf / (1.0 + (1.0 + Zf * ySources) / opA(s)) * outStage(s);
}

template <class E> static void runEngine(E &e, std::vector<float> &buf, int block = 208) {
    for (size_t i = 0; i < buf.size(); i += block) { int n = (int)std::min<size_t>(block, buf.size() - i); e.process(&buf[i], &buf[i], n); }
}
static std::vector<float> sine(double f, double amp, double secs, int fs) {
    std::vector<float> x((size_t)(secs * fs)); for (size_t i = 0; i < x.size(); i++) x[i] = (float)(amp * std::sin(2 * M_PI * f * i / fs)); return x;
}

// ================= checks =================
static void testFront() {
    printf("\n== input buffer + pre-emphasis (IC1a) ==\n");
    ref::Front F; double fs = 48000; F.settle(1 / fs); mna::Circuit &c = F.c;
    printf("  DC: VR %.3f  Q1 b %.3f e %.3f  IC1a out %.3f  (%d unknowns)\n", c.V("VR"), c.V("B1"), c.V("E1"), c.V("PRE"), c.N());
    check("VR from R27 / VR3 / R28 (4k7, 10k at mid, 4k7) on 9 V", c.V("VR"), 4.5, 0.005);
    {   // Q1 follower: Vb = VR - Ib * 470k, Ve = Vb - Vbe, Ie = Ve / 10k
        double ie = 3.9e-4;
        for (int i = 0; i < 200; i++) { double ic = ie * kBetaQ732 / (kBetaQ732 + 1), vb = 4.5 - ie / (kBetaQ732 + 1) * 470e3; ie = (vb - mna::VT * std::log(ic / kIsQ732 + 1)) / 10e3; }
        check("Q1 emitter (follower, R2 470k bias, R3 10k)", c.V("E1"), ie * 10e3, 0.005);
    }
    check("IC1a output sits at VR (DC gain through C2 = 0)", c.V("PRE"), c.V("VR"), 0.005);
    for (double f : {60.0, 410.0, 1000.0, 2341.0, 6000.0, 15000.0}) {
        ref::Front q; q.settle(1 / fs); double w = 2 * M_PI * f, t = 0; long warm = (long)(fs * 0.4), meas = (long)(fs * std::ceil(0.1 * f) / f);
        LockIn a, b;
        for (long i = 0; i < warm + meas; i++) { t += 1 / fs; q.in->Vv = 0.01 * std::sin(w * t); q.c.step();
            if (i >= warm) { a.add(q.c.V("n2") - q.c.V("VR"), w * t); b.add(q.c.V("PRE") - q.c.V("VR"), w * t); } }
        char l[96]; snprintf(l, 96, "pre-emphasis |PRE / C2 side| at %5.0f Hz (hand: shelf + C4 + 4558)", f);
        check(l, std::abs(b.val() / a.val()), std::abs(preByHand(warp(f, fs))), 0.01);
    }
    printf("  [ES] says 0 dB low and x5.7 (+15.1 dB) high: the shelf formula R6/R4 = %.2f, R6/(R4||R5) = %.2f\n", 47e3 / 47e3, 47e3 / (47e3 * 10e3 / 57e3));
    check("[ES] low-shelf gain (60 Hz) = 1 (0 dB)", std::abs(preByHand(60)), 1.0, 0.02);
    check("[ES] high-shelf gain, C4 taken out = R6/(R4||R5) = 5.7", std::abs(-47e3 / (1.0 / (1.0 / 47e3 + 1.0 / (10e3 + 1.0 / (cd(0, 2 * M_PI * 2e5) * 6.8e-9))))), 5.7, 0.01);
}

static void testFilters() {
    printf("\n== anti-aliasing and reconstruction filters (exact 4-state systems from the parts) ==\n");
    for (int which = 0; which < 2; which++) {
        const SKParts &p = which ? kRecon : kAntiAlias; const char *nm = which ? "reconstruction" : "anti-aliasing";
        SKFilter F; F.build(p, 1 / 192000.0); Follower fo = followerAt(p);
        printf("  %s: Q%d emitter current %.3f mA, follower gain %.4f, r_pi %.1fk\n", nm, which ? 3 : 2, fo.ie * 1e3, fo.g, fo.rpi / 1e3);
        for (double f : {30.0, 300.0, 3000.0, 7000.0, 15000.0, 40000.0, 110000.0}) {
            char l[96]; snprintf(l, 96, "%s |H| at %6.0f Hz vs hybrid-pi nodal analysis", nm, f);
            check(l, std::abs(F.response(f)), std::abs(skByHand(p, f)), 0.02);
        }
        auto split = [](const SKFilter &G, double &hp, double &re, double &pair) {
            auto r = poles(G); std::sort(r.begin(), r.end(), [](cd a, cd b) { return std::abs(a) < std::abs(b); });
            hp = std::abs(r[0]); re = pair = 0;
            for (int i = 1; i < 4; i++) { if (std::fabs(r[i].imag()) < 1e-3 * std::abs(r[i])) re = std::abs(r[i]); else pair = std::abs(r[i]); }
        };
        double hp, lpReal, lpPair, h2, iReal, iPair; split(F, hp, lpReal, lpPair);
        // ES's 6.6 / 6.9 kHz are the bare Sallen-Key (R 10k x3, 3n3, 8n2, 470p) driven from a perfect source into a
        // perfect follower: take the coupling cap and its resistor out of ours and it must land on them
        SKParts bare = p; bare.Cin = 1.0; bare.Rb = 1e15; SKFilter I; I.build(bare, 1 / 192000.0); split(I, h2, iReal, iPair);
        char l[96];
        snprintf(l, 96, "[ES] %s, bare Sallen-Key: real pole 6.6 kHz", nm); check(l, iReal, 6600, 0.02);
        snprintf(l, 96, "[ES] %s, bare Sallen-Key: complex pair 6.9 kHz", nm); check(l, iPair, 6900, 0.02);
        printf("  with its coupling cap and Q%d's real input in place: %.0f Hz and a pair at %.0f Hz\n", which ? 3 : 2, lpReal, lpPair);
        double esHp = which ? 14.6 : 48.2;
        snprintf(l, 96, "[ES] %s high-pass %.1f Hz (ES leaves out Q%d's input)", nm, esHp, which ? 3 : 2); check(l, hp, esHp, 0.12);
        // the stepping: a tick of the exact system against the series Gamma(T) the BBD side uses
        double g[4]; F.gamma(F.T, g); double e = 0, m = 0; for (int i = 0; i < 4; i++) { e = std::max(e, std::fabs(g[i] - F.GT[i])); m = std::max(m, std::fabs(F.GT[i])); }
        std::vector<double> Mv(25, 0.0); for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) Mv[i * 5 + j] = F.A[i * 4 + j] * F.T; Mv[i * 5 + 4] = F.B[i] * F.T; }
        auto E = expm(Mv, 5); double e2 = 0; for (int i = 0; i < 4; i++) e2 = std::max(e2, std::fabs(E[i * 5 + 4] - F.GT[i]));
        snprintf(l, 96, "%s held-step response over one tick: series vs matrix exponential", nm);
        check(l, 1 + e2 / m, 1.0, 1e-6);
    }
}

static void testLfo() {
    printf("\n== LFO (IC2 TL022: Schmitt trigger + integrator) ==\n");
    double fs = 48000, dt = 8 / fs;
    auto run = [&](double rate, double &amp) {
        ref::Lfo l(rate, 0.5); l.settle(dt); double t = 0, first = -1, last = -1, prev = l.c.v(l.sq) - l.c.v(l.vr), hi = -9, lo = 9; int n = 0;
        while (t < 30 && n < 25) { l.c.step(); t += dt; double v = l.c.v(l.sq) - l.c.v(l.vr), tr = l.c.v(l.tri) - l.c.v(l.vr);
            if (t > 4) { hi = std::max(hi, tr); lo = std::min(lo, tr); }
            if (prev < 0 && v >= 0 && t > 4) { if (first < 0) first = t; else { last = t; n++; } } prev = v; }
        amp = (hi - lo) / 2; return n / (last - first);
    };
    double amp, fmax = run(1.0, amp), fFormula = 47e3 / (4 * 0.1e-6 * 33e3 * 1e6);
    check("[ES] LFO at full Rate: R30 / (4 C19 R29 R32) (ES prints 3.5 Hz)", fmax, fFormula, 0.05);
    check("triangle amplitude = square swing x R29 / R30", amp, (kTLhi - 4.5) * 33e3 / 47e3, 0.03);
    double amp0, fmin = run(0.0, amp0);
    check("LFO at no Rate: same, x R31 / (R31 + VR1) = 1/11", fmin, fFormula * 10e3 / 110e3, 0.05);
}

template <class Engine> static double depthSweep(double depth, const ClockTable *tab, double &lo, double &hi) {
    Engine e; if constexpr (std::is_same_v<Engine, ref::Engine>) e.table = tab; e.noise = false; e.set(kRate, 100); e.set(kDepth, (float)(depth * 100)); e.prepare(48000, 208);
    std::vector<float> b(208, 0.0f); lo = 1e12; hi = 0; double sum = 0; int n = 0;
    for (int k = 0; k < 48000 * 4 / 208; k++) { std::fill(b.begin(), b.end(), 0.0f); e.process(b.data(), b.data(), 208);
        if (k > 48000 / 208) { lo = std::min(lo, e.lastFcp); hi = std::max(hi, e.lastFcp); sum += e.lastFcp; n++; } }
    return sum / n;
}

template <class Engine> static void testClock(const ClockTable &tab, bool asControl) {
    if (!asControl && std::is_same_v<Engine, ref::Engine>) {
        printf("\n== MN3101 clock (oscillator simulated part by part at 5 ns) ==\n");
        printf("  Q4 emitter -> clock: "); for (int i = 0; i < tab.n; i += 5) printf("%.1f V %.1f kHz  ", tab.v0 + i * tab.dv, tab.f[i] / 2e3); printf("\n");
        ref::ClockOsc o; double worst = 0;
        for (double v : {1.3, 2.5, 3.7, 4.9, 6.1}) worst = std::max(worst, std::fabs(tab(v) / o.frequency(v) - 1));
        check("table between its points vs the oscillator simulated there", 1 + worst, 1.0, 0.005);
    }
    double lo, hi, f0 = depthSweep<Engine>(0.0, &tab, lo, hi);
    bool okA = check("[F3D] clock at Depth 0: ~110 kHz", f0, 110e3, 0.10, asControl);
    if (asControl) { control("clock with R38 150k -> 100k (Depth 0 vs [F3D])", okA); return; }
    printf("  delay at Depth 0 = 512 / %.1f kHz = %.2f ms   ([U2]'s unit: 148-152 kHz, 3.36-3.45 ms)\n", f0 / 1e3, 512 / f0 * 1e3);
    depthSweep<Engine>(0.5, &tab, lo, hi);
    check("[F3D] half Depth: lowest clock ~100 kHz", lo, 100e3, 0.10);
    check("[F3D] half Depth: highest clock ~128 kHz", hi, 128e3, 0.10);
    printf("  half Depth: %.1f-%.1f kHz = %.2f-%.2f ms   ([U2]: 128-185 kHz)\n", lo / 1e3, hi / 1e3, 512 / hi * 1e3, 512 / lo * 1e3);
    depthSweep<Engine>(1.0, &tab, lo, hi);
    printf("  full Depth: %.1f-%.1f kHz = %.2f-%.2f ms   ([U2]: 113-233 kHz, 2.19-4.53 ms)\n", lo / 1e3, hi / 1e3, 512 / hi * 1e3, 512 / lo * 1e3);
}

// wet / dry at f through the whole pedal: the BBD delay, the filters, the mix. Returns whether it matched.
template <class Engine> static bool wetOverDry(int stages, double f, bool quiet) {
    double fs = 48000; Engine probe; probe.noise = false; probe.set(kDepth, 0); probe.prepare(fs, 208);
    std::vector<float> z(208, 0.f); for (int k = 0; k < 40; k++) probe.process(z.data(), z.data(), 208);
    double fcp = probe.lastFcp;
    cd y[2];
    for (int w = 0; w < 2; w++) {
        Engine e; e.noise = false; e.holdFcp = fcp; e.stages = stages; e.set(kDepth, 0); (w ? e.wetOnly : e.dryOnly) = true; e.prepare(fs, 208);
        auto x = sine(f, 0.05, 1.5, (int)fs); runEngine(e, x);
        LockIn L; long warm = (long)(fs * 0.5); long n = x.size() - warm; n -= n % (long)(fs / std::gcd((long)fs, (long)f));
        for (long i = warm; i < warm + n; i++) L.add(x[i], 2 * M_PI * f * i / fs);
        y[w] = L.val();
    }
    double Tc = 1 / fcp, tau = 512 * Tc + Tc / 2, wv = 2 * M_PI * f, x = M_PI * f * Tc;
    cd s(0, wv), want = (cd)(std::sin(x) / x) * std::exp(cd(0, -wv * tau)) * probe.bucket().antiAlias().response(f) * probe.bucket().recon().response(f) * ywet(s) * 47e3;
    cd got = y[1] / y[0];
    double dPh = std::arg(got / want);                 // phase error, as a time error
    char l[110];
    snprintf(l, 110, "wet / dry at %.0f Hz: |ratio| (BBD gain 1, R22 = R21 50/50 mix, filters)", f);
    bool a = check(l, std::abs(got), std::abs(want), 0.02, quiet);
    snprintf(l, 110, "wet delay at %.0f Hz = 512 clock periods + filters (%.3f ms), error in us", f, tau * 1e3);
    bool b = check(l, 1 + std::fabs(dPh / wv) * 1e6, 1.0, 2.0, quiet);   // within 2 us (the clock period is ~9 us)
    if (!quiet) printf("  (clock held at %.1f kHz; measured phase error %.2f us)\n", fcp / 1e3, dPh / wv * 1e6);
    return a && b;
}

template <class Engine> static void testDelay() {
    printf("\n== the BBD delay and the mix, through the whole pedal ==\n");
    for (double f : {150.0, 600.0, 2000.0}) wetOverDry<Engine>(kStages, f, false);
    control("BBD with 800 stages instead of 1024 (wet delay)", wetOverDry<Engine>(800, 600.0, true));
}

template <class Engine> static void testDry() {
    printf("\n== dry path: pre-emphasis x de-emphasis = flat ==\n");
    double fs = 48000;
    for (double f : {200.0, 1000.0, 3000.0, 8000.0}) {
        Engine e; e.noise = false; e.dryOnly = true; e.prepare(fs, 208);
        auto x = sine(f, 0.05, 1.0, (int)fs), in = x; runEngine(e, x);
        LockIn a, b; long warm = (long)(fs * 0.5); int lat = e.latency();
        for (long i = warm; i < (long)x.size(); i++) { a.add(in[i - lat], 2 * M_PI * f * i / fs); b.add(x[i], 2 * M_PI * f * i / fs); }
        double fw = warp(f, fs); cd s(0, 2 * M_PI * fw), want = frontByHand(fw) * preByHand(fw) * (1.0 / 47e3) * deByHand(fw, 1.0 / 47e3 + ywet(s));
        char l[96]; snprintf(l, 96, "dry gain at %5.0f Hz vs buffer + both shelves by hand (%+.2f dB)", f, 20 * std::log10(std::abs(b.val() / a.val())));
        check(l, std::abs(b.val() / a.val()), std::abs(want), 0.015);
    }
}

template <class Engine> static bool images(bool skipRecon, bool quiet) {
    double fs = 48000, f = 1000; Engine probe; probe.noise = false; probe.set(kDepth, 0); probe.prepare(fs, 208);
    std::vector<float> z(208, 0.f); for (int k = 0; k < 40; k++) probe.process(z.data(), z.data(), 208);
    double fcp = probe.lastFcp;
    Engine e; e.noise = false; e.holdFcp = fcp; e.skipRecon = skipRecon; e.prepare(fs, 208);
    std::vector<double> tap; e.tapRecon = &tap;
    auto x = sine(f, 0.05, 1.0, (int)fs), y = x; runEngine(e, y);
    double fi = e.bucket().sampleRateInternal(), fimg = fcp - f, fal = std::fmod(fimg, fi); if (fal > fi / 2) fal = fi - fal;
    LockIn a, b; long start = (long)(0.4 * fi), n = tap.size() - start;
    for (long i = start; i < (long)tap.size(); i++) { double wn = 0.5 - 0.5 * std::cos(2 * M_PI * (i - start) / n);
        a.add(tap[i], 2 * M_PI * f * i / fi, wn); b.add(tap[i], 2 * M_PI * fal * i / fi, wn); }
    auto sinc = [](double u) { return std::sin(M_PI * u) / (M_PI * u); };
    const SKFilter &R = probe.bucket().recon();
    double want = std::abs(R.response(fimg)) * std::fabs(sinc(fimg / fcp)) / (std::abs(R.response(f)) * std::fabs(sinc(f / fcp)));
    double got = std::abs(b.val()) / std::abs(a.val());
    char l[110]; snprintf(l, 110, "clock image at %.1f kHz (fcp - 1 kHz) under the tone: %.1f dB", fimg / 1e3, 20 * std::log10(got));
    bool ok = check(l, got, want, 0.12, quiet);
    if (!quiet) {
        // in-band: the host-rate output minus the tone and its first harmonics
        long s0 = (long)(0.5 * fs), m = y.size() - s0; m -= m % 48;
        double res = 0, tone = 0; cd c[4];
        for (int h = 1; h <= 3; h++) { LockIn L; for (long i = s0; i < s0 + m; i++) L.add(y[i], 2 * M_PI * f * h * i / fs); c[h] = L.val(); }
        for (long i = s0; i < s0 + m; i++) { double v = y[i]; for (int h = 1; h <= 3; h++) v -= std::abs(c[h]) * std::sin(2 * M_PI * f * h * i / fs + std::arg(c[h])); res += v * v; }
        tone = std::abs(c[1]) / std::sqrt(2.0); res = std::sqrt(res / m);
        double dB = 20 * std::log10(res / tone);
        printf("  everything in the audio band but the tone and 2 harmonics: %.1f dB under the tone\n", dB);
        if (!(dB < -90)) { printf("  in-band aliasing from the simulation itself FAIL\n"); fails++; } else printf("  (no aliasing of the clock into the audio band: ok)\n");
    }
    return ok;
}
template <class Engine> static void testImages() {
    printf("\n== BBD clock images (sampling + hold + reconstruction), noise off ==\n");
    images<Engine>(false, false);
    control("reconstruction filter left out (image level)", images<Engine>(true, true));
}

template <class Engine> static void testNoiseThd() {
    printf("\n== MN3007 hiss and distortion ==\n");
    double fs = 48000;
    Engine probe; probe.noise = false; probe.set(kDepth, 0); probe.prepare(fs, 208);
    std::vector<float> z(208, 0.f); for (int k = 0; k < 40; k++) probe.process(z.data(), z.data(), 208);
    double fcp = probe.lastFcp; const SKFilter &R = probe.bucket().recon();
    {   // hiss: silence in, the BBD's noise through the reconstruction filter, the wet branch and the de-emphasis
        Engine e; e.holdFcp = fcp; e.prepare(fs, 208);
        std::vector<float> y((size_t)(4 * fs), 0.0f); runEngine(e, y);
        double m = 0, v = 0; long s0 = (long)fs; for (long i = s0; i < (long)y.size(); i++) m += y[i]; m /= (y.size() - s0);
        for (long i = s0; i < (long)y.size(); i++) v += (y[i] - m) * (y[i] - m); v = std::sqrt(v / (y.size() - s0));
        double dens = std::pow(e.bucket().noiseVrms(), 2) / 20e3, want = 0, flat = 0, df = 5;
        for (double f = df / 2; f < 0.45 * fs; f += df) {
            double fw = warp(f, fs); cd s(0, 2 * M_PI * fw); double x = f / fcp, sc = std::sin(M_PI * x) / (M_PI * x);
            double g = std::norm(R.response(f)) * sc * sc * std::norm(ywet(s));
            want += dens * g * std::norm(deByHand(fw, 1.0 / 47e3 + ywet(s))) * df;
            flat += dens * g * std::norm(-47e3 * outStage(s)) * df;
        }
        want = std::sqrt(want); flat = std::sqrt(flat);
        printf("  BBD noise %.1f uV in 20 kHz ([ES] MN3007 S/N 80 dB re 0.78 Vrms); pedal output hiss %.1f uV = %.1f dBV\n",
               e.bucket().noiseVrms() * 1e6, v * 1e6, 20 * std::log10(v));
        check("output hiss vs the noise through the filters and de-emphasis by hand", v, want, 0.10);
        printf("  the de-emphasis takes %.1f dB of hiss off (without it: %.1f uV)\n", 20 * std::log10(flat / want), flat * 1e6);
    }
    {   // THD: the BBD input at 0.78 Vrms -> 0.5 % second harmonic, measured on the wet output
        double f = 500; cd pre = frontByHand(warp(f, fs)) * preByHand(warp(f, fs)) * probe.bucket().antiAlias().response(f);
        double inAmp = 0.78 * std::sqrt(2.0) / std::abs(pre);
        cd h1[2], h2[2];                                          // with and without the BBD's own distortion
        for (int on = 0; on < 2; on++) {
            Engine e; e.noise = false; e.holdFcp = fcp; e.wetOnly = true; e.bbdThd = on; e.prepare(fs, 208);
            auto x = sine(f, inAmp, 1.2, (int)fs); runEngine(e, x);
            LockIn a, b; for (long i = (long)(0.5 * fs); i < (long)x.size(); i++) { a.add(x[i], 2 * M_PI * f * i / fs); b.add(x[i], 2 * M_PI * 2 * f * i / fs); }
            h1[on] = a.val(); h2[on] = b.val();
        }
        printf("  (the input buffer and op-amps alone leave %.3f %% second harmonic on the wet output; the BBD's is the difference)\n", 100 * std::abs(h2[0] / h1[0]));
        cd s1(0, 2 * M_PI * f), s2(0, 4 * M_PI * f);
        double post = std::abs(R.response(2 * f) * ywet(s2) * deByHand(2 * f, 1.0 / 47e3 + ywet(s2))) / std::abs(R.response(f) * ywet(s1) * deByHand(f, 1.0 / 47e3 + ywet(s1)));
        double sc1 = std::sin(M_PI * f / fcp) / (M_PI * f / fcp), sc2 = std::sin(2 * M_PI * f / fcp) / (2 * M_PI * f / fcp);
        printf("  (guitar in at %.2f V peak puts 0.78 Vrms on the BBD at %.0f Hz)\n", inAmp, f);
        check("[ES] MN3007 THD 0.5 % at 0.78 Vrms (2nd harmonic, through the output filters)", std::abs(h2[1] - h2[0]) / std::abs(h1[1]), kBBDthd * post * sc2 / sc1, 0.05);
    }
}

// ================= the light engine (the plugin) against the reference =================
// the LFO's frequency and the triangle's half swing, read off the light engine's own state over a run of silence
static double lightLfo(double rate, double &amp) {
    ce2::Engine e; e.noise = false; e.set(kRate, (float)(rate * 100)); e.prepare(48000, 208);
    std::vector<float> b(8, 0.0f); double t = 0, first = -1, last = -1, hi = -9, lo = 9; int n = 0; bool prev = e.lfoState().sqHigh;
    while (t < 30 && n < 25) {
        std::fill(b.begin(), b.end(), 0.0f); e.process(b.data(), b.data(), 8); t += 8 / 48000.0;
        const ce2::Lfo &l = e.lfoState();
        if (t > 4) { hi = std::max(hi, l.tri); lo = std::min(lo, l.tri); }
        if (!prev && l.sqHigh && t > 4) { if (first < 0) first = t; else { last = t; n++; } }
        prev = l.sqHigh;
    }
    amp = (hi - lo) / 2; return n / (last - first);
}
// the two engines on the same input with the clock held: the difference, relative to the reference's output (RMS)
static double againstRef(const std::vector<float> &in, double fcp, int lightStages = kStages) {
    ref::Engine r; r.noise = false; r.holdFcp = fcp; r.prepare(48000, 208);
    ce2::Engine l; l.noise = false; l.holdFcp = fcp; l.stages = lightStages; l.prepare(48000, 208);
    std::vector<float> yr = in, yl = in; runEngine(r, yr); runEngine(l, yl);
    double d = 0, e = 0; for (size_t i = 24000; i < in.size(); i++) { d += (yl[i] - yr[i]) * (yl[i] - yr[i]); e += yr[i] * yr[i]; }
    return std::sqrt(d / e);
}

static void testLight() {
    printf("\n== the plugin's light engine: no circuit solved per sample (FrostSuite/SUITE.md) ==\n");
    {   // the clock table it carries = the oscillator simulated part by part
        auto worst = [](const ClockTable &a, const ClockTable &b) { double w = 0; for (int i = 0; i < ClockTable::n; i++) w = std::max(w, std::fabs(a.f[i] / b.f[i] - 1)); return w; };
        check("kClock in src/ce2.hpp vs the clock simulated now (largest relative difference + 1)", 1 + worst(kClock, ref::simClock()), 1.0, 1e-12);
        ClockTable broken = ref::simulateClock(100e3);
        control("kClock vs a clock simulated with R38 100k", check("", 1 + worst(kClock, broken), 1.0, 1e-12, true));
    }
    {   // LFO: closed form against the formula ES prints and the solver's Schmitt trigger + integrator
        double amp, f1 = lightLfo(1.0, amp), amp0, f0 = lightLfo(0.0, amp0), fFormula = kR30 / (4 * kC19 * kR29 * kR32);
        check("[ES] LFO at full Rate: R30 / (4 C19 R29 R32)", f1, fFormula, 0.02);
        check("LFO at full Rate vs the solver's (3.58 Hz)", f1, 3.5806, 0.02);
        check("LFO at no Rate vs the solver's (0.319 Hz)", f0, 0.31866, 0.02);
        check("triangle half swing vs the solver's (2.42 V)", amp, 2.4186, 0.03);
    }
    {   // the clock's sweep: Q4 and C21 in closed form against the solver's LFO
        for (double d : {0.0, 0.5, 1.0}) {
            double rl, rh, ll, lh; depthSweep<ref::Engine>(d, nullptr, rl, rh); depthSweep<ce2::Engine>(d, nullptr, ll, lh);
            char l[96];
            snprintf(l, 96, "Depth %3.0f %%: lowest clock vs the solver's (%.1f kHz)", d * 100, rl / 1e3); check(l, ll, rl, 0.015);
            snprintf(l, 96, "Depth %3.0f %%: highest clock vs the solver's (%.1f kHz)", d * 100, rh / 1e3); check(l, lh, rh, 0.015);
        }
    }
    {   // the whole signal path, the clock held alike: a chord of plucks, at an everyday level and hard enough to clip
        double fs = 48000; std::vector<float> x((size_t)(2.5 * fs));
        double fr[3] = {196, 247, 330};
        for (size_t i = 0; i < x.size(); i++) { double t = i / fs, v = 0;
            for (int k = 0; k < 3; k++) { double tk = std::fmod(t + 0.13 * k, 0.6); for (int h = 1; h <= 6; h++) v += std::exp(-tk * (3 + h)) * std::sin(2 * M_PI * fr[k] * h * tk) / h; }
            x[i] = (float)v; }
        double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
        for (double level : {0.3, 2.0}) {
            std::vector<float> in = x; for (auto &v : in) v = (float)(v * level / pk);
            double e = againstRef(in, 109000);
            char l[110]; snprintf(l, 110, "output vs the solver's, plucks at %.1f V peak%s: RMS difference %.1f dB down",
                                  level, level > 1 ? " (IC1a clips)" : "", 20 * std::log10(e));
            check(l, 1 + e, 1.0, level > 1 ? 0.10 : 0.02);
        }
        std::vector<float> in = x; for (auto &v : in) v = (float)(v * 0.3 / pk);
        control("light engine built with 800 stages, graded against the solver's 1024", check("", 1 + againstRef(in, 109000, 800), 1.0, 0.02, true));
    }
}

// the hiss's Box-Muller uses src/ce2.hpp's own log and sin/cos (no libm call in the audio path): they must match libm's
static double hissMathError(bool brokenQuadrant) {
    std::mt19937_64 g(5); double worst = 0;
    for (int i = 0; i < 2000000; i++) {
        double a = ((g() >> 11) + 0.5) * (1.0 / 9007199254740992.0), b = ((g() >> 11) + 0.5) * (1.0 / 9007199254740992.0);
        if (i % 997 == 0) a = std::ldexp(a, -(i % 54));                    // the far tail too, down to 2^-54
        double l = std::log(a); worst = std::max(worst, std::fabs(Bucket::lnUnit(a) - l) / std::fabs(l));
        double sn, cs; Bucket::sinCos2Pi(brokenQuadrant ? std::fmod(b + 0.25, 1.0) : b, sn, cs);
        worst = std::max({worst, std::fabs(sn - std::sin(2 * M_PI * b)), std::fabs(cs - std::cos(2 * M_PI * b))});
    }
    return worst;
}
static void testHissMath() {
    printf("\n== the hiss's own log and sin/cos against libm ==\n");
    check("worst error of ln, sin, cos (+ 1; under 1e-14, ~45 ulp)", 1 + hissMathError(false), 1.0, 1e-14);
    control("sin/cos a quarter turn off", check("", 1 + hissMathError(true), 1.0, 1e-14, true));
}

static void testRealtime() {
    printf("\n== real time, the light engine (FL hands 2-208 samples at a time) ==\n");
    double fs = 48000; std::mt19937 rng(7);
    auto x = sine(196, 0.3, 10.0, (int)fs); for (size_t i = 0; i < x.size(); i++) x[i] += (float)(0.1 * std::sin(2 * M_PI * 659 * i / fs));
    ce2::Engine a; a.prepare(fs, 208); ce2::Engine b; b.prepare(fs, 208);
    std::vector<float> ya = x, yb = x;
    // the best of three runs: a shared machine only ever ADDS time, so the fastest run is the engine's own cost
    double secs = 1e9;
    for (int run = 0; run < 3; run++) {
        ce2::Engine t; t.prepare(fs, 208); std::vector<float> yt = x; std::mt19937 r2(7);
        size_t i = 0; auto t0 = std::chrono::steady_clock::now();
        while (i < yt.size()) { int n = std::min<int>(2 + r2() % 207, (int)(yt.size() - i)); t.process(&yt[i], &yt[i], n); i += n; }
        secs = std::min(secs, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    size_t i = 0;
    while (i < ya.size()) { int n = std::min<int>(2 + rng() % 207, (int)(ya.size() - i)); a.process(&ya[i], &ya[i], n); i += n; }
    runEngine(b, yb, 208);
    double diff = 0; for (size_t k = 0; k < ya.size(); k++) diff = std::max(diff, (double)std::fabs(ya[k] - yb[k]));
    printf("  10 s of guitar at 48 kHz in %.3f s (best of 3): %.2f %% of one core (2-208-sample slices)\n", secs, 100 * secs / 10);
    if (!(secs / 10 < 0.01)) { printf("  over the suite's 1 %% budget for a pedal FAIL\n"); fails++; } else printf("  within the suite's 1 %% budget for a pedal: ok\n");
    check("random 2-208 slices give the same samples as 208 at a time (max diff + 1)", 1 + diff, 1.0, 0.0);
    double pk = 0; for (float v : ya) pk = std::max(pk, (double)std::fabs(v));
    printf("  output peak %.3f V for 0.4 V in (dry + wet at 50/50: louder than the dry alone)\n", pk);
    // knobs turned while it plays: no allocation path to test here, but the output must stay finite and bounded
    ce2::Engine c; c.prepare(fs, 208); std::vector<float> z = x; double worst = 0;
    for (size_t k = 0; k < z.size(); k += 208) { c.set(kRate, (float)(rng() % 101)); c.set(kDepth, (float)(rng() % 101));
        int n = (int)std::min<size_t>(208, z.size() - k); c.process(&z[k], &z[k], n); for (int j = 0; j < n; j++) worst = std::max(worst, (double)std::fabs(z[k + j])); }
    check("knobs moved every buffer: output stays finite and under 4 V (peak / 4 V < 1)", std::isfinite(worst) && worst < 4 ? 1.0 : 2.0, 1.0, 0.0);
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "test") {
        auto t0 = std::chrono::steady_clock::now();
        printf("######## the circuit, part by part (tools/ce2ref.hpp) ########\n");
        testFront(); testFilters(); testLfo();
        testClock<ref::Engine>(ref::simClock(), false);
        { ClockTable broken = ref::simulateClock(100e3); testClock<ref::Engine>(broken, true); }
        testDry<ref::Engine>(); testDelay<ref::Engine>(); testImages<ref::Engine>(); testNoiseThd<ref::Engine>();
        printf("\n######## the plugin's light engine (src/ce2.hpp) ########\n");
        idealOps = true;
        printf("\n== [F3D] clock sweep ==\n");
        testClock<ce2::Engine>(kClock, false);
        testDry<ce2::Engine>(); testDelay<ce2::Engine>(); testImages<ce2::Engine>(); testNoiseThd<ce2::Engine>();
        testLight(); testHissMath(); testRealtime();
        printf("\n%d failed  (%.1f s)\n", fails, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        return fails ? 1 : 0;
    }
    if (mode == "table") {                                  // src/ce2.hpp's kClock, from the part-by-part simulation
        auto t = ref::simulateClock();
        for (int i = 0; i < ClockTable::n; i++) printf("    %.17g,%s", t.f[i], (i % 4 == 3) ? "\n" : "");
        printf("\n"); return 0;
    }
    if (mode == "render" && argc >= 4) {
        std::map<std::string, double> kv{{"rate", 50}, {"depth", 50}, {"inpeak", 0.5}};
        for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto e = a.find('='); kv[a.substr(0, e)] = atof(a.c_str() + e + 1); }
        auto w = audio::readWav(argv[2]); double pk = 0; for (float v : w.mono) pk = std::max(pk, (double)std::fabs(v));
        ce2::Engine e; e.set(kRate, (float)kv["rate"]); e.set(kDepth, (float)kv["depth"]); e.prepare(w.rate, 208);
        std::vector<float> y = w.mono; for (auto &v : y) v = (float)(v * kv["inpeak"] / pk);
        y.resize(y.size() + e.latency(), 0.0f);
        auto t0 = std::chrono::steady_clock::now(); runEngine(e, y);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        y.erase(y.begin(), y.begin() + e.latency());
        double op = 0; for (float v : y) op = std::max(op, (double)std::fabs(v));
        printf("rendered %.1f s in %.2f s; output peak %.3f V (written as volts, 1 V = full scale)\n", w.mono.size() / (double)w.rate, secs, op);
        audio::writeWav(argv[3], y, w.rate);
        return 0;
    }
    fprintf(stderr, "usage: ce2test test | table | render in.wav out.wav [rate= depth= inpeak=]\n");
    return 2;
}
