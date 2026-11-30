// The Boss DS-1 Distortion -- LIGHT engine (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling
// 2026-11-22: the circuit-solver version cost 17% of a core in FL). Every number below is a part value from the
// schematic, or a bias point worked out from the parts and the device models; nothing is solved per sample.
//
// Source: "BOSS DS-1 DISTORTION (dual op-amp version)", drawn 01/2008 by Muhammad Iqbal (part values thanks to Brett
// Miller), as posted by Thermionic Studios: schematics/ds1-dual-opamp.png. Part names are that drawing's.
// The part-by-part circuit is src/ds1_circuit.hpp (offline reference): tools/ds1test.cpp checks THAT against hand math
// and grades THIS against it.
//
// How each stage runs (host rate x2 from the booster on, the stages that clip):
//   Q1 input follower    a one-pole high-pass (C1 into R2 || the follower) and the follower's gain; its output
//                        impedance and the switch JFET Q6 (250 ohm) are the source resistance of the next stage
//   Q2 booster           C2 / R4 || R5 / C3 as a state-space filter (lightnet::LinNet) into the transistor's base;
//                        the transistor (Ebers-Moll, R7 470k shunt feedback, R8 10k, R9 22, the next stage's R10 as AC
//                        load, C4 250 pF as Miller) is ONE monotonic function of the base voltage, inverted into a
//                        table when the plugin starts: each sample is a table lookup, the coupling caps' charge
//                        (bias shift when the base clamps on big notes) is the filter's state
//   C5 / R10, D8         one-pole high-pass into IC1A, D8 (1N4148 to ground) through R39 47k in closed form
//   IC1A                 follower, clipped at its output swing (0.05 V .. 7.5 V) and its slew rate (0.5 V/us)
//   IC1B                 the DIST gain stage 1 + (VR1a || C7) / (VR1b + R13 + 1/sC8): its two caps as state; when the
//                        output hits a rail (or its slew rate) the feedback caps see the clipped output, as in the part
//   R14 / C9 / D4 D5 / C10 and the tone stack, level pot, C13 and Q3's input: one state-space filter (5 caps) with the
//                        diode pair as its one nonlinear port, solved in closed form (Wright omega table)
//   Q3 output follower   its gain, then C14 / R22 into R23 || the next input (1M) as a one-pole high-pass
// Left out (as in the reference): the footswitch flip-flop, the bypass JFET, the LED, D1 and C23.
//
// Suite shape (../../FrostSuite/kit/pedal.hpp): kParams / kInfo / Engine; the FL plugin is au/DS1AU.cpp, one line.
// Parameter order and ranges are the ones his saved FL projects hold (Dist, Tone, Level, Input volts at 0 dBFS).
#pragma once
#include "lightnet.hpp"
#include "parts.hpp"
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <vector>

