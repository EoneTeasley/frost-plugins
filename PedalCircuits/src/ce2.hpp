// The BOSS CE-2 Chorus (1979), the pedal on Mark Speer's (Khruangbin) board.
//
// Light engine (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22): no circuit solver
// in the audio path. Every number below is a part value off the schematic; the stages run as a few one-pole filters,
// two biquads, the op-amps' output range, a closed-form LFO and a table. The same pedal part by part on the solver is
// tools/ce2ref.hpp: tools/ce2test.cpp checks THAT against published CE-2 measurements and hand math, and grades THIS
// against it.
//
// Source: ElectroSmash, "Boss CE-2 Analysis" (https://www.electrosmash.com/boss-ce-2-analysis, read 2026-11-22 from
// the web.archive.org copy of 2024-12-26 because electrosmash.com did not resolve that day). Its drawing, with the
// original Roland/Boss part numbers, is schematics/ce2-electrosmash.png; the LFO + clock close-up is
// schematics/ce2-electrosmash-lfo-bbd.png. Part names below are that drawing's.
//
// THE CHIPS: an MN3007 (1024-stage BBD, IC3) clocked by an MN3101 (IC4) -- the schematic, its parts list and
// ElectroSmash's text all say so (the MN3207 / MN3102 pair is the later, lower-voltage family). 1024 stages: the
// delay is 512 clock periods.
//
// MONO: one input, one output. ElectroSmash: "mono output instead of stereo" (the CE-1 had two outputs; the CE-2
// sums dry and wet into one jack). So kInfo says MonoIn and the adapter copies the one output to both sides.
//
// The signal path (no compander: the CE-2 uses pre- and de-emphasis instead):
//  A. Input buffer Q1 (2SC732TM follower: C1 47n, R1 1k, R2 470k, R3 10k) and the pre-emphasis IC1a (uPC4558C; C2
//     0.47u, R4 47k, C3 6n8 + R5 10k, R6 47k || C4 100p): one high-pass, one biquad, one low-pass, from the parts'
//     transfer function (Q1 as its small-signal follower at the bias the parts give it), then IC1a's output range.
//     0 dB below ~410 Hz, +15 dB above ~2.34 kHz.
//  B. Anti-aliasing filter (C5 33n / R8 100k, R9 10k + C6 3n3, R10 / R11 10k, C7 8n2, C8 470p, Q2 + R12 10k) and
//  D. reconstruction filter (C10 33n / R15 330k, R16-R18 10k, C11 3n3, C12 8n2, C13 470p, Q3 + R19 10k): each an
//     exact 4-state linear system built from those parts, run at 4x the host rate. Exact matters here: the BBD samples
//     the first at its own clock instants, and the second is fed the BBD's held steps at their exact edge times.
//  C. MN3007 + MN3101: a FIFO of 512 clock periods. Each clock edge is placed at its exact time inside a 4x tick. Its
//     clock frequency against Q4's emitter voltage is kClock below: the clock circuit (D1, R38 150k, C22 47p, the
//     MN3101's two inverters, Q5 2SC945, R39 33k, R40 2k7, D2) simulated part by part in tools/ce2ref.hpp at 5 ns
//     steps, written down here as numbers; the MN3101 outputs half of it.
//  E. Mixer / de-emphasis IC1b: dry through R21 47k, wet through C14 33n (R20 1M) + R22 47k + Q9 (2SK30A switch, on:
//     250 ohm), feedback R24 47k || (C15 6n8 + R23 10k) || C16 100p, then R25 470 + C17 1u into R26 100k || a 1M
//     next input. R21 = R22 = R24: dry and wet at equal level, 50/50 (ElectroSmash 6.3).
//  F. LFO, closed form: IC2a a Schmitt trigger (R30 47k, R29 33k) squaring IC2b's integrator (R32 1M, C19 0.1u): a
//     triangle between VR - (8 V - VR) R29/R30 and VR + (VR - 1 V) R29/R30, ramping at the RATE pot's share of the
//     square (VR1 100k + R31 10k, loaded by R32). DEPTH VR2 100k picks off the triangle; R35 220k + C21 10n (72 Hz)
//     smooth it into Q4 (2SC945) whose emitter drives R36 / R37 4k7 and the clock.
//
// Not modelled: the footswitch flip-flop (Q6/Q7), LED and Q9's gate drive (always ON; FL bypasses it); the supply
// filter (the rails are ideal); the MN3007's charge-transfer loss and its own clipping (no figure at 9 V was found: its
// gain is 1; its distortion is a 2nd-harmonic term sized to the datasheet's 0.5 % THD at 0.78 Vrms, its noise white,
// sized to its 80 dB S/N re 0.78 Vrms, both as quoted on ElectroSmash's MN3007 page); the op-amps' gain-bandwidth
// (the uPC4558's 3 MHz takes 0.3 dB off the pre-emphasis at 15 kHz; the reference keeps it).
//
// Device models: 2SC732TM beta 300 (ElectroSmash's input-impedance working), 2SC945 beta 200, Is a generic 10 fA;
// uPC4558C output 1.2 .. 7.8 V on 9 V; TL022 output 1 .. 8 V (a bipolar low-power op-amp's usual swing, NOT read off
// a TL022 sheet -- it sets the triangle, so the Depth sweep; tools/ce2test.cpp measures that against a real pedal).
// MN3101 inverter threshold: half its 9 V. Pots: linear (B) taper, clockwise = more.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "audio.hpp"
#include "parts.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>

