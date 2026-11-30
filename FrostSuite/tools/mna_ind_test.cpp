// Checks mna::Ind (PedalCircuits/src/mna.hpp) against closed-form answers, with a control that must fail.
//   clang++ -std=c++17 -O2 mna_ind_test.cpp -o mna_ind_test && ./mna_ind_test
// 1. RL step: 1 V through 100 ohm into 10 mH -> i(t) = 10 mA (1 - e^(-t/100us)), trapezoidal and backward Euler.
// 2. The same with the 100 ohm as the inductor's own winding resistance (R argument) -> the same curve.
// 3. Series LC ringing: 0.5 H with 10 nF -> 2250.8 Hz, read from zero crossings.
// Trapezoidal stepping meets a source that jumps at t=0 half a step late (it averages the 0 V before the jump), so
// its answer is graded against the closed form shifted by dt/2; backward Euler is graded unshifted.
// Control: the check is run again against an answer with L 10% off and must FAIL.
#include "../../PedalCircuits/src/mna.hpp"
#include <cmath>
#include <cstdio>

using namespace mna;
static int fails = 0;
static void ok(bool c, const char *what) { std::printf("%s  %s\n", c ? "ok  " : "FAIL", what); if (!c) fails++; }

// worst relative error of the RL current vs the closed form, for inductance Lsim simulated and Lref expected
static double rl(double Lsim, double Lref, bool windingR, bool be) {
    Circuit c; c.dt = 1e-6; c.be = be;
    auto *v = new VSrc(c, "in", "0", 1.0);
    Ind *l;
    c.parts.push_back(v);
    if (windingR) { l = new Ind(c, "in", "0", Lsim, 100.0); c.parts.push_back(l); }
    else { c.parts.push_back(new Res(c, "in", "m", 100.0)); l = new Ind(c, "m", "0", Lsim); c.parts.push_back(l); }
    c.finalize();
    double worst = 0, tau = Lref / 100.0;
    for (int i = 1; i <= 500; i++) {
        c.step();
        double t = i * c.dt - (be ? 0 : c.dt / 2), want = 0.01 * (1 - std::exp(-t / tau));
        worst = std::max(worst, std::fabs(l->current() - want) / 0.01);
    }
    return worst;
}

static double lcFreq(double L, double C) {
    Circuit c; c.dt = 1.0 / 384000;
    c.parts.push_back(new VSrc(c, "in", "0", 0.0));
    c.parts.push_back(new Res(c, "in", "a", 1.0));          // a tiny series R so it rings for a long time
    auto *l = new Ind(c, "a", "b", L); c.parts.push_back(l);
    c.parts.push_back(new Cap(c, "b", "0", C));
    c.finalize();
    l->iprev = 1e-3;                                         // start it ringing with a current in the coil
    double last = 0; int crossings = 0; double first = -1, lastT = 0;
    for (int i = 1; i <= 384000 / 10; i++) {
        c.step();
        double vb = c.V("b");
        if (i > 1 && ((last < 0 && vb >= 0) || (last > 0 && vb <= 0))) {
            double t = (i - vb / (vb - last)) * c.dt;        // linear interpolation of the crossing
            if (first < 0) first = t; else { crossings++; lastT = t; }
        }
        last = vb;
    }
    return crossings / (2 * (lastT - first));
}

