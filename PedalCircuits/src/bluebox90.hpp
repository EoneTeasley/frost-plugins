// BLUE BOX + PHASE 90 as a LIGHT Frost suite pedal (FrostSuite/kit/pedal.hpp shape): his pick 2026-11-22, "Rebuild
// them light" -- the circuit is the GUIDE, not the engine (FrostSuite/SUITE.md "Circuits are guides"). Nothing here
// runs a netlist or a Newton solve per sample. The old circuit engines (src/circuits.hpp, src/octaves.hpp, solved by
// src/mna.hpp through src/engine.hpp / src/rig.hpp) stay as the OFFLINE reference; tools/bbp90test.cpp grades this
// engine against them. Same three sections, same twelve knobs in the same order, same AU (FrML / BBP9), so his saved
// FL projects open it unchanged:
//
//   OCTAVES (digital, polyphonic: src/octaver.hpp) -> FUZZ (the MXR Blue Box's fuzz side) -> PHASE (the MXR Phase 90)
//
// THE FUZZ, part by part from circuits.hpp's BlueBoxFuzz (the Blue Box at Blend 0), run at 2x (lightnet::Over2):
//  - input network (0.01 uF, 150k, 1M + 1 nF to VB) and Z1A's feedback (470k || 330 pF, 1k + 10 uF to VB) are small
//    linear state-space filters (lightnet::LinNet) worked out from the part values;
//  - Z1A (RC4558) is the same op-amp the reference solves: a transconductance into a dominant-pole capacitor (A0, GBW
//    from parts.hpp), its output held at the rails when it gets there -- one linear equation per sample, no iteration;
//  - VB (the 56k / 56k divider, 10 uF) is not a fixed 4.5 V: the currents the fuzz returns to it move it (+-18 mV on
//    his take), and Z1A amplifies that. It is a one-pole node driven by those currents;
//  - Z1B, the Schmitt trigger, flips when N6 crosses its hysteresis point; the crossing time is found inside the sample
//    and its output ramps at the 4558's slew rate from there, as the reference's Comparator does;
//  - Q1 / Q2 switch the square: Q2 changes state when Z1B's ramp passes Q1's turn-on point (worked out from the
//    MPS2222's Ebers-Moll numbers), at that exact time inside the sample: the output network is advanced in both
//    states and blended by the fraction of the sample each one held (no edge jitter on the sample grid);
//  - the charge pump (47 uF, two 1N914s, 47 uF reservoir) and the output network (56k mixer, 0.05 uF, Output pot,
//    0.01 uF, 1M load) are ONE linear network with the conducting diode as its one port, solved in closed form
//    (lightnet::Diode1, Wright omega). Q2 saturated = a few mV through ~200 ohms (Ebers-Moll at its base drive).
// THE PHASE 90, part by part from circuits.hpp's Phase90, at the host rate (the reference ran at 1x too):
//  - the input buffer and the LFO (LM741 relaxation oscillator: 15 uF, 150k, 10 nF, 4.7k, the 500k reverse-log speed
//    rheostat, 470k / 150k hysteresis) and the gate rail (250k trimmer, 1M, 3.9M, 47 nF) are linear networks; the
//    LM741 is the reference's own op-amp model (mna::OpAmp: tanh drive limited to slew x Cp, the dominant-pole
//    capacitor, the soft clamp past each rail), solved by a scalar Newton only in the samples near a flip (a closed
//    form on the rail, which is nearly every sample);
//  - each of the four all-pass stages: 47 nF, 22k || the 2N5952 JFET (Shichman-Hodges with its lambda, parts.hpp),
//    op-amp out = 2 P - in. The JFET's current is a piecewise quadratic in its drain voltage, so the stage's one
//    unknown is the root of a quadratic -- closed form, one square root, the JFET's saturation and its reversal
//    included. The input buffer and the four stage op-amps keep the reference's dominant pole (GBW from parts.hpp)
//    as one state each, with one Newton step on the tanh drive and the soft rail clamp;
//  - the Q5 output mixer (2N4125 PNP, 150k each from the wet and dry, 150k collector to base) is a linear network with
//    the base-emitter junction as its port and the collector current as beta times the base current.
// What is left out, and what it is worth (measured by the test against the reference): the 4558's slew inside the
// 2x sample (Z1A can cross its whole swing inside one fast sample), the 5.1 V reference's 2.5 mV ripple, the 75 ohm
// output resistance of the op-amps except where it carries the charge pump and the LFO. Loud full-band input at 1x
// differs (r 0.98 on noise) because the REFERENCE splits its step when Newton fails there, which damps its op-amps'
// Nyquist ringing; at 2x both agree (r 1.0000), so the test grades those cases at 2x and prints 1x as context.
#pragma once
#include "lightnet.hpp"
#include "parts.hpp"
#include "bbp90_knobs.hpp"
#include "octaver.hpp"
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace bluebox90 {

using frost::Unit;
// Saved FL projects keep values by INDEX: this order is au/params.h's since 2026-11-18. Append only.
inline constexpr frost::Param kParams[] = {
    {"Octaves on", 0, 1, 1, Unit::Switch},
    {"Dry", 0, 100, 70, Unit::Percent},
    {"-2 octaves", 0, 100, 70, Unit::Percent},
    {"-1 octave", 0, 100, 0, Unit::Percent},
    {"+1 octave", 0, 100, 0, Unit::Percent},
    {"+2 octaves", 0, 100, 0, Unit::Percent},
    {"Fuzz on", 0, 1, 1, Unit::Switch},
    {"Fuzz output", 0, 100, 70, Unit::Percent},
    {"Phase on", 0, 1, 1, Unit::Switch},
    {"Speed", 0, 100, 40, Unit::Percent},
    {"Input volts at 0 dBFS", 0.5f, 20, 5.5f, Unit::Generic},
    {"Octaves mono", 0, 1, 0, Unit::Switch},
};
enum { kOctOn = 0, kDry, kSub2, kSub1, kUp1, kUp2, kFuzzOn, kFuzzOut, kPhaseOn, kSpeed, kInput, kMono, kNumParams };
static_assert(kNumParams == std::size(kParams), "one knob table");
inline constexpr frost::PedalInfo kInfo = {"Blue Box + Phase 90", "BBP9", "BlueBoxPhase90", kParams, std::size(kParams), frost::Io::MonoIn};

// =================================================================================================================
// THE FUZZ (the Blue Box at Blend 0, circuits.hpp BlueBoxFuzz)
class Fuzz {
public:
    static constexpr double V9 = 9.0, VBdc = 4.5;
    void prepare(double hostFs) {
        R = hostFs < 64000 ? 2 : 1; fs = hostFs * R; T = 1 / fs;
        os.prepare();
        const parts::OpAmp &oa = parts::kRC4558;
        // Z1A: the reference's macromodel (mna::OpAmp): gm into y, Rp 1M to ground, Cp = gm / (2 pi GBW)
        Rp = 1e6; gm = oa.A0 / Rp; Cp = gm / (2 * M_PI * oa.gbw); gcp = 2 * Cp * fs;
        // the reference clamps y softly (1 S past the rail) against the slew-limited drive Imax = slew Cp
        yLo = oa.outLo - oa.slew * Cp; yHi = oa.outHi + oa.slew * Cp;
        cLo = oa.outLo; cHi = oa.outHi; slew = oa.slew; rout = oa.rout;
        // Q1's turn-on point on Z1B's output (Ebers-Moll forward active): Q2 changes state when Q1 sinks the current
        // that pulls N9 below Q2's base: ~0.81 mA through its 10k
        {
            const parts::BJT &q = parts::kMPS2222;
            double ic = (V9 - 0.92) / 10e3, vbe = parts::kVT * std::log(ic / q.Is + 1), ib = ic / q.Bf;
            double n8 = vbe + ib * (56e3 * 10e3 / 66e3);                    // the base node, through the 56k / 10k divider
            vth = n8 * 66e3 / 10e3;                                       // on the loaded N7o
            // Q2 saturated: base current from N9 high (9 V less Q2's base drop, through 1M; N9's own 10k pull-up)
            double ib2 = (V9 - 0.6) / (1e6 + 10e3);
            auto vsat = [&](double icq) { double x = icq / ib2, ar = q.Br / (q.Br + 1);
                return parts::kVT * std::log((1 / ar + x / q.Br) / (1 - x / q.Bf)); };
            ron = (vsat(100e-6) - vsat(50e-6)) / 50e-6; voff = vsat(50e-6) - ron * 50e-6;
        }
        // Z1B's output node N7o: the comparator's level through its 75 ohms, loaded by Q1's 56k + 10k and 1M + 10k to VB
        gO = 1 / rout; gL = 1 / 66e3 + 1 / 1.01e6;
        // nets
        inN.clear(); { int na = inN.node(), n1 = inN.node();
            inN.C(InN::IN, na, 0.01e-6); inN.R(na, n1, 150e3); inN.R(n1, InN::IN2, 1e6); inN.C(n1, InN::IN2, 0.001e-6); inN.out(n1); inN.compile(fs); }
        fbN.clear(); { int n4 = fbN.node(), nb = fbN.node();
            fbN.R(FbN::IN, n4, 470e3); fbN.C(FbN::IN, n4, 330e-12); fbN.R(n4, nb, 1e3); fbN.C(nb, FbN::IN2, 10e-6); fbN.out(n4); fbN.out(nb); fbN.compile(fs); }
        hpN.clear(); { int n6 = hpN.node(); hpN.C(HpN::IN, n6, 0.05e-6); hpN.R(n6, HpN::IN2, 56e3); hpN.out(n6); hpN.compile(fs); }
        build(); reset();
    }
    void setOutput(double out01) { if (out01 == knob) return; knob = out01; build(); }
    int latency() const { return R == 2 ? os.latency() : 0; }
    double vbNow() const { return vb; }                              // the 4.5 V bias node (for the test)
    void reset() {
        os.reset(); vb = VBdc; vbI = 0; y = VBdc; high = false; tc = -1;
        inN.dcInit(0, vb); fbN.dcInit(y, vb); hpN.dcInit(y, vb);
        // the opamp's dominant-pole capacitor at rest: Cp's history for y steady (no current)
        Jy = gcp * y;
        out7 = cLo; from = cLo; n7o = loaded(out7);
        double n7 = vb + (n7o - vb) * 10e3 / 1010e3; dPrev = n7 - vb;
        q2on = n7o < vth;
        // the pump at rest: N11 and ND at ground (no note has charged them), the pump capacitor holding Z1A's DC
        back[q2on][1].dcInit(y, voff); std::copy(back[q2on][1].J, back[q2on][1].J + 4, Jc);
        Jc[0] = back[0][0].gc[0] * y; Jc[1] = 0;
        for (int i = 0; i < (int)(0.05 * fs); i++) fast(0);          // the input coupling settles
    }
    double processV(double v) {                                       // guitar volts in, output volts
        if (R == 1) return fast(v);
        double a, b; os.up(v, a, b);
        double ya = fast(a), yb = fast(b);
        return os.down(ya, yb);
    }

private:
    using InN = lightnet::LinNet<2>; using FbN = lightnet::LinNet<2>; using HpN = lightnet::LinNet<1>; using BackN = lightnet::LinNet<4>;
    static constexpr double RVB = 28e3, VBC = 10e-6;                  // 56k || 56k, 10 uF
    int R = 2; double fs = 88200, T = 1 / 88200.0, knob = 0.7;
    lightnet::Over2 os;
    InN inN; FbN fbN; HpN hpN; BackN back[2][2];                      // back[Q2 on][0: D1 gnd->ND, 1: D2 ND->N11]
    lightnet::Diode1 dio[2][2];
    double Rp = 1e6, gm = 0.2, Cp = 1e-8, gcp = 0, Jy = 0, y = VBdc, yLo = 1.2, yHi = 7.8;
    double cLo = 1.2, cHi = 7.8, slew = 1.7e6, rout = 75, gO = 1 / 75.0, gL = 0, vth = 4.4, ron = 200, voff = 0.01;
    bool high = false, q2on = true; double tc = -1, out7 = 1.2, from = 1.2, n7o = 1.2, dPrev = 0;
    double vb = VBdc, vbI = 0, Jc[4] = {};                           // Jc: the pump + output network's state, shared by its 4 configs

    double loaded(double o) const { return (o * gO + vb / 1.01e6) / (gO + gL); }
    void build() {
        double pos = std::min(0.999, std::max(0.001, 1 - knob));     // the Output pot as the reference sets it
        for (int q = 0; q < 2; q++) for (int d = 0; d < 2; d++) {
            BackN &n = back[q][d]; n.clear();
            int np = n.node(), nd = n.node(), n11 = n.node(), n15 = n.node(), n16 = n.node(), n17 = n.node(), n18 = n.node(), o = n.node();
            n.R(BackN::IN, np, rout); n.C(np, nd, 47e-6);                     // Z1A's output through its 75 ohms into the pump
            n.C(n11, BackN::GND, 47e-6); n.R(n11, BackN::GND, 56e3); n.R(n11, n15, 56e3);
            n.R(n15, n16, 56e3); n.R(n15, n17, 56e3); n.R(n16, BackN::GND, 56e3); n.R(n16, n17, 56e3); n.R(n17, BackN::GND, 25e3);
            n.C(n16, n18, 0.05e-6); n.R(n18, o, 50e3 * pos); n.R(o, BackN::GND, 50e3 * (1 - pos));
            n.C(o, BackN::GND, 0.01e-6); n.R(o, BackN::GND, 1e6);
            if (q) n.R(n15, BackN::IN2, ron);                                 // Q2 saturated: voff through ron
            if (d == 0) n.port(BackN::GND, nd); else n.port(nd, n11);
            n.out(o); n.out(nd);
            n.compile(fs);
            dio[q][d].is = parts::k1N914.Is; dio[q][d].nvt = parts::k1N914.n * parts::kVT; dio[q][d].setK(n.K);
        }
    }
    // one step of the pump + output network in Q2 state q from the state Jc; returns OUT and leaves the new state in Jc
    double backStep(int q, double yv) {
        BackN &n2 = back[q][1]; std::copy(Jc, Jc + 4, n2.J);          // D2's port: ND - N11
        double r2 = n2.portRhs(yv, voff);
        double ndOpen = n2.output(1, yv, 0, voff);
        int d = ndOpen < 0 ? 0 : 1;                                   // ND below ground: D1 (ground -> ND) is the one
        BackN &n = back[q][d]; if (d == 0) std::copy(Jc, Jc + 4, n.J);
        double r = d == 1 ? r2 : n.portRhs(yv, voff);
        double v = dio[q][d].solve(r), i = (r - v) / n.K;
        double o = n.output(0, yv, i, voff);
        n.advance(yv, i, voff);
        std::copy(n.J, n.J + 4, Jc);
        return o;
    }

    double fast(double u) {
        // Z1A: N1 from the input network, N4 = a y + b from its feedback; the op-amp's one linear equation for y
        double n1 = inN.output(0, u, 0, vb);
        double a = fbN.ou[0], b = fbN.output(0, 0, 0, vb);
        double yl = (gm * (n1 - b) + Jy) / (gcp + 1 / Rp + gm * a);
        y = std::min(yHi, std::max(yLo, yl));
        Jy = 2 * gcp * y - Jy;
        double n4 = fbN.output(0, y, 0, vb), nb = fbN.output(1, y, 0, vb);
        inN.advance(u, 0, vb); fbN.advance(y, 0, vb);
        double n6 = hpN.output(0, y, 0, vb); hpN.advance(y, 0, vb);
        // Z1B: + input N7 from its output through 1M / 10k, - input N6
        double n7 = vb + (n7o - vb) * 10e3 / 1010e3, d = n7 - n6;
        if ((d > 0) != high) {
            double f = dPrev != d ? dPrev / (dPrev - d) : 1; f = std::min(1.0, std::max(0.0, f));
            high = d > 0; from = out7; tc = (1 - f) * T;
        } else if (tc >= 0) tc += T;
        dPrev = d;
        double o7prev = out7;
        if (tc >= 0) {
            double target = high ? cHi : cLo, dd = target - from, mv = slew * tc;
            out7 = std::fabs(dd) <= mv ? target : from + (dd > 0 ? mv : -mv);
            if (out7 == target) tc = -1;
        }
        n7o = loaded(out7);
        // Q2: on while Q1 is off (Z1B low). Where inside this sample did the ramp pass Q1's turn-on point?
        bool q2 = n7o < vth; double out;
        if (q2 != q2on) {
            double p0 = loaded(o7prev) - vth, p1 = n7o - vth;         // straight ramp between the two ends of the sample
            double f = p0 != p1 ? p0 / (p0 - p1) : 1; f = std::min(1.0, std::max(0.0, f));
            double J0[4], JA[4]; std::copy(Jc, Jc + 4, J0);
            double oa = backStep(q2on, y); std::copy(Jc, Jc + 4, JA);
            std::copy(J0, J0 + 4, Jc);
            double ob = backStep(q2, y);
            for (int k = 0; k < 4; k++) Jc[k] = f * JA[k] + (1 - f) * Jc[k];
            out = f * oa + (1 - f) * ob; q2on = q2;
        } else out = backStep(q2on, y);
        // VB: the currents the fuzz returns to it (N6's 56k, N7's 10k, Z1A's feedback through its 1k / 10 uF, N1's 1M)
        double iin = (n6 - vb) / 56e3 + (n7 - vb) / 10e3 + (n4 - nb) / 1e3 + (n1 - vb) / 1e6;
        vbStep(iin);
        return out;
    }
    // VB: 10 uF to ground, 56k to 9 V and 56k to ground (Thevenin 4.5 V, 28k), driven by the returned current
    void vbStep(double i) {
#ifdef BBP_PLANT_VB
        vb = VBdc; return;                                            // control for tools/bbp90test.cpp: VB held stiff
#endif
        // trapezoidal: C dv/dt = (VBdc - v)/RVB + i, in deviation w = v - VBdc
        double g = 2 * VBC * fs, w = vb - VBdc;
        double wn = ((g - 1 / RVB) * w + i + vbI) / (g + 1 / RVB);
        vbI = i; vb = VBdc + wn;
    }
};

// =================================================================================================================
// THE PHASE 90 (circuits.hpp Phase90)
class Phase90 {
public:
    void prepare(double hostFs) {
        fs = hostFs; T = 1 / fs;
        const parts::OpAmp &oa = parts::kLM741;
        rout = oa.rout;
        // LM741, the reference's macromodel (mna::OpAmp): gm into y, Rp 1M to ground, Cp = gm / (2 pi GBW); y held at
        // the rails (it overshoots them by the slew-limited drive through the reference's 1 S clamp)
        Rp = 1e6; gm = oa.A0 / Rp; Cp = gm / (2 * M_PI * oa.gbw); gcp = 2 * Cp * fs;
        yLo = oa.outLo - oa.slew * Cp; yHi = oa.outHi + oa.slew * Cp;
        Imax = oa.slew * Cp; yRailHi0 = oa.outHi; yRailLo0 = oa.outLo;
        // where y rests at each rail with the full drive: Imax = Gc ks softplus(z) + y / Rp (z for each side)
        { double sh = (Imax - oa.outHi / Rp) / (kGc * kKnee), sl = (Imax + oa.outLo / Rp) / (kGc * kKnee);
          yRailHi = oa.outHi + kKnee * std::log(std::expm1(sh)); yRailLo = oa.outLo - kKnee * std::log(std::expm1(sl)); }
        jf = parts::k2N5952;
        gcs = 2 * 47e-9 * fs; Ks = 1 / (gcs + 1 / 22e3);
        cF = 1 / (gcp + gm + 1 / Rp); cS = 1 / (gcp + 0.5 * gm + 1 / Rp); vzRp = VZ / Rp; gN = gcp + 1 / Rp; kT = gm / Imax;
        bias = pedals::autoBias();
        inN.clear(); { int ia = inN.node(), p1 = inN.node();
            inN.R(InN::IN, ia, 10e3); inN.C(ia, p1, 10e-9); inN.R(p1, InN::IN2, 470e3); inN.out(p1); inN.compile(fs); }
        buildMixer(); buildLfo(); reset();
    }
    void setSpeed(double s01) { if (s01 == speed) return; speed = s01; double J[3]; std::copy(lfo.J, lfo.J + 3, J); buildLfo(); std::copy(J, J + 3, lfo.J); }
    void reset() {
        inN.dcInit(0, VZ); for (double &j : Js) j = 0; for (double &q : Pp) q = 0;
        Jo[0] = gcp * VZ; for (int s = 1; s < 5; s++) Jo[s] = 0;      // the op-amps at rest (the settle below finishes it)
        y6 = yRailHi; Jy = gcp * y6;
        lfo.dcInit(y6, VZ);                  // the LFO starts at one end of its swing (any phase is a real Phase 90 at power-up)
        gr = lfo.output(2, y6, 0, VZ);
        mix.dcInit(VZ, VZ); seg = 0;
        for (int i = 0; i < (int)(0.3 * fs); i++) processV(0);   // let the mixer's transistor and the buffer come to rest
    }
    double processV(double v) {
        // IC1, the input buffer: a follower, its y the reference's one-pole macromodel (gm into Cp || Rp, to ground)
        double p1 = inN.output(0, v, 0, VZ); inN.advance(v, 0, VZ);
        double a0 = (Jo[0] + gm * p1) * cF;                                // linear: gm vd into y
        {   double t = std::tanh(kT * (p1 - a0)), f = Jo[0] + Imax * t - gN * a0;   // then one Newton step on the
            a0 -= f / (-gm * (1 - t * t) - gN); }                               // reference's Imax tanh(gm vd / Imax)
        a0 = clampO(a0); Jo[0] = 2 * gcp * a0 - Jo[0];
        lfoStep();
        double vov = gr - VZ - jf.Vto, kb = Ks * jf.beta;
        double u = a0 - VZ;
        for (int s = 0; s < 4; s++) {
            double r = Ks * (gcs * u - Js[s]);
            double p = stage(r, vov, kb * (1 + jf.lambda * std::fabs(Pp[s])));   // channel-length term from the last sample
            Js[s] = 2 * gcs * (u - p) - Js[s]; Pp[s] = p;
            // the stage's op-amp: out = 2 P - in when ideal; here its one pole (GBW 1 MHz), - input at (in + out) / 2
            double y = (Jo[s + 1] + gm * (p - 0.5 * u) - vzRp) * cS;
            {   double t = std::tanh(kT * (p - 0.5 * (u + y))), f = Jo[s + 1] + Imax * t - gN * y - vzRp;
                y -= f / (-0.5 * gm * (1 - t * t) - gN); }
            y = clampO(VZ + y) - VZ;
            Jo[s + 1] = 2 * gcp * y - Jo[s + 1];
            u = y;
        }
        return mixer(0.5 * (u + VZ + a0));
    }
    double gate() const { return gr - VZ; }                          // the JFETs' Vgs (for the test)
    // the 5.1 V reference: the reference circuit's DC point (R16 10k from 9 V into its zener model, as loaded);
    // tools/bbp90test.cpp checks this number against it
    static constexpr double VZ = 5.1464;

private:
    using InN = lightnet::LinNet<1>; using MixN = lightnet::LinNet<1>; using LfoN = lightnet::LinNet<3>;
    double fs = 44100, T = 1 / 44100.0, speed = 0.4, bias = 0.5, rout = 75;
    double Rp = 1e6, gm = 0.2, Cp = 3e-8, gcp = 0, yLo = 1.5, yHi = 7.5;
    parts::JFET jf{};
    double gcs = 0, Ks = 0, Js[4] = {}, Pp[4] = {}, Jo[5] = {}, cF = 0, cS = 0, vzRp = 0, gN = 0, kT = 0;
    InN inN; MixN mix; LfoN lfo;
    double y6 = 7.5, Jy = 0, gr = 3.5;
    double clampO(double v) const { return std::min(yHi, std::max(yLo, v)); }

    // IC6, the LFO's LM741: + is P6 (470k / 150k from its own output: the hysteresis), - is N6 (150k from the 15 uF
    // timing capacitor, 10 nF from the rheostat's end). Mostly it sits at a rail; while X passes the threshold it is
    // a linear op-amp for tens of milliseconds at slow speeds (the 10 nF is negative feedback), then it snaps.
    // Its output node y is the reference's macromodel exactly (mna::OpAmp): Imax tanh(gm vd / Imax) into y, Rp and Cp
    // to ground, and the soft clamp Gc ks softplus(over / ks) at each rail (knee 20 mV, 1 S: mna.hpp's OpAmp). That
    // clamp lets y droop off the rail ~100 mV of vd before the crossing, which moves the flip (and the rate) by 2%.
    // Everything else around y is linear, so vd = A y + B and y is ONE unknown: deep in a rail it is a constant
    // (fast path); otherwise a few scalar Newton steps (only near the flips), jumping rails where it is regenerative.
    static constexpr double kKnee = 0.02, kGc = 1.0;
    double yRailHi = 7.5, yRailLo = 1.5, Imax = 0.016;
    static double sp(double z) { return z > 30 ? z : std::log1p(std::exp(z)); }
    static double sigm(double z) { return z > 30 ? 1 : 1 / (1 + std::exp(-z)); }
    // f(y) = drive - clamp - G y + Jy: the current into y's node; its root is this sample's y
    double fy(double y, double A, double B, double G, double &df) const {
        double t = std::tanh(gm * (A * y + B) / Imax), f = Imax * t - G * y + Jy;
        df = gm * A * (1 - t * t) - G;
        double zh = (y - yRailHi0) / kKnee, zl = (yRailLo0 - y) / kKnee;
        if (zh > -40) { f -= kGc * kKnee * sp(zh); df -= kGc * sigm(zh); }
        if (zl > -40) { f += kGc * kKnee * sp(zl); df -= kGc * sigm(zl); }
        return f;
    }
    double yRailHi0 = 7.5, yRailLo0 = 1.5;                               // the clamp's limits (the LM741's swing)
    void lfoStep() {
        double aN = lfo.ou[0], aP = lfo.ou[1], bN = lfo.output(0, 0, 0, VZ), bP = lfo.output(1, 0, 0, VZ);
        double A = aP - aN, B = bP - bN, G = gcp + 1 / Rp;
        double arg = gm * (A * y6 + B) / Imax;
        double y;
        if (arg > 5 && y6 > yRailHi0 - kKnee) y = yRailHi + (Jy - gcp * yRailHi) / (G + kGc);   // pinned high
        else if (arg < -5 && y6 < yRailLo0 + kKnee) y = yRailLo + (Jy - gcp * yRailLo) / (G + kGc);
        else {
            y = y6;
            for (int it = 0; it < 12; it++) {
                double df, f = fy(y, A, B, G, df);
                if (df >= 0) { y = f > 0 ? yRailHi : yRailLo; continue; }         // regenerative here: it runs to a rail
                double dy = -f / df;
                if (dy > 0.5) dy = 0.5; else if (dy < -0.5) dy = -0.5;
                y += dy;
                if (std::fabs(dy) < 1e-7) break;
            }
        }
        y6 = y; Jy = 2 * gcp * y6 - Jy;
        gr = lfo.output(2, y6, 0, VZ);
        lfo.advance(y6, 0, VZ);
    }
    void buildLfo() {
        lfo.clear();
        int o6n = lfo.node(), p6n = lfo.node(), x = lfo.node(), n6n = lfo.node(), j = lfo.node(), grn = lfo.node(), tw = lfo.node();
        lfo.R(LfoN::IN, o6n, rout); lfo.R(o6n, p6n, 470e3); lfo.R(p6n, LfoN::IN2, 150e3);
        lfo.C(x, LfoN::GND, 15e-6); lfo.R(x, n6n, 150e3); lfo.C(n6n, j, 10e-9); lfo.R(j, o6n, 4.7e3);
        lfo.R(x, j, 500e3 * std::max(0.002, pedals::revLog(speed)));     // the speed rheostat
        double b = std::min(0.999, std::max(0.001, bias));
        lfo.R(LfoN::IN2, tw, 250e3 * b); lfo.R(tw, LfoN::GND, 250e3 * (1 - b));
        lfo.R(tw, grn, 1e6); lfo.R(x, grn, 3.9e6); lfo.C(LfoN::IN2, grn, 47e-9);
        lfo.out(n6n); lfo.out(p6n); lfo.out(grn);
        lfo.compile(fs);
    }

    // Q5, the output mixer's 2N4125 PNP, Ebers-Moll as the reference: the forward current I_F = Is (e^{Veb/Vt} - 1)
    // EXACT (Wright omega), the reverse I_R = Is (e^{Vcb/Vt} - 1), which only flows when the collector is driven up
    // to the emitter (saturation: inputs past ~0.85 V peak), as a chain of straight pieces through the exponential,
    // its current doubling from one corner to the next (within 1.5 mV of it in Vcb). Each piece is closed form.
    static constexpr int kSeg = 20;
    struct Seg { double i0, i1, a, R, den, Kp, kis, lnc; };
    Seg sg[kSeg] = {}; double vOff = 0, isQ = 1e-15, bf = 180, br = 5; int seg = 0;
    void buildMixer() {
        const parts::BJT &q = parts::k2N4125; isQ = q.Is; bf = q.Bf; br = q.Br;
        mix.clear(); int b5 = mix.node(), c5 = mix.node(), m = mix.node(), o = mix.node();
        mix.R(MixN::IN, b5, 75e3);                                     // wet (IC5) and dry (IC1), 150k each, as their mean
        mix.R(c5, b5, 150e3); mix.R(c5, MixN::GND, 56e3); mix.C(c5, m, 47e-9); mix.R(m, MixN::GND, 150e3);
        mix.R(m, o, 10e3); mix.R(o, MixN::GND, 1e6);
        mix.portV(0, MixN::IN2, b5); mix.inject(0, b5, 1 / bf); mix.inject(0, c5, 1);                 // I_F: Veb = VZ - B5
        mix.portV(1, c5, b5); mix.inject(1, b5, 1 / br); mix.inject(1, c5, -(1 + 1 / br));            // I_R: Vcb = C5 - B5
        mix.out(o); mix.out(c5); mix.compile(fs);
        const double vt = parts::kVT; double i = 10e-9;
        vOff = vt * std::log(i / isQ + 1);
        for (int j = 0; j < kSeg; j++, i *= 2) {
            Seg &g = sg[j]; g.i0 = i; g.i1 = 2 * i;
            double v0 = vt * std::log(g.i0 / isQ + 1), v1 = vt * std::log(g.i1 / isQ + 1);
            g.R = (v1 - v0) / (g.i1 - g.i0); g.a = v0 - g.R * g.i0; g.den = mix.K22 + g.R;
            g.Kp = mix.K - mix.K12 * mix.K21 / g.den; g.kis = g.Kp * isQ; g.lnc = std::log(g.kis / vt);
        }
        fK = mix.K * isQ; fLnc = std::log(fK / vt);
    }
    double fK = 0, fLnc = 0;
    // v + K Is (e^{v/Vt} - 1) = r, closed form
    static double junction(double r, double kis, double lnc) {
        const double vt = parts::kVT; double u = r + kis; return u - vt * lightnet::omega()(u / vt + lnc);
    }
    double mixer(double uin) {
        double r1 = mix.portRhs(uin, VZ), r2 = mix.portRhs2(uin, VZ);
        double v1 = junction(r1, fK, fLnc), iF = (r1 - v1) / mix.K, iR = 0;
        if (r2 - mix.K21 * iF > vOff) {                               // the collector reached the base: saturation
            int j = std::min(seg, kSeg - 1);
            for (int it = 0; it < kSeg; it++) {
                const Seg &g = sg[j];
                double r1p = r1 - mix.K12 * (r2 - g.a) / g.den;
                v1 = junction(r1p, g.kis, g.lnc); iF = (r1p - v1) / g.Kp;
                iR = (r2 - g.a - mix.K21 * iF) / g.den;
                if (iR < g.i0 && j > 0) { j--; continue; }
                if (iR > g.i1 && j < kSeg - 1) { j++; continue; }
                break;
            }
            seg = j; if (iR < 0) { iR = 0; v1 = junction(r1, fK, fLnc); iF = (r1 - v1) / mix.K; }
        }
        double out = mix.output(0, uin, iF, VZ, iR);
        mix.advance(uin, iF, VZ, iR);
        return out;
    }
    // one all-pass stage's P node (relative to VZ): p + K i(p) = r, i = the JFET's drain current P -> VZ at gate
    // overdrive vov. Shichman-Hodges is piecewise quadratic in p, so each piece is a quadratic's root:
    //  vov > 0:  p <= vov  i = beta (2 vov - p) p  (also for p < 0, where P is the source: the same formula)
    //            p >  vov  i = beta vov^2           (saturated)
    //  vov <= 0: p >= vov  i = 0;  p < vov  i = -beta (vov - p)^2  (VZ side is the drain, channel open by -p)
    static double stage(double r, double vov, double kb) {
        if (vov > 0) {
            double bq = 1 + 2 * kb * vov, disc = bq * bq - 4 * kb * r;
            if (disc >= 0) { double p = 2 * r / (bq + std::sqrt(disc)); if (p <= vov) return p; }
#ifdef BBP_PLANT_JFET
            return r / bq;                                            // control for tools/bbp90test.cpp: no saturation
#endif
            return r - kb * vov * vov;
        }
        if (r >= vov) return r;
        double e = vov - r, q = 2 * e / (1 + std::sqrt(1 + 4 * kb * e));
        return vov - q;
    }
};

// =================================================================================================================
// one section's footswitch: crossfade over 10 ms against the dry delayed by the section's latency (src/rig.hpp's Stage)
struct Switch {
    bool on = true; double g = 1, step = 0; std::vector<double> d; int i = 0;
    void prepare(int latency, double fs) { d.assign(latency + 1, 0.0); i = 0; step = 1 / (0.010 * fs); g = on; }
    void reset() { std::fill(d.begin(), d.end(), 0.0); i = 0; g = on; }
    bool running() const { return on || g > 0; }
    double dry(double v) { d[i] = v; i = (i + 1) % (int)d.size(); return d[i]; }
    double mix(double dryv, double wet) { g = on ? std::min(1.0, g + step) : std::max(0.0, g - step); return dryv + g * (wet - dryv); }
};

// =================================================================================================================
class Engine {
public:
    // the knobs start at their defaults when the engine is made, NOT in prepare(): set() works any time (the pedal
    // contract), so a knob handed in before prepare() survives it (FrostCab/tools/cabtest.cpp 3c, 2026-11-24)
    Engine() { for (int k = 0; k < kNumParams; k++) val[k] = kParams[k].def; }
    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        oct.prepare(fs); fuzz.prepare(fs); phase.prepare(fs);
        swOct.prepare(0, fs); swFuzz.prepare(fuzz.latency(), fs); swPhase.prepare(0, fs);
        fresh = true;
    }
    void reset() { oct.clear(); octLive = false; fuzz.reset(); phase.reset(); fresh = true; }
    void set(int id, float v) { if (id >= 0 && id < kNumParams) val[id] = v; }
    int latency() const { return fuzz.latency(); }
    double tail() const { return 2.0; }                               // the Blue Box's 47 uF envelope lets go over about a second
    void process(float *L, float *R, int n) {
        apply();
        for (int i = 0; i < n; i++) L[i] = (float)(processV(L[i] * inVolts) / inVolts);
        if (R != L) std::copy(L, L + n, R);
    }
    // volts in, volts out: octaves -> fuzz -> phase, each behind its switch (true bypass when all are off, delayed)
    double processV(double x) {
        double v = swOct.mix(swOct.dry(x), octave(x));
        double dv = swFuzz.dry(v); v = swFuzz.mix(dv, swFuzz.running() ? fuzz.processV(v) : 0.0);
        double dp = swPhase.dry(v); v = swPhase.mix(dp, swPhase.running() ? phase.processV(v) : 0.0);
        return v;
    }
    Fuzz fuzz; Phase90 phase; pedals::Octaver oct;                    // public for the test

private:
    double fs = 44100, inVolts = 5.5, val[kNumParams] = {}, gain[5] = {};
    Switch swOct, swFuzz, swPhase; bool octLive = false, fresh = true;
    void apply() {
        inVolts = std::max(0.5, (double)val[kInput]);
        swOct.on = val[kOctOn] >= 0.5f; swFuzz.on = val[kFuzzOn] >= 0.5f; swPhase.on = val[kPhaseOn] >= 0.5f;
        if (fresh) { swOct.reset(); swFuzz.reset(); swPhase.reset(); fresh = false; }   // start where the switches are: no fade
        oct.mono = val[kMono] >= 0.5f;
        gain[0] = pedals::audioTaper(val[kDry] / 100.0); gain[1] = pedals::audioTaper(val[kSub1] / 100.0);
        gain[2] = pedals::audioTaper(val[kSub2] / 100.0); gain[3] = pedals::audioTaper(val[kUp1] / 100.0);
        gain[4] = pedals::audioTaper(val[kUp2] / 100.0);
        fuzz.setOutput(val[kFuzzOut] / 100.0); phase.setSpeed(val[kSpeed] / 100.0);
    }
    // the octave section (src/rig.hpp's): dry plus the four voices at their sliders; the octaver is not run while the
    // section is off or every octave slider is at zero, and starts clean when it comes back
    double octave(double v) {
        if (!swOct.running()) { octLive = false; return 0; }
        bool live = gain[1] > 0 || gain[2] > 0 || gain[3] > 0 || gain[4] > 0;
        double w = gain[0] * v;
        if (!live) { octLive = false; return w; }
        if (!octLive) { oct.clear(); octLive = true; }
        double s2, s1, u1, u2; oct.process(v, &s2, &s1, &u1, &u2);
        return w + gain[2] * s2 + gain[1] * s1 + gain[3] * u1 + gain[4] * u2;
    }
};

} // namespace bluebox90