namespace ce2 {

enum ParamId { kRate = 0, kDepth = 1 };
inline constexpr frost::Param kParams[] = {
    {"Rate", 0, 100, 50, frost::Unit::Percent},
    {"Depth", 0, 100, 50, frost::Unit::Percent},
};
inline constexpr frost::PedalInfo kInfo = {"CE-2 Chorus circuit", "CE2c", "CE2", kParams, std::size(kParams), frost::Io::MonoIn};

// ---------------- parts (the schematic's names) ----------------
// device numbers: the suite's one parts list (src/parts.hpp), never retyped here
constexpr double kVT = parts::kVT;
constexpr double kBetaQ732 = parts::k2SC732.Bf, kIsQ732 = parts::k2SC732.Is, kBetaQ945 = parts::k2SC945.Bf, kIsQ945 = parts::k2SC945.Is;
constexpr double kV9 = 9.0, kVRth = 4.85e3;                      // 4.5 V from R27 4k7 + VR3 10k (mid) + R28 4k7: 4.85k
constexpr double k4558lo = parts::kUPC4558.outLo, k4558hi = parts::kUPC4558.outHi, kTLlo = parts::kTL022.outLo, kTLhi = parts::kTL022.outHi;
constexpr double kOpKnee = 0.02;                                 // mna::OpAmp's soft-clamp width
constexpr double kSwitchOn = parts::k2SK30A_on;                  // Q9 2SK30A switch, on
constexpr int kStages = 1024;                                    // MN3007
constexpr double kMN3101Vth = 4.5;
constexpr double kBBDRefVrms = 0.78, kBBDsnr = 80.0, kBBDthd = 0.005;
// A. input buffer + pre-emphasis
constexpr double kC1 = 47e-9, kR1 = 1e3, kR2 = 470e3, kR3 = 10e3, kC2 = 0.47e-6, kR4 = 47e3, kC3 = 6.8e-9, kR5 = 10e3,
                 kR6 = 47e3, kC4 = 100e-12;
// E. mixer / de-emphasis / output
constexpr double kC14 = 0.033e-6, kR20 = 1e6, kR21 = 47e3, kR22 = 47e3, kR23 = 10e3, kR24 = 47e3, kC15 = 6.8e-9,
                 kC16 = 100e-12, kR25 = 470, kC17 = 1e-6, kR26 = 100e3, kRload = 1e6;
// F. LFO
constexpr double kR29 = 33e3, kR30 = 47e3, kVR1 = 100e3, kR31 = 10e3, kR32 = 1e6, kC19 = 0.1e-6, kVR2 = 100e3,
                 kR35 = 220e3, kC21 = 0.01e-6, kR36 = 4.7e3, kR37 = 4.7e3;

// ---------------- C. the clock ----------------
// The MN3101 oscillator's frequency (Hz) against Q4's emitter voltage, 1.0 .. 7.0 V in 0.2 V steps, Catmull-Rom between.
struct ClockTable {
    static constexpr double v0 = 1.0, dv = 0.2; static constexpr int n = 31;
    double f[n];
    double operator()(double v) const {
        double x = (v - v0) / dv; x = std::min((double)n - 1.000001, std::max(0.0, x));
        int i = (int)x; double t = x - i;
        auto at = [&](int k) { return f[std::min(n - 1, std::max(0, k))]; };
        double p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        return p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
    }
};
// written by `ce2test table` from tools/ce2ref.hpp's part-by-part simulation; `ce2test test` checks it still matches
inline constexpr ClockTable kClock = {{
    180668.24347002603,    182982.61447825385,    185528.80485263024,    188146.78352992306,
    190839.69491416719,    193712.23648422002,    196656.87888862353,    199800.58613635867,
    203045.68877087484,    206467.55315536325,    210084.16194836266,    213905.57870935593,
    217864.90424713562,    222026.28032218906,    226500.77438681241,    231214.98638616188,
    236127.6265096803,    241407.22307813619,    247006.10108812369,    253009.324372851,
    259403.68079442228,    266173.94280807581,    273476.97026167967,    281294.32728631143,
    289854.15853973111,    298953.5159203299,    308887.3983569917,    319736.00254751084,
    331663.28380922158,    344582.15839514526,    359045.86079903581
}};

// ---------------- small filters ----------------
// a section from analog H(s) = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2), bilinear at c = 2 fs. No prewarp: the
// reference runs the same circuit trapezoidal at the host rate, which is this same map.
struct Section {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void analog(double n0, double n1, double n2, double d0, double d1, double d2, double fs) {
        double c = 2 * fs, A0 = d0 + d1 * c + d2 * c * c;
        b0 = (n0 + n1 * c + n2 * c * c) / A0; b1 = (2 * n0 - 2 * n2 * c * c) / A0; b2 = (n0 - n1 * c + n2 * c * c) / A0;
        a1 = (2 * d0 - 2 * d2 * c * c) / A0; a2 = (d0 - d1 * c + d2 * c * c) / A0;
    }
    double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};
// an op-amp's output range, with the reference op-amp model's 20 mV knee
// (more than 30 knees inside a rail it changes nothing, and is decided there without a division)
inline double rail(double v, double lo, double hi) {
    if (v - hi > -30 * kOpKnee) { double z = (v - hi) / kOpKnee; if (z > -30) v -= kOpKnee * (z > 30 ? z : std::log1p(std::exp(z))); }
    if (lo - v > -30 * kOpKnee) { double z = (lo - v) / kOpKnee; if (z > -30) v += kOpKnee * (z > 30 ? z : std::log1p(std::exp(z))); }
    return v;
}

// ---------------- B / D: the Sallen-Key filters as exact linear systems ----------------
// matrix exponential (scaling and squaring, Taylor), n x n row-major; prepare() only
inline std::vector<double> expm(const std::vector<double> &M, int n) {
    double nrm = 0; for (int i = 0; i < n; i++) { double s = 0; for (int j = 0; j < n; j++) s += std::fabs(M[i * n + j]); nrm = std::max(nrm, s); }
    int sq = 0; while (nrm > 0.5) { nrm /= 2; sq++; }
    double sc = std::ldexp(1.0, -sq);
    std::vector<double> A(n * n), E(n * n, 0.0), T(n * n), U(n * n);
    for (int k = 0; k < n * n; k++) A[k] = M[k] * sc;
    for (int i = 0; i < n; i++) E[i * n + i] = 1;
    T = E;
    for (int k = 1; k <= 20; k++) {
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { double s = 0; for (int m = 0; m < n; m++) s += T[i * n + m] * A[m * n + j]; U[i * n + j] = s / k; }
        T = U; for (int q = 0; q < n * n; q++) E[q] += T[q];
    }
    for (int s = 0; s < sq; s++) {
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { double v = 0; for (int m = 0; m < n; m++) v += E[i * n + m] * E[m * n + j]; U[i * n + j] = v; }
        E = U;
    }
    return E;
}

// The filter's parts: input coupling cap Cin to node p (Rb to AC ground), Ra + C1 to ground, Rm, Rc, C2 from the
// middle node to the follower's emitter, C3 at the base, follower emitter resistor Re, DC base return Rdc.
struct SKParts { double Cin, Rb, Ra, C1, Rm, Rc, C2, C3, Re, Rdc; };
inline constexpr SKParts kAntiAlias = {0.033e-6, 100e3, 10e3, 0.0033e-6, 10e3, 10e3, 0.0082e-6, 470e-12, 10e3, 130e3};  // C5 R8 R9 C6 R10 R11 C7 C8 R12
inline constexpr SKParts kRecon     = {0.033e-6, 330e3, 10e3, 0.0033e-6, 10e3, 10e3, 0.0082e-6, 470e-12, 10e3, 360e3};  // C10 R15 R16 C11 R17 R18 C12 C13 R19

// The follower's small-signal numbers at its bias: base fed from 4.5 V through Rdc (R8 + R9 + R10 + R11 for Q2).
struct Follower { double ie, gm, rpi, g; };
inline Follower followerAt(const SKParts &p) {
    double ie = 3.8 / p.Re;
    for (int i = 0; i < 100; i++) { double ib = ie / (kBetaQ732 + 1), ic = ie - ib; double vb = 4.5 - ib * p.Rdc; ie = (vb - kVT * std::log(ic / kIsQ732 + 1)) / p.Re; }
    double ic = ie * kBetaQ732 / (kBetaQ732 + 1), gm = ic / kVT, rpi = kBetaQ732 / gm;
    return {ie, gm, rpi, (kBetaQ732 + 1) * p.Re / (rpi + (kBetaQ732 + 1) * p.Re)};
}

// States: [vCin, v(C1 node), v(mid) - v(emitter), v(base)]; input u = the drive's AC volts; output = emitter AC volts.
// The transistor is its hybrid-pi small-signal model (rpi, gm) at the bias above, so the emitter is a node of its
// own: C2's current flows into it, as in the real filter.
struct SKFilter {
    double A[16], B[4], Cy[4] = {}, Dy = 0;   // continuous time; y = Cy x + Dy u (the emitter)
    double Phi[16], G0[4], G1[4];              // one tick, first-order hold input (anti-aliasing side)
    double PhiC[16];                           // Phi by columns, for stepPhi
    static constexpr int kTerms = 11; double Gk[kTerms][4];   // Gamma(h) = sum Gk h^(k+1) (reconstruction side)
    double T = 0, GT[4] = {};                  // Gamma(T), one whole tick
    void build(const SKParts &p, double tick) {
        Follower f = followerAt(p); T = tick;
        // every node voltage as a row over [x0 x1 x2 x3 u]
        typedef std::array<double, 5> V5;
        auto lin = [](V5 a, double ka, V5 b, double kb) { V5 r; for (int i = 0; i < 5; i++) r[i] = ka * a[i] + kb * b[i]; return r; };
        V5 X0{1, 0, 0, 0, 0}, X1{0, 1, 0, 0, 0}, X2{0, 0, 1, 0, 0}, X3{0, 0, 0, 1, 0}, U{0, 0, 0, 0, 1};
        V5 P = lin(U, 1, X0, -1), Aa = X1, Cc = X3;
        // emitter: (gm + 1/rpi)(c - e) + C2 x2' = e / Re, and C2 x2' = (a - b)/Rm - (b - c)/Rc with b = x2 + e
        double ge = f.gm + 1 / f.rpi, den = ge + 1 / p.Re + 1 / p.Rm + 1 / p.Rc;
        V5 E; for (int i = 0; i < 5; i++) E[i] = (ge * Cc[i] + (Aa[i] - X2[i]) / p.Rm + (Cc[i] - X2[i]) / p.Rc) / den;
        V5 Bn = lin(X2, 1, E, 1);
        V5 r0, r1, r2, r3;
        for (int i = 0; i < 5; i++) {
            r0[i] = P[i] / p.Rb + (P[i] - Aa[i]) / p.Ra;
            r1[i] = (P[i] - Aa[i]) / p.Ra - (Aa[i] - Bn[i]) / p.Rm;
            r2[i] = (Aa[i] - Bn[i]) / p.Rm - (Bn[i] - Cc[i]) / p.Rc;
            r3[i] = (Bn[i] - Cc[i]) / p.Rc - (Cc[i] - E[i]) / f.rpi;
        }
        const V5 *rows[4] = {&r0, &r1, &r2, &r3}; double cap[4] = {p.Cin, p.C1, p.C2, p.C3};
        for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) A[r * 4 + c] = (*rows[r])[c] / cap[r]; B[r] = (*rows[r])[4] / cap[r]; }
        for (int c = 0; c < 4; c++) Cy[c] = E[c]; Dy = E[4];
        // one tick with a linear-ramp input (Van Loan): exp([[AT, BT, 0], [0, 0, 1], [0, 0, 0]])
        std::vector<double> Mv(36, 0.0);
        for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) Mv[r * 6 + c] = A[r * 4 + c] * T; Mv[r * 6 + 4] = B[r] * T; }
        Mv[4 * 6 + 5] = 1;
        auto Ex = expm(Mv, 6);
        for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) Phi[r * 4 + c] = Ex[r * 6 + c]; G0[r] = Ex[r * 6 + 4]; G1[r] = Ex[r * 6 + 5]; }
        for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) PhiC[c * 4 + r] = Phi[r * 4 + c];
        // Gamma(h) = int_0^h e^{As} B ds = sum_k A^k B h^(k+1) / (k+1)!
        double v[4]; for (int r = 0; r < 4; r++) v[r] = B[r];
        double fact = 1;
        for (int k = 0; k < kTerms; k++) {
            fact *= (k + 1);
            for (int r = 0; r < 4; r++) Gk[k][r] = v[r] / fact;
            double w[4]; for (int r = 0; r < 4; r++) { w[r] = 0; for (int c = 0; c < 4; c++) w[r] += A[r * 4 + c] * v[c]; }
            for (int r = 0; r < 4; r++) v[r] = w[r];
        }
        gamma(T, GT);
    }
    void gamma(double h, double out[4]) const {          // Horner in h, the four rows side by side (two SIMD lanes each)
        double s[4]; for (int r = 0; r < 4; r++) s[r] = Gk[kTerms - 1][r];
        for (int k = kTerms - 2; k >= 0; k--) for (int r = 0; r < 4; r++) s[r] = s[r] * h + Gk[k][r];
        for (int r = 0; r < 4; r++) out[r] = s[r] * h;
    }
    double y(const double x[4], double u) const { return Cy[0] * x[0] + Cy[1] * x[1] + Cy[2] * x[2] + Cy[3] * x[3] + Dy * u; }
    void stepPhi(double x[4]) const {                    // x = Phi x, by columns (PhiC = Phi transposed) so the rows run side by side
        double t[4] = {0, 0, 0, 0};
        for (int c = 0; c < 4; c++) { const double xc = x[c]; for (int r = 0; r < 4; r++) t[r] += PhiC[c * 4 + r] * xc; }
        for (int r = 0; r < 4; r++) x[r] = t[r];
    }
    void stepRamp(double x[4], double u0, double u1) const { stepPhi(x); for (int r = 0; r < 4; r++) x[r] += G0[r] * u0 + G1[r] * (u1 - u0); }
    // complex response at f (Hz), emitter / input
    std::complex<double> response(double fHz) const {
        std::complex<double> s(0, 2 * M_PI * fHz), Mx[4][5];
        for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) Mx[r][c] = (r == c ? s : 0.0) - A[r * 4 + c]; Mx[r][4] = B[r]; }
        for (int i = 0; i < 4; i++) {
            int pv = i; for (int r = i + 1; r < 4; r++) if (std::abs(Mx[r][i]) > std::abs(Mx[pv][i])) pv = r;
            for (int c = 0; c < 5; c++) std::swap(Mx[i][c], Mx[pv][c]);
            for (int r = i + 1; r < 4; r++) { auto k = Mx[r][i] / Mx[i][i]; for (int c = i; c < 5; c++) Mx[r][c] -= k * Mx[i][c]; }
        }
        std::complex<double> x[4];
        for (int i = 3; i >= 0; i--) { auto sm = Mx[i][4]; for (int c = i + 1; c < 4; c++) sm -= Mx[i][c] * x[c]; x[i] = sm / Mx[i][i]; }
        return Cy[0] * x[0] + Cy[1] * x[1] + Cy[2] * x[2] + Cy[3] * x[3] + Dy;
    }
};