namespace ds1 {

enum ParamId { kDist = 0, kTone = 1, kLevel = 2, kInput = 3 };
inline constexpr frost::Param kParams[] = {
    {"Dist", 0, 100, 50, frost::Unit::Percent},
    {"Tone", 0, 100, 50, frost::Unit::Percent},
    {"Level", 0, 100, 50, frost::Unit::Percent},
    {"Input volts at 0 dBFS", 0.25f, 10.0f, 1.0f, frost::Unit::Generic},
};
inline constexpr frost::PedalInfo kInfo = {
    "DS-1 circuit", "DS1c", "DS1", kParams, std::size(kParams), frost::Io::MonoIn};

// The schematic's parts and the device models (the same numbers src/ds1_circuit.hpp builds the reference from).
namespace part {
inline constexpr double V9 = 9.0, VR = 4.4907;                   // R24/R25 10k/10k from 9 V, as loaded (reference DC)
inline constexpr double R1 = 1e3, C1 = 47e-9, R2 = 470e3, R3 = 10e3;            // input follower Q1
inline constexpr double C2 = 0.47e-6, R4 = 100e3, Rsw = 250, R5 = 1e6, C3 = 47e-9;   // into the booster; Q6 on
inline constexpr double R6 = 100e3, R7 = 470e3, C4 = 250e-12, R8 = 10e3, R9 = 22;   // booster Q2
inline constexpr double C5 = 68e-9, R10 = 100e3, R39 = 47e3;                     // into IC1A, D8
inline constexpr double Rdist = 100e3, R13 = 4.7e3, C8 = 0.47e-6, C7 = 100e-12;  // IC1B gain network (VR1 100kB)
inline constexpr double R14 = 2.2e3, C9 = 0.47e-6, C10 = 10e-9;                  // clipper
inline constexpr double R16 = 6.8e3, C12 = 100e-9, C11 = 22e-9, R15 = 2.2e3, R17 = 6.8e3, Rtone = 20e3;   // tone (VR3 20kB)
inline constexpr double Rlevel = 100e3, R18 = 10e3, R19 = 1e6, C13 = 47e-9, R20 = 1e6;                   // level (VR2 100kB)
inline constexpr double R21 = 10e3, R22 = 1e3, C14 = 1e-6, R23 = 100e3, Rnext = 1e6;                     // output
inline constexpr double Rvr = 5e3, C15 = 47e-6;                                  // VR's source: R24 || R25, C15
// devices from the suite's one parts list (src/parts.hpp): 2SC2240 (Q1..Q3), 1N4148, M5223 / NJM2904-class op-amp
// (R40 1k from IC1B's output to 9 V lifts that output's rails)
inline constexpr double kIs = parts::k2SC2240.Is, kBf = parts::k2SC2240.Bf, kBr = parts::k2SC2240.Br, kVT = parts::kVT;
inline constexpr double kDIs = parts::k1N4148.Is, kDn = parts::k1N4148.n;
inline constexpr double kRailLo = parts::kM5223.outLo, kRailHi = parts::kM5223.outHi, kSlew = parts::kM5223.slew,
                        kRout = parts::kM5223.rout, R40 = 1e3;
inline double pos(double k) { return std::min(0.999, std::max(0.001, k)); }      // a pot's wiper, as the reference
}

// Q2, the booster, as one function of its base voltage (built once per process; no knob moves it).
// The base node's surroundings that are linear (C3 back to the source, R6 to ground) live in the state-space filter;
// what is left at the base is the current h(vb) = Ib + (vb - vc)/R7 and the collector voltage vc = g(vb), both from
// Ebers-Moll with R9 in the emitter, R8 to 9 V and R10 (through C5, an AC load) on the collector.
struct Booster {
    double vb0 = 0, vc0 = 0;                             // bias point (volts)
    std::vector<double> v, g, h;                         // AC base voltage grid, AC collector voltage, AC base current
    void transistor(double vb, double r10g, double &ve, double &vc, double &ib) const {   // Newton, warm start in ve/vc
        using namespace part;
        for (int it = 0; it < 200; it++) {
            double e1 = std::exp(std::min(80.0, (vb - ve) / kVT)), e2 = std::exp(std::min(80.0, (vb - vc) / kVT));
            double ic = kIs * (e1 - e2) - kIs / kBr * (e2 - 1), ibb = kIs / kBf * (e1 - 1) + kIs / kBr * (e2 - 1);
            double f1 = ve - R9 * (ic + ibb), f2 = (V9 - vc) / R8 - (vc - vc0) * r10g - ic - (vc - vb) / R7;
            double a11 = 1 + R9 * kIs * e1 / kVT * (1 + 1 / kBf), a12 = -R9 * kIs * e2 / kVT;
            double a21 = kIs * e1 / kVT, a22 = -1 / R8 - r10g - 1 / R7 - kIs * e2 / kVT * (1 + 1 / kBr);
            double det = a11 * a22 - a12 * a21, dve = (f1 * a22 - f2 * a12) / det, dvc = (a11 * f2 - a21 * f1) / det;
            dve = std::max(-0.05, std::min(0.05, dve)); dvc = std::max(-1.0, std::min(1.0, dvc));
            ve -= dve; vc -= dvc; ib = ibb;
            if (std::fabs(dve) < 1e-13 && std::fabs(dvc) < 1e-10) break;
        }
    }
    void build() {
        using namespace part;
        // bias: R6 to ground, R7 from the collector, no AC load (C5 blocks DC): bisect on the base voltage
        double lo = 0.3, hi = 0.8, ve = 0.01, vc = 4.0, ib = 0;
        for (int i = 0; i < 80; i++) {
            double m = 0.5 * (lo + hi); double e = 0.01, c = 4.0; transistor(m, 0.0, e, c, ib);
            double f = m / R6 + ib + (m - c) / R7;      // current leaving the base node
            (f > 0 ? hi : lo) = m; ve = e; vc = c;
        }
        vb0 = 0.5 * (lo + hi); transistor(vb0, 0.0, ve, vc, ib); vc0 = vc;
        double h0 = ib + (vb0 - vc0) / R7;               // = -vb0/R6 (the DC current R6 takes)
        // grid: fine where the transistor works, coarse where it is cut off (there everything is straight)
        std::vector<double> grid;
        for (double x = -12.0; x < -0.25; x += 0.005) grid.push_back(x);
        for (double x = -0.25; x <= 0.30; x += 2e-5) grid.push_back(x);
        // sweep outward from the bias so every Newton starts next to its answer
        size_t i0 = 0; while (i0 + 1 < grid.size() && grid[i0 + 1] <= 0) i0++;
        v = grid; g.assign(grid.size(), 0); h.assign(grid.size(), 0);
        const double r10g = 1 / R10;
        double e0 = ve, c0 = vc0;
        for (int dir : {+1, -1}) {
            double e = e0, c = c0;
            for (long i = (long)i0; i >= 0 && i < (long)grid.size(); i += dir) {
                transistor(vb0 + grid[i], r10g, e, c, ib);
                g[i] = c - vc0; h[i] = ib + (vb0 + grid[i] - c) / R7 - h0;
            }
        }
    }
};
inline const Booster &booster() { static Booster B = [] { Booster b; b.build(); return b; }(); return B; }

class Engine {
public:
    void prepare(double fs, int /*maxBlock*/) {
        using namespace part;
        fsHost = fs; const double f2 = 2 * fs, T = 1 / f2;
        os.prepare();
        // Q1: B1 = IN through C1 into R2 || the follower (beta x R3, its load beyond C2 being small); E1 = gain x B1
        double ie1, re1;
        {   // the follower's bias, as the reference test works it: Vb = VR - Ib R2, Ve = Vb - Vbe, Ie = Ve / R3
            double ie = 3.9e-4;
            for (int i = 0; i < 200; i++) { double ic = ie * kBf / (kBf + 1), vb = VR - ie / (kBf + 1) * R2, vbe = kVT * std::log(ic / kIs + 1); ie = (vb - vbe) / R3; }
            ie1 = ie; re1 = kVT / (ie * kBf / (kBf + 1));
            e1Lo = -ie * R3;                             // the emitter can fall this far before Q1 cuts off
        }
        {   // IN -R1- C1 - B1; R2 to VR (which moves: second input), the follower's input (beta x R3) to ground
            auto &n = inNet; n.clear();
            int a1 = n.node(), b1 = n.node();
            n.R(InNet::IN, a1, R1); n.C(a1, b1, C1); n.R(b1, InNet::IN2, R2); n.R(b1, InNet::GND, kBf * R3);
            n.out(b1); n.compile(fs);
            gIn = R3 / (R3 + re1);
        }
        (void)ie1;
        // booster: E1 -(Rs = Q1's output + the switch)- C2 - D (R4 || R5) - C3 - base (port; R6 to ground)
        {
            auto &n = boostNet; n.clear();
            int e = n.node(), d = n.node(), b = n.node();
            n.R(BoostNet::IN, e, Rsw + 1 / (1 / re1 + 1 / R3));
            n.C(e, d, C2); n.R(d, BoostNet::IN2, 1 / (1 / R4 + 1 / R5)); n.C(d, b, C3);   // R4 || R5 to VR
            n.R(b, BoostNet::GND, R6); n.port(b, BoostNet::GND); n.out(d);
            n.compile(f2);
            buildBoostTable(n.K, 2 * C4 * f2);
            gc4 = 2 * C4 * f2;
        }
        // C5 into R10 (AC ground), D8 behind R39
        hpC5.hp(C5 * R10, f2);
        slewStep = kSlew * T;
        // IC1B's output swing: the op-amp's own rails through its 75 ohm, R40 1k to 9 V
        auto railOf = [&](double y) { return (y / kRout + V9 / R40) / (1 / kRout + 1 / R40) - VR; };
        o7Hi = railOf(kRailHi); o7Lo = railOf(kRailLo);
        o1Hi = kRailHi - VR; o1Lo = kRailLo - VR;
        gc7 = 2 * C7 * f2; gc8 = 2 * C8 * f2;
        // Q3 follower and the output coupling
        double ie3 = (VR - 0.6) / R21, re3 = kVT / ie3, rl = 1 / (1 / R23 + 1 / Rnext);
        double zl3 = 1 / (1 / R21 + 1 / (R22 + rl));
        gQ3 = zl3 / (zl3 + re3); rinQ3 = 1 / (1 / R20 + 1 / (kBf * zl3));
        hpOut.hp(C14 * (R22 + rl + re3), fs); gOut = rl / (rl + R22);
        lpVr.lp(Rvr * C15, f2);
        dirty = true; update(); reset();
    }
    void reset() {
        os.reset(); inNet.reset(); boostNet.reset(); toneNet.reset(); hpC5.clear(); hpOut.clear(); lpVr.clear();
        j4 = j7 = j8 = 0; o1p = o7p = 0; vr = 0;
    }
    void set(int id, float value) {
        double v = value;
        switch (id) {
            case kDist: case kTone: case kLevel: v = std::min(1.0, std::max(0.0, v / 100.0)); if (v != knob[id]) { knob[id] = v; dirty = true; } break;
            case kInput: voltsPerFS = std::min(10.0, std::max(0.25, v)); fsPerVolt = 1.0 / voltsPerFS; break;
            default: break;
        }
    }
    void process(float *L, float *R, int n) {
        update();
        for (int i = 0; i < n; i++) L[i] = (float)(stepV(L[i] * voltsPerFS) * fsPerVolt);
        if (R && R != L) for (int i = 0; i < n; i++) R[i] = L[i];
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.5; }                  // the coupling caps, tens of ms
    double processV(double volts) { update(); return stepV(volts); }   // tools/ds1test.cpp: volts in, volts out
    double probe[5] = {};                                // tools/ds1test.cpp: the last fast sample's booster, IC1A, IC1B, clipper, Q3 base (AC volts)

private:
    struct OnePole {                                     // bilinear high-pass s tau / (1 + s tau)
        double b0 = 1, a1 = 0, x1 = 0, y1 = 0;
        double b1 = 0;
        void hp(double tau, double fs) { double k = 2 * tau * fs; b0 = k / (1 + k); b1 = -b0; a1 = (1 - k) / (1 + k); }
        void lp(double tau, double fs) { double k = 2 * tau * fs; b0 = 1 / (1 + k); b1 = b0; a1 = (1 - k) / (1 + k); }
        double run(double x) { double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
        void clear() { x1 = y1 = 0; }
    };