// (1e-6 = the solver's own Newton tolerance; it lands near 1e-8.)
// Xfmr: 1 V through 10 ohm into the primary, halves loaded by 1k and 2k. Returns the worst relative error of the
// half voltages and the primary current against the reflected-load closed form computed with ratio nRef.
static double xfmr(double nSim, double nRef, double *balance) {
    Circuit c; c.dt = 1e-5;
    c.parts.push_back(new VSrc(c, "src", "0", 1.0));
    c.parts.push_back(new Res(c, "src", "p", 10.0));
    auto *x = new Xfmr(c, "p", "0", "s1", "0", "s2", "0", nSim); c.parts.push_back(x);
    c.parts.push_back(new Res(c, "s1", "0", 1000.0));
    c.parts.push_back(new Res(c, "s2", "0", 2000.0));
    c.finalize(); c.step();
    double rin = 1.0 / (nRef * nRef * (1.0 / 1000 + 1.0 / 2000)), vp = rin / (rin + 10), vs = nRef * vp, ip = vp / rin;
    double ipSim = (1.0 - c.V("p")) / 10.0;
    double e = std::max({std::fabs(c.V("p") / vp - 1), std::fabs(c.V("s1") / vs - 1), std::fabs(c.V("s2") / vs - 1), std::fabs(ipSim / ip - 1)});
    if (balance) *balance = std::fabs(c.V("p") * ipSim - (c.V("s1") * c.V("s1") / 1000 + c.V("s2") * c.V("s2") / 2000)) / (c.V("p") * ipSim);
    return e;
}

// Centre tap: secondary ends top/bot with the tap grounded must swing in opposite phase, each n times the primary.
static double centreTap() {
    Circuit c; c.dt = 1e-5;
    c.parts.push_back(new VSrc(c, "p", "0", 1.0));
    auto *x = Xfmr::turns(c, "p", "0", "top", "ct", "ct", "bot", 930, 540); c.parts.push_back(x);
    c.parts.push_back(new Res(c, "ct", "0", 1e-3));     // the tap to ground
    c.parts.push_back(new Res(c, "top", "0", 10e3));
    c.parts.push_back(new Res(c, "bot", "0", 10e3));
    c.finalize(); c.step();
    double n = 270.0 / 930.0;
    return std::max(std::fabs(c.V("top") / n - 1), std::fabs(c.V("bot") / -n - 1));
}

int main() {
    {
        double bal = 0, ex = xfmr(270.0 / 930.0, 270.0 / 930.0, &bal), ect = centreTap(), exc = xfmr(0.32, 270.0 / 930.0, nullptr);
        std::printf("Xfmr worst error %.2e, power balance %.2e, centre tap %.2e, control (n 10%% off) %.3f\n", ex, bal, ect, exc);
        ok(ex < 1e-6, "Xfmr: half voltages and primary current match the reflected-load closed form");
        ok(bal < 1e-6, "Xfmr: power in = power out (ideal)");
        ok(ect < 1e-6, "Xfmr: centre-tapped ends swing in opposite phase, each n x the primary (Np 930, Ns 540)");
        ok(exc > 1e-3, "CONTROL: a wrong turns ratio fails the same check");
    }
    double e1 = rl(10e-3, 10e-3, false, false), e2 = rl(10e-3, 10e-3, true, false), e3 = rl(10e-3, 10e-3, false, true);
    std::printf("RL worst error: separate R %.4f%%, winding R %.4f%%, backward Euler %.4f%%\n", 100 * e1, 100 * e2, 100 * e3);
    ok(e1 < 0.001, "RL step, separate resistor, trapezoidal, within 0.1% of the closed form");
    ok(e2 < 0.001, "RL step, winding resistance inside the part, within 0.1%");
    ok(e3 < 0.01, "RL step, backward Euler (the DC settle mode), within 1%");
    double f = lcFreq(0.5, 10e-9), want = 1 / (2 * M_PI * std::sqrt(0.5 * 10e-9));
    std::printf("LC ring %.2f Hz, closed form %.2f Hz\n", f, want);
    ok(std::fabs(f / want - 1) < 0.002, "series LC rings at 1/(2 pi sqrt(LC)) within 0.2%");
    double ec = rl(11e-3, 10e-3, false, false);
    std::printf("control (simulated L 10%% off): worst error %.4f%%\n", 100 * ec);
    ok(ec >= 0.001, "CONTROL: a wrong inductance fails the same 0.1% check");
    std::printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails ? 1 : 0;
}