// ---------------- B + C + D: the bucket brigade between IC1a and IC1b ----------------
// Up to 4x the host rate (the suite's audio::StreamOversampler), the anti-aliasing filter, the MN3007 at its clock edges, the reconstruction
// filter, and back down. The dry line is delayed by the same latency so dry and wet meet as they do in the pedal.
class Bucket {
public:
    bool noise = true, skipRecon = false, bbdThd = true; int stages = kStages;   // tests only
    std::vector<double> *tapRecon = nullptr;                                     // tests only: every 4x recon output

    void prepare(double fs) {
        R = std::min(16, std::max(1, (int)std::lround(192000.0 / fs))); fi = fs * R; T = 1 / fi;
        aa.build(kAntiAlias, T); rc.build(kRecon, T);
        os.prepare(R, 32);
        lat = os.latency(); dryLine.assign(lat + 1, 0.0);
        fifo.assign(kStages / 2, 0.0);
        noiseScale = kBBDRefVrms * std::pow(10.0, -kBBDsnr / 20);
        thdA = 2 * kBBDthd / (kBBDRefVrms * std::sqrt(2.0));
        reset();
    }
    void reset() {
        os.reset(); std::fill(dryLine.begin(), dryLine.end(), 0.0);
        std::fill(fifo.begin(), fifo.end(), 0.0);
        for (double &v : xa) v = 0; for (double &v : xr) v = 0;
        di = head = 0; uPrev = 0; aaY = 0; bbdOut = 0; phase = 0;
        rng = kSeed; haveSpare = false; spare = 0;                         // the hiss starts over too: a reset renders like a fresh engine
    }
    int oversample() const { return R; }
    int latency() const { return lat; }
    double sampleRateInternal() const { return fi; }
    const SKFilter &antiAlias() const { return aa; }
    const SKFilter &recon() const { return rc; }
    double noiseVrms() const { return noiseScale; }   // in 20 kHz