    // the booster's base equation  v + K (h(v) + gc4 (v - g(v))) = rhs  inverted once: rhs -> (v, g(v))
    void buildBoostTable(double K, double g4) {
        const Booster &B = booster();
        const size_t m = B.v.size();
        std::vector<double> phi(m);
        for (size_t i = 0; i < m; i++) phi[i] = B.v[i] + K * (B.h[i] + g4 * (B.v[i] - B.g[i]));
        tLo = phi.front(); tHi = phi.back();
        const int N = kBoostTable; tStep = (tHi - tLo) / (N - 1); tInv = 1 / tStep;
        tv.assign(N, 0); tg.assign(N, 0);
        size_t j = 0;
        for (int q = 0; q < N; q++) {
            double r = tLo + q * tStep;
            while (j + 2 < m && phi[j + 1] < r) j++;
            double f = (r - phi[j]) / (phi[j + 1] - phi[j]); f = std::min(1.0, std::max(0.0, f));
            tv[q] = B.v[j] + f * (B.v[j + 1] - B.v[j]); tg[q] = B.g[j] + f * (B.g[j + 1] - B.g[j]);
        }
        // below the table the transistor is cut off and everything is straight: carry on along the first segment
        sLoV = (tv[1] - tv[0]) * tInv; sLoG = (tg[1] - tg[0]) * tInv;
    }
    void boost(double rhs, double &v, double &g) const {
        if (rhs <= tLo) { v = tv[0] + (rhs - tLo) * sLoV; g = tg[0] + (rhs - tLo) * sLoG; return; }
        if (rhs >= tHi) { v = tv.back(); g = tg.back(); return; }   // the base sits on its diode drop
        double p = (rhs - tLo) * tInv; int i = (int)p; double f = p - i;
        v = tv[i] + f * (tv[i + 1] - tv[i]); g = tg[i] + f * (tg[i + 1] - tg[i]);
    }

