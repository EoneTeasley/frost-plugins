// The Ibanez Tube Screamer -- TS808, TS9 and TS10, the three Stevie Ray Vaughan played in that order (the 808 early,
// the TS9 for most of his career, a TS10 from about 1988). One pedal with a MODEL switch, never three copies.
//
// Light engine (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22): no circuit
// solver in the audio path. Every number below comes from the schematics; the stages run as one-pole filters, two
// biquads (input network, tone stage), the 4.5 V reference node and a closed-form diode clipper, 2x oversampled
// around the clipping. The full circuit, part by part on
// the solver, is src/tubescreamer_circuit.hpp: tools/tstest.cpp checks THAT against hand math and grades THIS
// against it.
//
// Sources (saved under schematics/, quoted in schematics/ts9-ts10-SOURCES.txt):
//   TS808  General Guitar Gadgets ITS8 (TS808 replica), schematics/ts808-ggg-its8-sc.png. Part names below are that
//          drawing's.
//   TS9    The same board; GGG's ITS8 modification guide (schematics/ts9-ts10-ggg-its8-mods.pdf, page 5) and R.G.
//          Keen's "The Technology of the Tube Screamer" (geofex.com, 1998) agree the only circuit change is the
//          OUTPUT stage: R15 100 ohm -> 470 ohm in series, R13 10k -> 100k to ground (Keen's chart: 808 100/10K,
//          9 470/100K, 9RI 470/100K, 10 470/100K, 5 470/100K). The op-amp type also varied by year (JRC4558,
//          later TA75558 / JRC2043); this keeps the JRC4558D the early TS9s had.
//   TS10   Ivan Nuvoli's trace of a real unit, 12/12/97 (schems.com, schematics/ts10-nuvoli-1997-schems.jpg), checked
//          against Keen ("extra 220 ohm resistor in series with the (+) input of the clipping amp ... different bias
//          voltage for the input buffer transistor") and GGG (TS10 = TS9 values + R4 220 ohms). From the trace:
//            * 220 ohm (GGG's R4 position) from the 1 uF coupling cap to IC1a pin 3, the 10k bias resistor at pin 3
//            * input buffer bias from its own divider: 8.2k from +9 V, 22k to ground, 10 uF across the 22k, 510k
//              to Q1's base (6.6 V Thevenin instead of the 808/9's 4.5 V Vr: more headroom before Q1 cuts off)
//            * the tone stage's 10k from the filter node goes to +9 V (the 808/9: to Vr) -- the same to audio
//              (both are AC ground), it lifts IC1b's DC 0.4 V, so its swing is 2.9 V up / 3.7 V down
//            * 1 uF (C11) from the Level wiper to the output buffer (808/9: C10 0.1 uF), 510k (R17) bias to 4.5 V
//            * output 10 uF, R21 470 ohm, R22 100k (the TS9's), emitter 10k
//            * NJM4558 op-amp (= JRC4558); 2SC1815 transistors (both modelled as the 808's parts: followers at these
//              currents differ by under 1 % in gain)
//          The trace also draws a 510k (R19) from Q2's base to ground; that is the bypass-side network builders
//          flagged as wrong on this drawing, and it is left out with the rest of the switching.
// Left out on every model: the bypass footswitch / JFET switching, the TS10's extra bypass-path follower, LED, the
// reverse-polarity diode and its big cap -- none is in the effect's signal path (FL's own bypass does the switching).
//
// Suite shape (../../FrostSuite/kit/pedal.hpp): kParams / kInfo / Engine. The FL plugin is au/TubeScreamerAU.cpp,
// one line. Parameter order is the one saved projects already hold; MODEL is appended last (default TS808, so a
// project saved before it existed opens exactly as it sounded).
#pragma once
#include "audio.hpp"
#include "parts.hpp"                                   // device numbers: the suite's one parts list
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"            // frost::Biquad: the suite's one biquad
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace tubescreamer {

enum Model { TS808 = 0, TS9 = 1, TS10 = 2 };
inline constexpr const char *kModels[] = {"TS808", "TS9", "TS10"};

enum ParamId { kDrive = 0, kTone = 1, kLevel = 2, kInput = 3, kModel = 4 };
inline constexpr frost::Param kParams[] = {
    {"Drive", 0, 100, 50, frost::Unit::Percent},
    {"Tone", 0, 100, 50, frost::Unit::Percent},
    {"Level", 0, 100, 100, frost::Unit::Percent},
    {"Input volts at 0 dBFS", 0.25f, 10.0f, 2.0f, frost::Unit::Generic},
    {"Model", 0, 2, 0, frost::Unit::Indexed, kModels},          // appended 2026-11-22: saved projects keep 0..3
};
inline constexpr frost::PedalInfo kInfo = {
    "Tube Screamer circuit", "TS80", "TubeScreamer", kParams, std::size(kParams), frost::Io::MonoIn};

// The schematic's parts, shared by this engine and the circuit reference (one place for every value).
namespace part {
inline constexpr double R1 = 1e3, Rbias = 510e3, R3 = 10e3, C1 = 0.022e-6;   // input buffer
inline constexpr double C2 = 1e-6, R5 = 10e3;                                // coupling into IC1a +
inline constexpr double R6 = 4.7e3, C3 = 0.047e-6, R7 = 51e3, C4 = 51e-12;  // clipping amp
inline constexpr double R8 = 1e3, C5 = 0.22e-6, R16 = 10e3, Rtone = 20e3, C9 = 0.22e-6, R11 = 220, R17 = 1e3;   // tone
inline constexpr double C8 = 1e-6, R18 = 1e3, Rvol = 100e3, R12 = 510e3, R14 = 10e3, Cout = 10e-6, Ramp = 1e6;  // level, out
inline constexpr double kVbe = 0.595;                                         // the 2N4401s' base-emitter drop at these currents
inline constexpr double kVr = 4.4745;                                         // 10k/10k from 9 V, as loaded
inline constexpr double Rvr = 5e3, C7 = 47e-6;                                // Vr's source: R9 || R10, C7
// audio ("log") taper: 10 % of the track at half rotation
inline double logTaper(double k) { return (std::pow(10.0, 2 * k) - 1) / 99.0; }
inline double driveOhms(double k) { return std::max(1.0, 500e3 * logTaper(k)); }   // R19 500k log, a rheostat
inline double toneFrac(double k) { return std::min(0.999, std::max(0.001, k)); }    // R20 20k: wiper towards IC1b -
inline double levelFrac(double k) { return std::min(0.999, std::max(0.001, logTaper(k))); }   // R21 100k log
}

// The parts that differ between the models, by the TS808 drawing's names (the TS10's own numbers in brackets).
struct Values {
    double r15, r13;        // output: series resistor, shunt to ground       (TS10 R21, R22)
    double c10;             // Level wiper -> output buffer coupling cap     (TS10 C11)
    double r4;              // series into IC1a pin 3; 0 = a wire            (TS10: 220)
    bool ownBias;           // input buffer biased from 8.2k / 22k / 10 uF instead of Vr (TS10 R2, R3, C2)
    bool toneTo9V;          // tone stage's 10k (R16) to +9 V instead of Vr
};
inline Values values(Model m) {
    switch (m) {
        case TS9: return {470, 100e3, 0.1e-6, 0, false, false};
        case TS10: return {470, 100e3, 1e-6, 220, true, true};
        default: return {100, 10e3, 0.1e-6, 0, false, false};
    }
}

// Wright omega, w(x) = W(e^x): D'Angelo, Gabrielli & Turchet, "Fast approximation of the Lambert W function for
// virtual analog modelling" (DAFx-19), their cubic/asymptotic start, then Newton steps on w + ln w = x.
inline double wrightOmega(double x) {
    double y = x < -3.341459552768620 ? 0.0
             : x < 8.0 ? 6.313183464296682e-1 + x * (3.631952663804445e-1 + x * (4.775931364975583e-2 + x * -1.314293149877800e-3))
                       : x - std::log(x);
    if (y < 1e-300) y = std::exp(x);                       // far left: w = e^x to working precision
    // Newton steps: on w - e^(x - w) = 0 where w is small (that form is nearly straight there), on w + ln w = x
    // where it is large; each converges in two steps from the start above (tools/tstest.cpp checks the residual)
    if (x < 1.0) for (int i = 0; i < 3; i++) y -= (y - std::exp(x - y)) / (y + 1.0);
    else for (int i = 0; i < 2; i++) y -= (y + std::log(y) - x) * y / (1.0 + y);
    return y;
}

// The clipping amp's feedback: current i through R7 + Drive (Rf), the 1N914 pair across it. With u = i * Rf the
// equation u/Rf = Vf (1/Rf + Is/nVt) + Is (e^(Vf/nVt) - 1) is the forward diode exact plus the reverse diode's
// slope at zero (it saturates at Is = 2.5 nA, which is nothing against the microamps that flow when it clips), and it
// has a closed form in Wright omega. Odd-symmetric (the pair is symmetric).
struct DiodePair {
    double nvt = parts::k1N914.n * parts::kVT, is = parts::k1N914.Is, k = 1, rIs = 0, lnC = 0;
    void setRf(double rf) {
        double g = 1.0 / rf + is / nvt, rp = 1.0 / g;      // Rf' = Rf || (nVt / Is)
        k = rp / rf; rIs = rp * is; lnC = std::log(rIs / nvt);
    }
    double operator()(double u) const {
        double a = std::fabs(u) * k;
        double v = a + rIs - nvt * wrightOmega((a + rIs) / nvt + lnC);
        return u < 0 ? -v : v;
    }
};

// one-pole filters, bilinear: high-pass s tau/(1 + s tau) and low-pass 1/(1 + s tau)
struct OnePole {
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void hp(double tau, double fs) { double k = 2 * tau * fs; b0 = k / (1 + k); b1 = -b0; a1 = (1 - k) / (1 + k); }
    void lp(double tau, double fs) { double k = 2 * tau * fs; b0 = 1 / (1 + k); b1 = b0; a1 = (1 - k) / (1 + k); }
    double run(double x) { double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
    void clear() { x1 = y1 = 0; }
};
// a biquad from H(s) = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2), bilinear, designed into the kit's frost::Biquad
inline void bilinear(frost::Biquad &q, double n0, double n1, double n2, double d0, double d1, double d2, double fs) {
    double K = 2 * fs, K2 = K * K;
    double B0 = n0 + n1 * K + n2 * K2, B1 = 2 * n0 - 2 * n2 * K2, B2 = n0 - n1 * K + n2 * K2;
    double A0 = d0 + d1 * K + d2 * K2, A1 = 2 * d0 - 2 * d2 * K2, A2 = d0 - d1 * K + d2 * K2;
    q.b0 = B0 / A0; q.b1 = B1 / A0; q.b2 = B2 / A0; q.a1 = A1 / A0; q.a2 = A2 / A0;
}

// What the schematic gives each stage, worked out once per model (DC bias, transistor input impedances, the gains
// and corners of every coupling). Small-signal transistors: r_pi = beta VT / Ic, follower in = r_pi + (beta+1) Re.
struct Stages {
    double inN[3], inD[3];      // IN -> Q1 emitter, H(s) = inN(s) / inD(s): C1, R1, the bias, Q1, R3 and C2 + R5 as one
                                // network (the two coupling caps interact below 100 Hz, so not two separate corners)
    double e1Lo, e1Hi;          // Q1 emitter's AC swing before it cuts off / saturates
    double gP, tauP;            // emitter -> IC1a +: R5/(R4 + R5); C2 high-pass
    double o2Lo, o2Hi;          // IC1b's AC swing to its rails (the TS10's sits 0.4 V higher)
    double zb, tauC10base;      // Q2 base load (R12 || follower in); C10/C11 with it
    double gF, gOut, tauOut;    // Q2 follower; R15 into R13 || amp; the output 10 uF
};
inline Stages stages(Model m) {
    using namespace part;
    const Values v = values(m);
    Stages s{};
    // Q1: Thevenin bias Vbb, Rbb
    double vbb = v.ownBias ? 9.0 * 22e3 / 30.2e3 : kVr, rdiv = v.ownBias ? 8.2e3 * 22e3 / 30.2e3 : 0.0, rbb = Rbias + rdiv;
    double kb = rbb / ((parts::k2N4401.Bf + 1) * R3), vb = (vbb + kVbe * kb) / (1 + kb), ve = vb - kVbe;
    double ic = ve / R3 * parts::k2N4401.Bf / (parts::k2N4401.Bf + 1), rpi = parts::k2N4401.Bf * parts::kVT / ic;
    // Nodal analysis, Vr (and the TS10's 10 uF divider) as AC ground, Q1 as r_pi + beta: with Rp = R4 + R5,
    // D2 = 1 + s C2 Rp, E = D2 + s C2 R3, k = r_pi / (beta + 1), A = R3 D2 + k E, Y = A / Rbb + E / (beta + 1):
    // E1 / IN = s C1 R3 D2 / (s C1 A + Y (1 + s C1 R1)). Then IC1a + = E1 x s C2 R5 / D2 exactly.
    {
        double rp = R5 + v.r4, k = rpi / (parts::k2N4401.Bf + 1);
        double A0 = R3 + k, A1 = R3 * C2 * rp + k * C2 * (rp + R3), E0 = 1, E1 = C2 * (rp + R3);
        double Y0 = A0 / rbb + E0 / (parts::k2N4401.Bf + 1), Y1 = A1 / rbb + E1 / (parts::k2N4401.Bf + 1);
        s.inN[0] = 0; s.inN[1] = C1 * R3; s.inN[2] = C1 * R3 * C2 * rp;
        s.inD[0] = Y0; s.inD[1] = C1 * A0 + Y1 + C1 * R1 * Y0; s.inD[2] = C1 * A1 + C1 * R1 * Y1;
        s.gP = R5 / rp; s.tauP = C2 * rp;
    }
    s.e1Lo = -ve; s.e1Hi = 9.0 - 0.3 - ve;
    double o2dc = v.toneTo9V ? kVr + (9.0 - kVr) * R8 / (R8 + R16) : kVr;
    s.o2Lo = parts::kJRC4558D.outLo - o2dc; s.o2Hi = parts::kJRC4558D.outHi - o2dc;
    // Q2: biased from Vr through R12; its emitter load is R14 || (R15 + R13 || amp)
    double k2 = R12 / ((parts::k2N4401.Bf + 1) * R14), vb2 = (kVr + kVbe * k2) / (1 + k2), ic2 = (vb2 - kVbe) / R14 * parts::k2N4401.Bf / (parts::k2N4401.Bf + 1);
    double rpi2 = parts::k2N4401.Bf * parts::kVT / ic2, zl = 1 / (1 / v.r13 + 1 / Ramp), ze = 1 / (1 / R14 + 1 / (v.r15 + zl));
    double zq2 = rpi2 + (parts::k2N4401.Bf + 1) * ze;
    s.zb = 1 / (1 / R12 + 1 / zq2);
    s.tauC10base = v.c10 * s.zb;
    s.gF = (parts::k2N4401.Bf + 1) * ze / zq2;
    s.gOut = zl / (zl + v.r15);
    s.tauOut = Cout * (v.r15 + zl);
    return s;
}

// The real-time path (kit/pedal.hpp contract).
class Engine {
public:
    static constexpr int kOS = 2;                              // oversampling around the clipping amp and tone stage

    void prepare(double fs, int /*maxBlock*/) {
        fsHost = fs;
        h = audio::lowpass(64 * kOS + 1, 0.9 / kOS, 10.0); L = (int)h.size();   // passband to 0.45 fs, -100 dB stop
        // the up-sampler's phases as their own tap lists; both histories written twice (at i and i + N) so every
        // convolution reads one contiguous run, no wrap
        nP = (L + kOS - 1) / kOS;
        for (int ph = 0; ph < kOS; ph++) { hp[ph].assign(nP, 0.0); for (int m = 0; ph + m * kOS < L; m++) hp[ph][m] = h[ph + m * kOS] * kOS; }
        xh.assign(2 * nP, 0.0); yh.assign(2 * L, 0.0); xi = yi = 0;
        rd.assign((L - 1) / kOS / 2 + 1, 0.0); di = 0;
        dirty = true; update(); reset();
    }
    void reset() {
        std::fill(xh.begin(), xh.end(), 0.0); std::fill(yh.begin(), yh.end(), 0.0);
        for (OnePole *f : {&hpP, &hpG, &lpC4, &lpGBW, &hpC8, &hpC10, &hpOut, &lpVr, &hpPr, &hpC8r}) f->clear();
        std::fill(rd.begin(), rd.end(), 0.0);
        tone.reset(); inBq.reset(); r = 0;
    }
    void set(int id, float value) {                            // in kParams' own units
        double v = value;
        switch (id) {
            case kDrive: case kTone: case kLevel: v = std::min(1.0, std::max(0.0, v / 100.0)); if (v != knob[id]) { knob[id] = v; dirty = true; } break;
            case kInput: voltsPerFS = std::min(10.0, std::max(0.25, v)); fsPerVolt = 1.0 / voltsPerFS; break;
            case kModel: { int m = std::min(2, std::max(0, (int)std::lround(v))); if (m != model) { model = m; dirty = true; } break; }
            default: break;
        }
    }
    void process(float *Lb, float *Rb, int n) {
        update();
        for (int i = 0; i < n; i++) Lb[i] = (float)(stepV(Lb[i] * voltsPerFS) * fsPerVolt);
        if (Rb && Rb != Lb) for (int i = 0; i < n; i++) Rb[i] = Lb[i];
    }
    int latency() const { return (L - 1) / kOS; }
    double tail() const { return 0.5; }
    double processV(double volts) { update(); return stepV(volts); }   // tools/tstest.cpp: volts in, volts out

private:
    void update() {
        if (!dirty) return;
        dirty = false;
        using namespace part;
        const double fs2 = fsHost * kOS;
        Stages s = stages((Model)model); st = s;
        bilinear(inBq, s.inN[0], s.inN[1], s.inN[2], s.inD[0], s.inD[1], s.inD[2], fsHost); hpP.hp(s.tauP, fsHost);
        lpVr.lp(Rvr * C7, fs2); hpPr.hp(s.tauP, fs2); hpC8r.hp(C8 * (R18 + Rvol), fs2); r16To9V = values((Model)model).toneTo9V;
        // clipping amp: i = P1 / (R6 + 1/sC3), u = i Rf, the feedback's C4 and the op-amp's gain-bandwidth on it
        double rf = R7 + driveOhms(knob[kDrive]);
        gU = rf / R6; hpG.hp(R6 * C3, fs2); lpC4.lp(rf * C4, fs2);
        lpGBW.lp((1 + rf / R6) / (2 * M_PI * parts::kJRC4558D.gbw), fs2);
        clip.setRf(rf);
        // tone stage, IC1a out -> IC1b out (nodal analysis, ideal op-amp; R16's far end is AC ground on every model):
        // H = G1 (S + s (S tau + C9 (1 + R17 Gb))) / ((G1 + G16 + s C5)(S + s (S tau + C9)) + Ga s C9),
        // Ga, Gb the tone pot's two sides, S = Ga + Gb, tau = R11 C9
        double t = toneFrac(knob[kTone]), Ga = 1 / (Rtone * t), Gb = 1 / (Rtone * (1 - t)), S = Ga + Gb, tau = R11 * C9;
        double G1 = 1 / R8, G16 = 1 / R16, D1 = S * tau + C9;
        bilinear(tone, G1 * S, G1 * (S * tau + C9 * (1 + R17 * Gb)), 0,
                 (G1 + G16) * S, (G1 + G16) * D1 + C5 * S + Ga * C9, C5 * D1, fs2);
        // level: C8 + R18 into the 100k pot to Vr; the wiper drives C10 into Q2's base load Zb
        double l = levelFrac(knob[kLevel]), rB = Rvol * l, rA = Rvol * (1 - l), rBl = 1 / (1 / rB + 1 / s.zb);
        gLevel = rBl / (R18 + rA + rBl);
        hpC8.hp(C8 * (R18 + Rvol), fsHost);
        hpC10.hp(values((Model)model).c10 * (s.zb + 1 / (1 / rB + 1 / (R18 + rA))), fsHost);
        hpOut.hp(s.tauOut, fsHost);
    }
    double stepV(double volts) {
        // Every stage after the input works relative to Vr, and Vr is not stiff: R9 || R10 with C7 47 uF, so the
        // currents the stages return to it (R5, the gain leg, R16, the level pot) move it at the bottom of the band.
        // r is that movement, run on the fast clock beside the clipping amp it feeds back into (IC1a + sits on
        // E1 - r through C2), and handed to Q2's base, which rides on Vr through the pot and R12, delayed to meet the
        // output (the down-sampler's half of latency()).
        // input buffer, at the host rate (linear but for Q1 running out of swing); C2 + R5 into IC1a +
        double e1 = std::min(st.e1Hi, std::max(st.e1Lo, inBq.run(volts)));
        double p1 = st.gP * hpP.run(e1);
        // up 2x: Vr, the clipping amp and the tone stage on the fast clock
        xi = xi == 0 ? nP - 1 : xi - 1; xh[xi] = xh[xi + nP] = p1;
        const double *xp = &xh[xi];
        for (int ph = 0; ph < kOS; ph++) {
            const double *c = hp[ph].data(); double u = 0;
            {
#pragma clang fp reassociate(on)                                // let the sum vectorize (order of a 65-tap sum)
                for (int m = 0; m < nP; m++) u += c[m] * xp[m];
            }
            u -= st.gP * hpPr.run(r);                           // IC1a + relative to Vr
            double g = hpG.run(u);                              // the gain leg's current x R6
            double vf = clip(lpGBW.run(lpC4.run(gU * g)));
            double o1 = std::min(parts::kJRC4558D.outHi - part::kVr, std::max(parts::kJRC4558D.outLo - part::kVr, u + vf));
            double o2 = std::min(st.o2Hi, std::max(st.o2Lo, tone.run(o1)));
            yi = yi == 0 ? L - 1 : yi - 1; yh[yi] = yh[yi + L] = o2;
            // currents into Vr: R5, the gain leg, R16 from the tone node (IC1b's output in the bass, where r matters;
            // to +9 V on the TS10, so nothing), the level pot through C8
            double iVr = u * (1 / part::R5) + g * (1 / part::R6) + (r16To9V ? 0.0 : o2 * (1 / part::R16))
                       + hpC8r.run(o2) * (1 / (part::R18 + part::Rvol));
            r = part::Rvr * lpVr.run(iVr);
        }
        const double *yp = &yh[yi + kOS - 1], *hk = h.data(); double o = 0;   // aligned on this sample's first phase
        {
#pragma clang fp reassociate(on)
            for (int k = 0; k < L; k++) o += hk[k] * yp[k];
        }
        rd[di] = r; di = di + 1 == (int)rd.size() ? 0 : di + 1;
        // level pot, output buffer, output network
        double b2 = hpC10.run(gLevel * hpC8.run(o)) + rd[di];
        return st.gOut * hpOut.run(st.gF * b2);
    }

    double fsHost = 44100;
    double knob[3] = {0.5, 0.5, 1.0};                          // kParams' defaults, 0..1
    int model = TS808; bool dirty = true;
    double voltsPerFS = 2.0, fsPerVolt = 0.5;                  // guitar volts at 0 dBFS in; same volts out
    Stages st{};
    OnePole hpP, hpG, lpC4, lpGBW, hpC8, hpC10, hpOut, lpVr, hpPr, hpC8r;
    frost::Biquad inBq, tone; DiodePair clip;
    double r = 0; bool r16To9V = false;
    std::vector<double> rd; int di = 0;                        // r on its way to Q2's base
    std::vector<double> hp[kOS]; int nP = 0;
    double gU = 1, gLevel = 1;
    std::vector<double> h; int L = 0;
    std::vector<double> xh, yh; int xi = 0, yi = 0;
};

} // namespace tubescreamer