    // one host sample: pre = IC1a's output (AC volts); fcp[0..R-1] = the BBD clock (Hz) over each 4x tick.
    // Returns Q3's emitter (AC volts) for this host sample; dryOut = pre, delayed to line up with it.
    double tick(double pre, const double *fcp, double &dryOut) {
        dryLine[di] = pre; int dj = di + 1 == (int)dryLine.size() ? 0 : di + 1; dryOut = dryLine[dj]; di = dj;
        const int D = kStages / 2, lag = std::min(D, stages / 2);
        int ph = 0;
        return os.process(pre, [&](double u) {
            // B: anti-aliasing filter over this tick
            double y0 = aaY; aa.stepRamp(xa, uPrev, u); uPrev = u; aaY = aa.y(xa, u);
            // C: the BBD at each clock edge inside this tick; D: the held output through the reconstruction filter
            double fc = fcp[ph++];
            double acc[4]; for (int r = 0; r < 4; r++) acc[r] = xr[r];
            rc.stepPhi(acc);
            double held = bbdOut, ga[4], gb[4];                       // ga = Gamma(T - last edge time)
            for (int r = 0; r < 4; r++) ga[r] = rc.GT[r];
            phase += fc * T;
            double nsc = -1, ifc = 0;                                     // the hiss's level and 1 / fc: once a tick, when an edge needs them
            while (phase >= 1.0) {
                phase -= 1.0;
                if (ifc == 0) ifc = 1 / fc;
                double te = std::min(T, std::max(0.0, T - phase * ifc));  // edge time inside this tick
                double xin = y0 + (aaY - y0) * (te * fi);                 // the filter's output at the edge (fi = 1 / T)
                double s = bbdThd ? xin + thdA * xin * xin : xin;         // MN3007 2nd-harmonic distortion
                int rd = head - lag; if (rd < 0) rd += D;
                double out = fifo[rd];                                     // the sample taken 512 edges ago
                fifo[head] = s; head = head + 1 == D ? 0 : head + 1;
                if (noise) { if (nsc < 0) nsc = noiseScale * std::sqrt(fc / 2 / 20e3); out += nsc * gauss(); }
                rc.gamma(T - te, gb);                                     // the held level ran from the last edge to here
                for (int r = 0; r < 4; r++) { acc[r] += (ga[r] - gb[r]) * held; ga[r] = gb[r]; }
                held = out;
            }
            for (int r = 0; r < 4; r++) acc[r] += ga[r] * held;
            bbdOut = held;
            for (int r = 0; r < 4; r++) xr[r] = acc[r];
            double yr = skipRecon ? held : rc.y(xr, held);
            if (tapRecon) tapRecon->push_back(yr);
            return yr;
        });
    }

private:
    double gauss() {                                                      // Box-Muller on xorshift
        auto u = [&]() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return ((rng >> 11) + 0.5) * (1.0 / 9007199254740992.0); };
        if (haveSpare) { haveSpare = false; return spare; }
        double a = u(), b = u(), r = std::sqrt(-2 * lnUnit(a)), sn, cs;
        sinCos2Pi(b, sn, cs); spare = r * sn; haveSpare = true;
        return r * cs;
    }