    void update() {
        if (!dirty) return;
        dirty = false;
        using namespace part;
        const double f2 = 2 * fsHost;
        // IC1B: Za = VR1a || C7 (feedback), Zg = VR1b + R13 + C8 (to ground)
        double d = pos(knob[kDist]);
        ga = 1 / (Rdist * d); gg = 1 / (Rdist * (1 - d) + R13);
        // clipper + tone + level + Q3's input, IN = IC1B's output
        auto &n = toneNet; n.clear();
        const int IN = ToneNet::IN, GND = ToneNet::GND;
        int a14 = n.node(), t = n.node(), lp = n.node(), a11 = n.node(), hpn = n.node(), tw = n.node(), lw = n.node(), d7 = n.node(), b3 = n.node();
        double tp = pos(knob[kTone]), lp_ = pos(1 - knob[kLevel]);
        n.R(IN, a14, R14); n.C(a14, t, C9); n.C(t, GND, C10); n.port(t, GND);
        n.R(t, lp, R16); n.C(lp, GND, C12);
        n.C(t, a11, C11); n.R(a11, hpn, R15); n.R(hpn, GND, R17);
        n.R(lp, tw, Rtone * tp); n.R(tw, hpn, Rtone * (1 - tp));
        n.R(tw, lw, Rlevel * lp_); n.R(lw, GND, Rlevel * (1 - lp_));
        n.R(lw, d7, R18 + Rsw); n.R(d7, GND, R19); n.C(d7, b3, C13); n.R(b3, GND, rinQ3);
        n.out(b3); n.out(a14);
        // keep the caps' state across a knob move (same caps, same order): only the matrices change
        double keep[5]; std::copy(n.J, n.J + 5, keep);
        n.compile(f2);
        std::copy(keep, keep + 5, n.J);
        clip.setK(n.K);
    }

