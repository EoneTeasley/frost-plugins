// The Dallas Arbiter Fuzz Face (1966-), Hendrix's main fuzz and one of Stevie Ray Vaughan's, as a LIGHT Frost suite
// pedal (FrostSuite/kit/pedal.hpp shape). His rule, 2026-11-22: the circuit is the GUIDE, not the engine -- no circuit
// is solved per sample in the plugin (FrostSuite/SUITE.md "Circuits are guides"). The part-by-part circuit is still
// solved, offline only, in tools/fuzzfaceref.hpp, and tools/fuzzfacetest.cpp grades this engine against it.
//
// SOURCES (schematics/fuzzface-SOURCE.txt has the quoted lines):
//  - Fuzz Central's "Fuzz Face PNP Ge." and "Fuzz Face NPN Silicon" (schematics/fuzzface-pnp-ge.gif, -npn-si.gif):
//    2.2 uF in, Q1 33k collector, Q2 base on Q1 collector, 100k from Q2 emitter to Q1 base, Fuzz 1k B from Q2 emitter
//    to ground with 20 uF from its wiper to ground, 8K2 + 470 (330 on silicon) to the battery, 0.01 uF from their
//    junction to Volume 500k A.
//  - R.G. Keen, "The Technology of the Fuzz Face": the bias ("about half a volt" on Q1's collector), the second
//    stage's gain ("a low of about 8"), the very low input impedance, soft clipping on one side then hard.
//  - Analog Man: the reissue's bias trim in place of the 33k (10k + 100k trim), Q2's "SWEET SPOT ... about 5 volts".
//
// WHAT COMES FROM THE CIRCUIT, AND WHEN. On a knob change (never per sample), from the schematic's values:
//  1. the DC bias point: Ebers-Moll + leakage for both transistors, four node equations, Newton (designDC);
//  2. the small-signal circuit around that point (a 6-node real solve) with the 20 uF open and shorted, plus the
//     resistance that cap sees (its time constant). With the input driven, the 20 uF is the only reactive part
//     between Q1's base and the output junction, so every gain there -- and the current the input draws, i.e. the
//     input impedance the guitar sees -- is EXACTLY first order: (lo + hi s tau) / (1 + s tau);
//  3. where each stage clips: Q1 saturates when its collector falls to Vce(sat) ("mushy", Keen) and cuts off when its
//     current runs out; Q2's junction as a curve (Ebers-Moll driven through Q1's 33k: rho = source / r-pi) that cuts
//     off at zero current, and a knee where its collector meets its emitter. All from the bias of (1), so Bias and
//     Temperature move the clipping like they move the real pedal's.
// THE AUDIO PATH (2x oversampled at 44.1/48 kHz; nothing allocated, nothing solved):
//  pickup emf -> guitar.hpp's filter, loaded by this pedal's frequency-dependent input impedance (that loading is the
//  clean-up when the guitar is rolled back) -> the 2.2 uF into it (to Q1's base) -> first order to Q1's collector ->
//  Q1's knees -> first order to the output junction -> as Q2's collector current through its junction curve and
//  saturation knee -> x 470 (330) -> down to the host rate -> the 0.01 uF into the Volume pot -> the pot's share.
//
// DEVICES -- what is published and what is picked:
//  Germanium (NKT275 / AC128 class, PNP, positive ground): gain Q1 70, Q2 110 (Keen: "70-100 ... 90 to 130"; Fuzz
//   Central: 70 / 120). Is 4.0 uA FITTED so the stock pedal's Q1 collector sits at Keen's "about half a volt"; Q2's
//   collector is then PREDICTED (5.7 V; Analog Man "about 5 volts"). Leakage Iceo 50 uA per transistor at 25 C
//   (Keen: "100uA is common"; a selected pair), total Icbo doubling every 10 C. Reverse gain 5 (picked).
//  Silicon (BC108C / BC183L class, NPN): gain 500 (Keen: "typically 500"), Is 18 fA (a common BC108 SPICE set),
//   reverse gain 2 (picked), no leakage. Both: Is by the SPICE temperature law (Eg 0.67 / 1.11 eV, XTI 3), gain as
//   (T/T0)^1.5, Is moved so Vbe is right at 0.3 mA with the fixed 300 K thermal voltage.
// NOT MODELLED: junction capacitances, the battery's resistance, the footswitch; the feedback through the 100k is in
//  the small-signal gains but not re-solved while the stages clip.
// KNOBS: Fuzz = the 1k B pot (clockwise moves the wiper and the 20 uF toward Q2's emitter). Volume = 500k A.
//  Bias = the reissue trimmer as Q1's collector resistor, 11k..99k on an even-ratio knob, 50% = the stock 33k;
//  clockwise raises Q2's collector voltage. Guitar volume / Guitar tone = guitar.hpp's knobs (one name everywhere).
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "guitar.hpp"
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace fuzzface {

using guitar::audioTaper;

enum { kFuzz = 0, kVolume, kTransistors, kGuitarVolume, kBias, kTemperature, kGuitarTone };   // only ever APPEND
enum Kind { Germanium = 0, Silicon = 1, kKinds };
inline constexpr const char *kTransistorNames[] = {"Germanium (NKT275 / AC128)", "Silicon (BC108C / BC183L)"};
inline constexpr frost::Param kParams[] = {
    {"Fuzz", 0, 100, 100, frost::Unit::Percent},
    {"Volume", 0, 100, 85, frost::Unit::Percent},
    {"Transistors", 0, kKinds - 1, Germanium, frost::Unit::Indexed, kTransistorNames},
    guitar::kParams[guitar::kVolume],
    {"Bias", 0, 100, 50, frost::Unit::Percent},
    {"Temperature C", 0, 45, 25, frost::Unit::Generic},
    guitar::kParams[guitar::kTone],
};
inline constexpr frost::PedalInfo kInfo = {"Fuzz Face circuit", "FzFc", "FuzzFace", kParams, std::size(kParams), frost::Io::MonoIn};

// ---- the schematic's values ----
inline constexpr double kSupply = 9.0, kCin = 2.2e-6, kR1 = 33e3, kRfb = 100e3, kFuzzPot = 1e3, kCfuzz = 20e-6;
inline constexpr double kRc2 = 8.2e3, kRtopGe = 470, kRtopSi = 330, kCout = 0.01e-6, kVolPot = 500e3, kLoad = 1e6;
inline constexpr double kVT = 0.025852;          // thermal voltage at 300 K (the same number as mna::VT)
inline constexpr double kVceSat = 0.05;          // where a transistor's collector stops (picked: small-signal parts)

inline double biasR1(double knob01) { return kR1 * std::pow(3.0, 2 * std::clamp(knob01, 0.0, 1.0) - 1); }
inline double potFrac(double f) { return std::clamp(f, 1e-4, 1 - 1e-4); }

struct Device { double Is, Bf, Br, Icbo; };      // one transistor at a temperature, in fixed-VT terms
struct Pair { bool pnp; Device q1, q2; double rTop; };

inline constexpr double kIsGe = 4.0e-6;          // fitted: the stock Q1 collector at Keen's "about half a volt", 25 C
inline Pair devices(int kind, double tempC) {
    const double k = 8.617333e-5, Tr = 298.15, Tv = kVT / k, T = tempC + 273.15, I0 = 0.3e-3;
    auto at = [&](double Is25, double Bf25, double Br, double Eg, double Iceo25) {
        double IsT = Is25 * std::pow(T / Tr, 3.0) * std::exp(Eg / k * (1 / Tr - 1 / T));
        Device d;
        d.Is = I0 * std::exp(-(T / Tv) * std::log(I0 / IsT));      // same Vbe at I0 with the fixed VT
        d.Bf = Bf25 * std::pow(T / Tr, 1.5); d.Br = Br;
        // total collector-base leakage doubles every 10 C; Ebers-Moll already leaks Is / Br, the extra is the rest
        d.Icbo = std::max(0.0, Iceo25 / (Bf25 + 1) * std::pow(2.0, (tempC - 25) / 10) - d.Is / Br);
        return d;
    };
    Pair p;
    if (kind == Germanium) { p.pnp = true; p.q1 = at(kIsGe, 70, 5, 0.67, 50e-6); p.q2 = at(kIsGe, 110, 5, 0.67, 50e-6); p.rTop = kRtopGe; }
    else { p.pnp = false; p.q1 = at(18e-15, 500, 2, 1.11, 0); p.q2 = at(18e-15, 500, 2, 1.11, 0); p.rTop = kRtopSi; }
    return p;
}

// Ebers-Moll (transport form) + the leakage source, NPN sense: currents INTO the device, and their slopes
struct EM { double ic, ib, dic_dvbe, dic_dvbc, dib_dvbe, dib_dvbc; };
inline EM em(const Device &d, double vbe, double vbc) {
    double ebe = std::exp(vbe / kVT), ebc = std::exp(vbc / kVT);
    EM r;
    r.ic = d.Is * (ebe - ebc) - d.Is / d.Br * (ebc - 1) + d.Icbo;
    r.ib = d.Is / d.Bf * (ebe - 1) + d.Is / d.Br * (ebc - 1) - d.Icbo;
    r.dic_dvbe = d.Is * ebe / kVT; r.dic_dvbc = -d.Is * ebc / kVT - d.Is / d.Br * ebc / kVT;
    r.dib_dvbe = d.Is / d.Bf * ebe / kVT; r.dib_dvbc = d.Is / d.Br * ebc / kVT;
    return r;
}

// The DC point, NPN-sense volts (the germanium board's are the negatives): four node equations, Newton.
struct DC { double vb1, vc1, ve2, vc2; };
inline DC designDC(int kind, double tempC, double r1) {
    Pair p = devices(kind, tempC); double rc = kRc2 + p.rTop;
    double x[4] = {kind == Germanium ? 0.1 : 0.6, kind == Germanium ? 0.5 : 1.2, kind == Germanium ? 0.4 : 0.6, 4.5};
    auto F = [&](const double *v, double *f) {
        EM a = em(p.q1, v[0], v[0] - v[1]), b = em(p.q2, v[1] - v[2], v[1] - v[3]);
        f[0] = (v[2] - v[0]) / kRfb - a.ib;                              // Q1 base: fed by the 100k
        f[1] = (kSupply - v[1]) / r1 - a.ic - b.ib;                      // Q1 collector / Q2 base
        f[2] = (b.ic + b.ib) - (v[2] / kFuzzPot + (v[2] - v[0]) / kRfb); // Q2 emitter: the whole 1k pot at DC
        f[3] = (kSupply - v[3]) / rc - b.ic;                             // Q2 collector: 8.2k + 470 / 330
    };
    for (int it = 0; it < 200; it++) {
        double f[4], J[4][5]; F(x, f);
        for (int j = 0; j < 4; j++) { double y[4] = {x[0], x[1], x[2], x[3]}, g[4], h = 1e-7; y[j] += h; F(y, g); for (int i = 0; i < 4; i++) J[i][j] = (g[i] - f[i]) / h; }
        for (int i = 0; i < 4; i++) J[i][4] = -f[i];
        for (int i = 0; i < 4; i++) { int pv = i; for (int r = i + 1; r < 4; r++) if (std::fabs(J[r][i]) > std::fabs(J[pv][i])) pv = r;
            for (int c = 0; c < 5; c++) std::swap(J[i][c], J[pv][c]);
            for (int r = i + 1; r < 4; r++) { double q = J[r][i] / J[i][i]; for (int c = i; c < 5; c++) J[r][c] -= q * J[i][c]; } }
        double dx[4]; for (int i = 3; i >= 0; i--) { double s = J[i][4]; for (int c = i + 1; c < 4; c++) s -= J[i][c] * dx[c]; dx[i] = s / J[i][i]; }
        double m = 0; for (int i = 0; i < 4; i++) { dx[i] = std::clamp(dx[i], -0.05, 0.05); x[i] += dx[i]; m = std::max(m, std::fabs(dx[i])); }
        if (m < 1e-12) break;
    }
    return {x[0], x[1], x[2], x[3]};
}

struct Knobs { double fuzz = 1, volume = 0.85, guitar = 1, bias = 0.5, tempC = 25, tone = 1; };

// The small-signal circuit around the DC point (coupling caps shorted). Nodes B1 C1 E2 W C2 OJ; the 20 uF from the
// Fuzz pot's wiper W to ground is a conductance gCap (0 = open, large = a short). Two ways to drive it:
//   drive B1 at 1 V              -> the voltages at C1 and OJ and the current the source puts into B1;
//   ground B1, push 1 A into W   -> the voltage at W, i.e. the resistance the fuzz cap sees (its time constant).
// One transistor's small-signal slopes stamped into a nodal admittance matrix Y (anything indexable Y[i][j], real or
// complex; node -1 = ground), linearised at vbe / vbc. The engine's design and the test's hand model both use this.
template <class M>
inline void stampBJT(M &Y, const Device &dv, int C, int B, int E, double vbe, double vbc) {
    EM e = em(dv, vbe, vbc);
    auto row = [&](int node, double sign, double dvbe, double dvbc) {   // current INTO the device at node
        if (node < 0) return;
        double k1 = sign * dvbe, k2 = sign * dvbc;                     // vbe = vB - vE, vbc = vB - vC
        Y[node][B] += k1 + k2; if (E >= 0) Y[node][E] -= k1; Y[node][C] -= k2;
    };
    row(C, 1, e.dic_dvbe, e.dic_dvbc); row(B, 1, e.dib_dvbe, e.dib_dvbc);
    row(E, -1, e.dic_dvbe + e.dib_dvbe, e.dic_dvbc + e.dib_dvbc);
}

struct SS { double vc1, voj, iin, vw; };
inline SS smallSignal(const Pair &p, const DC &d, double r1, double fTop, double fBot, double gCap, double rOutLoad, bool intoW) {
    enum { B1, C1, E2, W, C2, OJ, N };
    double Y[N][N] = {};
    auto G = [&](int a, int b, double g) { if (a >= 0) Y[a][a] += g; if (b >= 0) Y[b][b] += g; if (a >= 0 && b >= 0) { Y[a][b] -= g; Y[b][a] -= g; } };
    stampBJT(Y, p.q1, C1, B1, -1, d.vb1, d.vb1 - d.vc1);
    G(C1, -1, 1 / r1);
    stampBJT(Y, p.q2, C2, C1, E2, d.vc1 - d.ve2, d.vc1 - d.vc2);
    G(E2, B1, 1 / kRfb); G(E2, W, 1 / std::max(fTop, 1e-3)); G(W, -1, 1 / std::max(fBot, 1e-3) + gCap);
    G(C2, OJ, 1 / kRc2); G(OJ, -1, 1 / p.rTop + 1 / rOutLoad);
    // unknowns C1 E2 W C2 OJ; B1 is the source (1 V, or 0 V with 1 A into W)
    const int M = 5; double A[M][M + 1];
    for (int i = 0; i < M; i++) { for (int j = 0; j < M; j++) A[i][j] = Y[i + 1][j + 1]; A[i][M] = intoW ? (i + 1 == W ? 1.0 : 0.0) : -Y[i + 1][B1]; }
    for (int i = 0; i < M; i++) { int pv = i; for (int r = i + 1; r < M; r++) if (std::fabs(A[r][i]) > std::fabs(A[pv][i])) pv = r;
        for (int c = 0; c <= M; c++) std::swap(A[i][c], A[pv][c]);
        for (int r = i + 1; r < M; r++) { double q = A[r][i] / A[i][i]; for (int c = i; c <= M; c++) A[r][c] -= q * A[i][c]; } }
    double x[M]; for (int i = M - 1; i >= 0; i--) { double s = A[i][M]; for (int c = i + 1; c < M; c++) s -= A[i][c] * x[c]; x[i] = s / A[i][i]; }
    double v[N] = {intoW ? 0.0 : 1.0, x[0], x[1], x[2], x[3], x[4]}, iin = 0;
    for (int j = 0; j < N; j++) iin += Y[B1][j] * v[j];
    return {v[C1], v[OJ], iin, v[W]};
}

// Everything the audio path needs, worked out from the circuit for one transistor kind at one set of knobs.
// With B1 driven, the 20 uF is the only reactive part between B1 and the output junction, so every gain there is
// EXACTLY first order: H(s) = (Hlo + Hhi s tau) / (1 + s tau), Hlo with the cap open, Hhi with it shorted, tau = 20 uF
// times the resistance it sees. The same holds for the current into B1, so the input impedance moves with frequency.
struct Design {
    double s = 1;                    // +1 NPN; -1 PNP (the mirror image)
    DC dc; double tau = 0;           // the fuzz cap's time constant
    double iLo = 0, iHi = 0;         // current into B1 per volt on B1 (cap open / shorted): 1 / input impedance
    double aLo = 0, aHi = 0;         // B1 -> Q1 collector
    double hLo = 0, hHi = 0;         // B1 -> output junction
    double q1Down = 0, q1Knee = 0;   // how far Q1's collector can fall before it saturates, and the knee width
    double q1Up = 0;                 // how far it can rise before Q1 cuts off (its bias current x its load)
    double ic2 = 0, ic2Up = 0, ic2Knee = 0, rTop = 470;   // Q2: bias current, room to saturation, knee
    double rho2 = 0;                 // Q2 base drive: source resistance (+ unbypassed emitter) over its r-pi
    double outLevel = 1, outHpfHz = 0;
    double zinAt(double hz) const {  // |input impedance| at a frequency (for the tests and the notes)
        std::complex<double> st(0, 2 * M_PI * hz * tau);
        return std::abs((1.0 + st) / (iLo + iHi * st));
    }
    // the guitar's load: the 2.2 uF in series with the input impedance, as an admittance in s
    guitar::Load load() const {
        guitar::Load l; l.yn = {0, kCin * iLo, kCin * iHi * tau}; l.yd = {iLo, iHi * tau + kCin, kCin * tau}; return l;
    }
};
inline Design design(int kind, const Knobs &k) {
    Design g; Pair p = devices(kind, k.tempC); g.s = p.pnp ? -1 : 1; g.rTop = p.rTop;
    double r1 = biasR1(k.bias); g.dc = designDC(kind, k.tempC, r1);
    double fz = potFrac(k.fuzz), fTop = kFuzzPot * (1 - fz), fBot = kFuzzPot * fz;
    double vb = potFrac(audioTaper(k.volume)), vTop = kVolPot * (1 - vb), vBotL = kVolPot * vb * kLoad / (kVolPot * vb + kLoad);
    double rOut = vTop + vBotL;
    SS lo = smallSignal(p, g.dc, r1, fTop, fBot, 0, rOut, false), hi = smallSignal(p, g.dc, r1, fTop, fBot, 1e6, rOut, false);
    SS th = smallSignal(p, g.dc, r1, fTop, fBot, 0, rOut, true);
    g.tau = kCfuzz * th.vw;
    g.iLo = lo.iin; g.iHi = hi.iin; g.aLo = lo.vc1; g.aHi = hi.vc1; g.hLo = lo.voj; g.hHi = hi.voj;
    g.q1Down = g.dc.vc1 - kVceSat; g.q1Knee = std::min(0.5 * g.q1Down, std::max(0.02, g.dc.vb1));
    g.q1Up = kVT * std::fabs(g.aHi);
    double rc = kRc2 + p.rTop;
    g.ic2 = (kSupply - g.dc.vc2) / rc;
    g.ic2Up = std::max(1e-7, (kSupply - g.dc.ve2 - kVceSat) / rc - g.ic2);
    g.ic2Knee = 0.1 * std::min(g.ic2, g.ic2Up);
    {   EM e2 = em(p.q2, g.dc.vc1 - g.dc.ve2, g.dc.vc1 - g.dc.vc2);
        double rpi = 1 / e2.dib_dvbe; g.rho2 = (r1 + (p.q2.Bf + 1) * fTop) / rpi; }
    g.outLevel = vBotL / rOut;
    g.outHpfHz = 1 / (2 * M_PI * kCout * (rOut + p.rTop));
    return g;
}

// a C1-smooth clamp: straight inside [lo + k, hi - k], quadratic knees of width 2k, flat outside
inline double knee(double x, double lo, double hi, double k) {
    if (x > hi - k) { if (x >= hi + k) return hi; double d = x - (hi - k); return x - d * d / (4 * k); }
    if (x < lo + k) { if (x <= lo - k) return lo; double d = (lo + k) - x; return x + d * d / (4 * k); }
    return x;
}

// A junction driven through a resistance: y = dIc / Ic for the drive u = (the linear small-signal dIc) / Ic.
// Solves u (1 + rho) = rho y + ln(1 + y) (Ebers-Moll, rho = source resistance / r-pi) into a table on a knob change;
// per sample it is a lookup. rho = 0 is pure voltage drive (exponential), large rho is current drive (straight).
// It cuts off smoothly at y = -1 by itself.
struct Junction {
    static constexpr int N = 512;
    double u0 = -1, du = 1, y[N + 1] = {};
    void build(double rho, double yTop) {
        auto uOf = [&](double v) { return (rho * v + std::log1p(v)) / (1 + rho); };
        u0 = uOf(-0.9995); double u1 = uOf(std::max(yTop, 0.5)); du = (u1 - u0) / N;
        double v = -0.9995;
        for (int i = 0; i <= N; i++) {
            double u = u0 + i * du;
            for (int it = 0; it < 60; it++) {   // Newton on rho v + ln(1 + v) = u (1 + rho), from the last point
                double f = rho * v + std::log1p(v) - u * (1 + rho), df = rho + 1 / (1 + v);
                double nv = v - f / df; if (nv <= -1) nv = 0.5 * (v - 1); if (std::fabs(nv - v) < 1e-13) { v = nv; break; } v = nv;
            }
            y[i] = v;
        }
    }
    double eval(double u) const {
        double t = (u - u0) / du; if (t <= 0) return y[0]; if (t >= N) return y[N] + (u - (u0 + N * du)) * (y[N] - y[N - 1]) / du;
        int i = (int)t; double f = t - i; return y[i] + f * (y[i + 1] - y[i]);
    }
};

inline constexpr double kOversampledRate = 88200.0;   // the clipping runs here (2x at 44.1 / 48 kHz)
inline constexpr double kVoltsPerFS = 1.0;            // 1 V of pickup emf = 0 dBFS in; 1 V out = 0 dBFS

class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate; R = std::max(1, (int)std::lround(kOversampledRate / fs)); fsHi = fs * R;
        os.prepare(R, 32);                              // the suite's one streaming oversampler (audio.hpp)
        gtr.prepare(fsHi);
        redesign(); reset(); sinceDesign = kRedesignEvery;
    }
    void reset() {
        os.reset(); gtr.reset(); toB1.reset(); toC1.reset(); toOJ.reset(); outHpf.reset();
    }
    void set(int id, float v) {
        Knobs n = kn;
        switch (id) {
            case kFuzz: n.fuzz = v / 100.0; break;
            case kVolume: n.volume = v / 100.0; break;
            case kTransistors: { int a = std::clamp((int)std::lround(v), 0, kKinds - 1); if (a != kind) { kind = a; dirty = true; } return; }
            case kGuitarVolume: n.guitar = v / 100.0; break;
            case kBias: n.bias = v / 100.0; break;
            case kTemperature: n.tempC = v; break;
            case kGuitarTone: n.tone = v / 100.0; break;
            default: return;
        }
        if (n.fuzz != kn.fuzz || n.volume != kn.volume || n.guitar != kn.guitar || n.bias != kn.bias || n.tempC != kn.tempC || n.tone != kn.tone) { kn = n; dirty = true; }
    }
    void process(float *Lb, float *Rb, int n) {
        // a knob move redesigns from the circuit numbers (~50 us); under automation, at most once per kRedesignEvery
        // host samples (5 ms at 48 kHz), so a knob moving on every call costs a fixed share, not one design per call
        if (dirty && sinceDesign >= kRedesignEvery) redesign();
        sinceDesign += n;
        for (int i = 0; i < n; i++) Lb[i] = (float)(processV(Lb[i] * kVoltsPerFS) / kVoltsPerFS);
        if (Rb && Rb != Lb) std::copy(Lb, Lb + n, Rb);
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.05; }

    double processV(double volts) {                     // pickup volts in, output volts out
        double o = os.process(volts, [&](double u) { return core(u); });
        return outHpf.run(o) * d.outLevel;
    }
    // one oversampled step: the loaded guitar, the 2.2 uF into the input impedance, the two stages
    double core(double emf) {
        double vb = toB1.run(gtr.process(emf)) * d.s;                    // B1, NPN sense
        double v1 = knee(toC1.run(vb), -d.q1Down, d.q1Up, d.q1Knee);     // Q1: saturation / cutoff knees
        double vo = toOJ.run(v1);                                        // what Q2 would put on the junction
        double di = knee(d.ic2 * q2.eval(-vo / (d.rTop * d.ic2)), -d.ic2, d.ic2Up, d.ic2Knee);   // Q2: its junction, then saturation
        return -di * d.rTop * d.s;
    }
    int oversample() const { return R; }
    const Design &current() const { return d; }
    bool ignoreLoad = false;                            // test control only: the guitar driving 1 Mohm instead of the pedal