public:   // (public for tools/ce2test.cpp, which checks them against libm)
    // Box-Muller's log and sin/cos written out, no libm call (the hiss spent 15 % of the pedal's time in libm's log and
    // sincos). Within a few ulp of libm (tools/ce2test.cpp checks them), so the hiss is the same numbers to ~1e-16.
    static double lnUnit(double a) {                                     // ln a, a a normal double in (0, 1)
        uint64_t bits; std::memcpy(&bits, &a, 8);
        int e = (int)((bits >> 52) & 0x7ff) - 1022; bits = (bits & 0x000fffffffffffffull) | 0x3fe0000000000000ull;
        double m; std::memcpy(&m, &bits, 8);                              // a = m 2^e, m in [1/2, 1)
        if (m < 0.70710678118654752) { m *= 2; e--; }                     // m in [sqrt 1/2, sqrt 2)
        double s = (m - 1) / (m + 1), z = s * s, p = 1.0 / 21;            // ln m = 2 atanh s = 2 s (1 + z/3 + z^2/5 ...)
        for (int k = 19; k >= 1; k -= 2) p = p * z + 1.0 / k;
        return e * 6.93147180369123816490e-01 + (2 * s * p + e * 1.90821492927058770002e-10);   // ln 2 in two parts
    }
    static void sinCos2Pi(double b, double &sn, double &cs) {           // sin and cos of 2 pi b, b in [0, 1)
        double t = 4 * b; int q = (int)(t + 0.5);                          // whole quarter turns off exactly
        double x = (t - q) * 1.57079632679489661923, z = x * x;            // |x| <= pi/4: Taylor to x^17 and x^18
        static constexpr double kS[] = {-1.0 / 6, 1.0 / 120, -1.0 / 5040, 1.0 / 362880, -1.0 / 39916800, 1.0 / 6227020800.0,
                                        -1.0 / 1307674368000.0, 1.0 / 355687428096000.0};
        static constexpr double kC[] = {-1.0 / 2, 1.0 / 24, -1.0 / 720, 1.0 / 40320, -1.0 / 3628800, 1.0 / 479001600,
                                        -1.0 / 87178291200.0, 1.0 / 20922789888000.0, -1.0 / 6402373705728000.0};
        double s = kS[7], c = kC[8];
        for (int k = 6; k >= 0; k--) s = s * z + kS[k];
        for (int k = 7; k >= 0; k--) c = c * z + kC[k];
        s = x + x * z * s; c = 1 + z * c;
        switch (q & 3) { case 0: sn = s; cs = c; break; case 1: sn = c; cs = -s; break; case 2: sn = -s; cs = -c; break; default: sn = -c; cs = s; }
    }