    double fast(double e1) {                             // one sample on the 2x clock: booster .. Q3's base
        using namespace part;
        // booster
        double rb = boostNet.portRhs(e1, vr), vb, vc;
        boost(rb + boostNet.K * j4, vb, vc);
        double ib = (rb - vb) / boostNet.K;              // what leaves the base into the transistor, R7 and C4
        double vd = boostNet.output(0, e1, ib, vr);
        boostNet.advance(e1, ib, vr);
        j4 = 2 * gc4 * (vb - vc) - j4;
        // C5 / R10, D8 (1N4148, ground to pin 3, behind R39 47k), IC1A follower
        double a5 = hpC5.run(vc), p3 = a5 + vr;
        if (p3 + VR < 0) {                               // D8 forward: pin 3 = -(diode drop at the R39 current)
            double u = -(p3 + VR), K = R39, is = kDIs, nvt = kDn * kVT, uu = u + K * is;
            double vd = uu - nvt * lightnet::omega()(uu / nvt + std::log(K * is / nvt));
            p3 = -vd - VR;
        }
        double o1 = std::min(o1Hi, std::max(o1Lo, p3));
        o1 = std::min(o1p + slewStep, std::max(o1p - slewStep, o1)); o1p = o1;
        // IC1B: W = O1 while the output is free; railed (or slewing) the feedback caps see the clipped output
        double gs8 = gg + gc8, m = (gg * o1 + j8) / gs8;
        double o7 = o1 + (gg * (o1 - m) + j7) / (ga + gc7), w = o1;
        double o7c = std::min(o7Hi, std::max(o7Lo, o7));
        o7c = std::min(o7p + slewStep, std::max(o7p - slewStep, o7c));
        if (o7c != o7) {
            o7 = o7c;
            double gsr = gg * gc8 / gs8;
            w = ((ga + gc7) * o7 - j7 + gg * j8 / gs8) / (ga + gc7 + gsr);
            m = (gg * w + j8) / gs8;
        }
        o7p = o7;
        j7 = 2 * gc7 * (o7 - w) - j7; j8 = 2 * gc8 * m - j8;
        // the clipper's node: v + K i(v) = rhs, the 1N4148 pair in closed form. The clipper, tone stack and level
        // pot all return to VR, so they see IC1B's output relative to it
        double u = o7 - vr;
        double rt = toneNet.portRhs(u), vt = clip.solve(rt), it = (rt - vt) / toneNet.K;
        double b3 = toneNet.output(0, u, it), a14 = toneNet.output(1, u, it);
        toneNet.advance(u, it);
        // VR is R24 || R25 (5k) with C15 47 uF, not stiff: every current the stages return to it moves it at the bottom
        // of the band (~30 ohm at 110 Hz; the diodes alone return mA): R14's current (all of it ends in VR), R10's
        vr = lpVr.run(part::Rvr * ((u - a14) / part::R14 + a5 / part::R10 + (vd - vr) * kGd));
#ifdef DS1_PLANT
        vr = 0;                                          // control for tools/ds1test.cpp: VR held stiff must go red
#endif
        probe[0] = vc; probe[1] = o1; probe[2] = o7; probe[3] = vt + vr; probe[4] = b3 + vr;
        return b3 + vr;
    }
    double stepV(double volts) {
        double b1 = inNet.output(0, volts, 0, vr); inNet.advance(volts, 0, vr);
        double e1 = std::max(e1Lo, gIn * b1);
        double a, b; os.up(e1, a, b);
        double y = os.down(fast(a), fast(b));
        return gOut * hpOut.run(gQ3 * y);
    }