private:
    void redesign() {
        d = design(kind, kn);
        double c = 2 * fsHi, t = d.tau, C = kCin;
        gtr.set(kn.guitar, kn.tone);
        gtr.setLoad(ignoreLoad ? guitar::Load{1e6, 0} : d.load());
        // J -> B1: s Cin (1 + s tau) / ((iLo + iHi s tau) + s Cin (1 + s tau))
        toB1.analogHiFirst(C * t, C, 0, c, C * t, d.iHi * t + C, d.iLo, c);
        // B1 -> C1 and C1 -> OJ, each first order in the fuzz cap
        toC1.analogHiFirst(0, d.aHi * t, d.aLo, c, 0, t, 1, c);
        toOJ.analogHiFirst(0, d.hHi * t, d.hLo, c, 0, d.aHi * t, d.aLo, c);
        q2.build(d.rho2, (d.ic2Up + 2 * d.ic2Knee) / d.ic2);
        double wp = 2 * M_PI * d.outHpfHz; outHpf.analogHiFirst(0, 1, 0, 2 * fs, 0, 1, wp, 2 * fs);
        dirty = false; sinceDesign = 0;
    }
    static constexpr long kRedesignEvery = 256;
    long sinceDesign = kRedesignEvery;
    Knobs kn; int kind = Germanium; bool dirty = true; Design d;
    guitar::Pickup gtr; guitar::Biquad toB1, toC1, toOJ, outHpf;
    Junction q2;
    audio::StreamOversampler os;
    double fs = 44100, fsHi = 88200; int R = 2;
};

}  // namespace fuzzface