private:
    double fi = 192000, T = 1 / 192000.0; int R = 4;
    SKFilter aa, rc; double xa[4] = {}, xr[4] = {};
    audio::StreamOversampler os; std::vector<double> dryLine, fifo; int di = 0, head = 0, lat = 0;
    double uPrev = 0, aaY = 0, bbdOut = 0, phase = 0, noiseScale = 0, thdA = 0;
    static constexpr uint64_t kSeed = 0x9E3779B97F4A7C15ull;
    uint64_t rng = kSeed; bool haveSpare = false; double spare = 0;
};

// ---------------- F: the LFO, closed form ----------------
// The triangle (volts about VR) ramps at the Rate pot's share of the square wave and turns at the Schmitt trigger's
// two thresholds; Depth's share of it reaches Q4's base through R35 + C21; Q4's emitter (the follower, solved for
// its base current) sets the clock.
struct Lfo {
    double tri = 0, vb = 0, ve = 0, dVe = 0; bool sqHigh = true;
    double slopeHi = 0, slopeLo = 0, triLo = 0, triHi = 0, depth = 0, rtot = 0, decay = 0, dt = 0, vr = 4.5;

    void knobs(double rate, double d, double step) {
        dt = step;
        double ra = kVR1 * (1 - rate), rb = kVR1 * rate + kR31;                 // VR1 from the square / to R31
        double frac = rb / (kVR1 + kR31), rth = ra * rb / (ra + rb);             // the wiper's Thevenin
        double k = frac / ((rth + kR32) * kC19);                                 // integrator V/s per volt of square
        slopeHi = -(kTLhi - vr) * k; slopeLo = -(kTLlo - vr) * k;               // IC2b inverts
        triLo = -(kTLhi - vr) * kR29 / kR30; triHi = (vr - kTLlo) * kR29 / kR30;
        depth = d; rtot = kR35 + kVR2 * d * (1 - d);
        decay = std::exp(-dt / (rtot * kC21));
    }
    // Q4: vbase = ve + Vbe(ie = ve / 9k4), by Newton from guess; *slope = dve / dvbase at the answer
    double emitter(double vbase, double guess, double *slope = nullptr) const {
        constexpr double ree = kR36 + kR37, isE = kIsQ945 * (1 + 1 / kBetaQ945), iRee = 1 / ree, iIsE = 1 / isE;
        double v = std::max(1e-3, guess), df = 1;
        for (int i = 0; i < 4; i++) {
            double ie = v * iRee, f = v + kVT * std::log(ie * iIsE + 1) - vbase; df = 1 + kVT * iRee / (ie + isE);
            double step = f / df; v = std::max(1e-6, v - step);
            if (std::fabs(step) < 1e-7) break;   // Newton is quadratic here: the next step would be under one ulp of v
        }
        if (slope) *slope = 1 / df;
        return v;
    }
    void start() {                                                              // at rest: the triangle at VR
        tri = 0; sqHigh = true; vb = vr - 0.6; ve = vb - 0.6;
        for (int i = 0; i < 50; i++) { ve = emitter(vb, ve); vb = vr - ve / ((kR36 + kR37) * (kBetaQ945 + 1)) * rtot; }
        ve = emitter(vb, ve, &dVe);
    }
    void step() {
        double t0 = tri, left = dt;
        while (left > 0) {
            double s = sqHigh ? slopeHi : slopeLo, target = sqHigh ? triLo : triHi, need = (target - tri) / s;
            if (need <= left) { tri = target; sqHigh = !sqHigh; left -= need; }
            else { tri += s * left; left = 0; }
        }
        double w = vr + depth * 0.5 * (t0 + tri);                                // DEPTH wiper (Thevenin source)
        double ib = ve / ((kR36 + kR37) * (kBetaQ945 + 1)), vinf = w - ib * rtot;
        double vb0 = vb; vb = vinf + (vb - vinf) * decay;                      // R35 + wiper into C21
        ve = emitter(vb, ve + (vb - vb0) * dVe, &dVe);                          // from where the last answer's slope points: 1-2 steps
    }
};