    static constexpr int kBoostTable = 32768;
    double fsHost = 48000;
    double knob[3] = {0.5, 0.5, 0.5};
    bool dirty = true;
    double voltsPerFS = 1.0, fsPerVolt = 1.0;
    lightnet::Over2 os;
    using InNet = lightnet::LinNet<1>; using BoostNet = lightnet::LinNet<2>; using ToneNet = lightnet::LinNet<5>;
    InNet inNet; BoostNet boostNet; ToneNet toneNet;
    static constexpr double kGd = 1 / part::R4 + 1 / part::R5;
    lightnet::DiodePair clip{part::kDIs, part::kDn * part::kVT};
    OnePole hpC5, hpOut, lpVr;
    double vr = 0;                                       // VR's movement (AC volts)
    double gIn = 1, e1Lo = -3.4, gQ3 = 1, rinQ3 = 1e6, gOut = 1;
    double gc4 = 0, j4 = 0, slewStep = 1, o1Hi = 3, o1Lo = -4.4, o7Hi = 3, o7Lo = -3.8, o1p = 0, o7p = 0;
    double ga = 1, gg = 1, gc7 = 0, gc8 = 0, j7 = 0, j8 = 0;
    std::vector<double> tv, tg; double tLo = 0, tHi = 0, tStep = 1, tInv = 1, sLoV = 0, sLoG = 0;
};

} // namespace ds1