// ---------------- the pedal ----------------
class Engine {
public:
    // for tools/ce2test.cpp (and nothing else): leave at their defaults in the plugin
    bool noise = true, wetOnly = false, dryOnly = false, skipRecon = false, bbdThd = true; int stages = kStages;
    double holdFcp = 0;                        // > 0: the BBD clock held at this frequency (Hz) instead of the LFO's
    double lastFcp = 0, lastVe = 0;            // the BBD clock and Q4's emitter at the end of the last process()
    std::vector<double> *tapRecon = nullptr;

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        bbd.prepare(fs); R = bbd.oversample(); invLfoTicks = 1.0 / (R * kLfoDiv);
        // A: Q1's bias (R2 470k from the 4.5 V divider), then its small-signal follower
        double ie = 3.9e-4, vr = 4.5;
        for (int i = 0; i < 200; i++) { double ib = ie / (kBetaQ732 + 1); vr = 4.5 - ib * kVRth; double vb = vr - ib * kR2; ie = (vb - kVT * std::log(ie * kBetaQ732 / (kBetaQ732 + 1) / kIsQ732 + 1)) / kR3; }
        double gm = ie * kBetaQ732 / (kBetaQ732 + 1) / kVT, rpi = kBetaQ732 / gm, b1 = kBetaQ732 + 1;
        double rin = rpi + b1 * (kR3 * kR4 / (kR3 + kR4)), zb = kR2 * rin / (kR2 + rin);           // Q1's input || R2
        double g = b1 * kR3 / (rpi + kR1 + b1 * kR3), rth = 1 / (1 / kR3 + b1 / (rpi + kR1));         // emitter Thevenin
        double t3 = (kR4 + kR5) * kC3;
        inHP.analog(0, g * kC1 * zb, 0, 1, kC1 * (kR1 + zb), 0, fs);                                  // C1 into the buffer
        preY.analog(0, kC2, kC2 * t3, 1, t3 + kC2 * rth + kC2 * kR4, t3 * kC2 * rth + kC2 * kR4 * kR5 * kC3, fs);  // C2 into R4 || (R5 + C3)
        preZf.analog(-kR6, 0, 0, 1, kR6 * kC4, 0, fs);                                                // R6 || C4, inverting
        preLo = k4558lo - vr; preHi = k4558hi - vr;
        // E: the wet branch's current into IC1b, the de-emphasis, the output coupling
        double rw = kR22 + kSwitchOn, rp = kR20 * rw / (kR20 + rw);
        wetY.analog(0, kR20 / (kR20 + rw) * kC14, 0, 1, kC14 * rp, 0, fs);
        deZf.analog(-1, -kR23 * kC15, 0, 1 / kR24, kR23 * kC15 / kR24 + kC15 + kC16, kC16 * kR23 * kC15, fs);
        double rl = kR26 * kRload / (kR26 + kRload);
        outHP.analog(0, kC17 * rl, 0, 1, kC17 * (rl + kR25), 0, fs);
        deLo = k4558lo - 4.5; deHi = k4558hi - 4.5;
        applied[0] = applied[1] = -1;
        reset();
    }
    void reset() {
        bbd.reset();
        for (Section *s : {&inHP, &preY, &preZf, &wetY, &deZf, &outHP}) s->reset();
        lfo.knobs(k[0], k[1], kLfoDiv / fs); applied[0] = k[0]; applied[1] = k[1];
        lfo.start(); fcpA = fcpB = 0.5 * kClock(lfo.ve); lfoCount = 0;
    }
    void set(int id, float value) { if (id >= 0 && id < 2) k[id] = std::min(1.0, std::max(0.0, value / 100.0)); }
    int latency() const { return bbd.latency(); }
    double tail() const { return 0.5; }

    void process(float *Lb, float *Rb, int n) {
        if (k[0] != applied[0] || k[1] != applied[1]) { lfo.knobs(k[0], k[1], kLfoDiv / fs); applied[0] = k[0]; applied[1] = k[1]; }
        bbd.noise = noise; bbd.skipRecon = skipRecon; bbd.bbdThd = bbdThd; bbd.stages = stages; bbd.tapRecon = tapRecon;
        for (int i = 0; i < n; i++) {
            Lb[i] = (float)tick(Lb[i]);
            if (Rb != Lb) Rb[i] = Lb[i];
        }
        lastVe = lfo.ve; lastFcp = holdFcp > 0 ? holdFcp : fcpB;
    }
    double fcpAt(double ve) const { return 0.5 * kClock(ve); }
    const Bucket &bucket() const { return bbd; }
    const Lfo &lfoState() const { return lfo; }

private:
    static constexpr int kLfoDiv = 8;
    double tick(double vin) {
        // F: one LFO step every kLfoDiv host samples; the clock is interpolated in between
        if (lfoCount == 0) { fcpA = fcpB; lfo.step(); fcpB = 0.5 * kClock(lfo.ve); }
        double fc[16];
        for (int ph = 0; ph < R; ph++)
            fc[ph] = holdFcp > 0 ? holdFcp : fcpA + (fcpB - fcpA) * ((lfoCount * R + ph + 1.0) * invLfoTicks);
        lfoCount = lfoCount + 1 == kLfoDiv ? 0 : lfoCount + 1;
        // A
        double pre = rail(preZf.run(preY.run(inHP.run(vin))), preLo, preHi);
        // B, C, D
        double dry, wet = bbd.tick(pre, fc, dry);
        // E
        double into = (wetOnly ? 0.0 : dry / kR21) + wetY.run(dryOnly ? 0.0 : wet);
        return outHP.run(rail(deZf.run(into), deLo, deHi));
    }

    double fs = 48000; int R = 4;
    double k[2] = {0.5, 0.5}, applied[2] = {-1, -1};
    Section inHP, preY, preZf, wetY, deZf, outHP; double preLo = -3.3, preHi = 3.3, deLo = -3.3, deHi = 3.3;
    Bucket bbd; Lfo lfo; double fcpA = 0, fcpB = 0; int lfoCount = 0; double invLfoTicks = 1.0 / 32;
};

}  // namespace ce2
