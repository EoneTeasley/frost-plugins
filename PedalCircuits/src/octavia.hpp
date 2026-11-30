// The OCTAVIA: the octave-up fuzz on the Purple Haze solo, as a LIGHT Frost suite pedal (FrostSuite/kit/pedal.hpp
// shape). His rule, 2026-11-22: the circuit is the GUIDE, not the engine (FrostSuite/SUITE.md "Circuits are guides") --
// nothing here runs a netlist or a Newton solve per sample. Both real circuits are still simulated part by part,
// OFFLINE only, in src/octavia_circuit.hpp; tools/octaviatest.cpp checks that against hand math and grades THIS engine
// against it. Two real circuits, one VOICING knob:
//
//  0 TYCOBRAHE (default): the Tycobrahe Octavia (1970s, US), the pedal Stevie Ray Vaughan's tech named as SRV's
//    favourite, and the one widely said to be traced from a Roger Mayer unit: a transformer phase splitter feeding a
//    germanium full-wave rectifier -- the 1967 Mayer recipe. Schematic: Fuzz Central (Phillip Bryant),
//    fuzzcentral.ssguitar.com/octavia.php, "the only example that I know of that has the correct original
//    transistor part numbers": schematics/octavia-tycobrahe-fuzzcentral.gif (+ its parts list
//    octavia-tycobrahe-partslist.txt). Positive ground, AS DRAWN: the rail is -9 V, Q1 MPSA18 NPN, Q2/Q3 2N6519 PNP,
//    T1 Xicon 42TM022 (1.5k CT : 600 CT), D1/D2 1N34A germanium, Boost 1kB, Volume 500kA.
//  1 ROGER MAYER: Roger Mayer's own Octavia as he built it after 1970 ("by 1970 he had redesigned the circuit to use
//    all silicon transistors with no transformer"): a transistor phase splitter (Q3, 10k collector / 10k emitter)
//    feeding a silicon rectifier, then an emitter follower. Schematic: "Roger Mayer Octavia", drawn 20.01.2007 by
//    Gottfried Divos (analogguru), archived at web.archive.org/web/20131017075633/http://analogguru.an.ohost.de/193/
//    schematics/RogerMayer_Octavia.gif: schematics/octavia-rogermayer-divos-2007.gif. Q1 2N3906, Q2-Q4 MPSA13
//    Darlingtons, D1/D2 1N4148, Drive 10k reverse-log, Volume 1M log, 9 V negative ground.
//
// NOT FOUND (searched 2026-11-22: Fuzz Central, effectslayouts, tagboardeffects, analogguru via the Wayback Machine,
// Roger Mayer's site; diystompboxes and freestompboxes refuse scripted reads): a schematic of Mayer's own 1967-69
// TRANSFORMER units. The Tycobrahe trace is the transformer circuit that is on paper, so it is voicing 0.
//
// In BOTH circuits the octave rectifier comes AFTER the fuzz (Q1 + Q2/Q3 are one high-gain feedback pair, then the
// splitter and the two diodes), so the octave is made from an already squared-up note.
//
// WHAT COMES FROM THE CIRCUIT, AND WHEN
//  - Once, in prepare(): each transistor's DC bias by hand (tycoDC / mayerDC below: the same walk the test checks
//    against the solver to 1 %), and from it every small-signal number (emitter resistances, follower gains).
//  - On a knob change: the Boost / Drive network and the volume pot's load.
// THE AUDIO PATH (4x oversampled at 44.1 / 48 kHz around everything that clips; nothing allocated, nothing iterated):
//  guitar.hpp's pickup + knobs (loaded by this pedal's input) -> the input coupling cap -> the feedback pair as TWO
//  node equations (X: the 47k / Boost junction, Y: the output transistor's collector), linear between the rails and
//  solved in closed form each step; every capacitor and the transformer's inductance are one-step (trapezoid)
//  states. The rails are where the real transistors run out: each transistor's cut-off (its current can not go below
//  zero) and saturation (its collector meets its emitter); one that is hit fixes one current or one voltage and the
//  two equations are solved again with it (closed-form passes, at most ten; a step usually needs one, as it starts
//  from the last step's states; the one quantity settled to a tolerance is a saturated Q1's collector current).
//   TYCOBRAHE: Q3's collector drives the transformer primary through 33 uF; when Q3 cuts off, the inductor current
//    carries on through the 1k2 and the collector flies below the -9 V rail (the reference does this: -15 V on a low
//    E). Each secondary half is 0.29 x the primary; the two 1N34As make a full-wave rectifier into the volume pot.
//   ROGER MAYER: Q2's collector -> 10 nF into the splitter's base (its saturation clamps the base and loads the
//    collector through that cap) -> emitter and collector (cut off at 0 V) -> 22 uF each into the 1N4148 pair (the
//    caps' slow charge is kept, 48 s / 18 s) -> 100k -> 10 nF, Volume 1M log, 10 nF, the Q4 follower, 100 nF out.
//   Both diode pairs: Shockley diodes into a resistor, exactly, in closed form (Wright omega; see Rectifier).
//  -> back to the host rate (the Mayer's three output caps run here: linear, 12-16 Hz) -> the amp's input capacitor
//  (a 5 Hz DC blocker, the Tycobrahe has no output cap).
//
// What is NOT modelled, and why:
//  - the 3PDT true bypass, the LED, and the "parts in blue" Fuzz Central marks as not original (1N4002, 100 uF on
//    the battery): the pedal is always on, the battery an ideal 9 V.
//  - transformer core saturation and winding capacitance (well under the 42TM's 75 mW rating here); the secondary's
//    load on the primary (the rectifier into >= 333k reflects as > 4 Mohm across the primary).
//  - the transistors are linear between their rails, except the two whose junctions carry the fuzz's bias shifts:
//    the Tycobrahe's Q2 and the Mayer's Q1 are re-linearised every step about the junction voltage of the step
//    before (their exponential, one step behind). Each follower's input is its DC point's small-signal resistance;
//    junction capacitances.

// Device models (the reference circuit and this engine read the same constants):
//  - MPSA18: hFE 800 (Central/ON datasheet: 500 min at 1 mA, typical higher), Is 20 fA (VBE 0.64 V at 1 mA, within
//    the datasheet's 0.7 V max).  2N6519: hFE 100 (datasheet 45 min at 10 mA), Is 50 fA.
//  - 2N3906: the Fairchild/LTspice standard model, Is 1.41 fA, Bf 180.7, Br 4.977.
//  - MPSA13: a Darlington, two 2N3904 dies (Is 6.734 fA, Br 0.7371) at Bf 100 each = 10,000, the drawing's own note
//    "B > 10k / 10 mA". Saturation 0.64 V collector to emitter, for this engine only: one die's VBE at the ~0.2 mA it
//    carries saturated plus ~20 mV across the driver die, read off the reference circuit's own saturated MPSA13
//    (0.636-0.640 V, Q2 at full Boost; the 1.0 V first picked here kept this engine's fuzz 1-4 dB off it).
//  - 1N34A: Is 0.2 uA, n 1.3, Rs 50 ohm: VF 0.34 V at 1 mA (germanium), more than the datasheet's 5 mA at 1 V,
//    reverse leakage below its 50 uA at -10 V.  1N4148: Is 2.52 nA, n 1.752. Both live in src/parts.hpp, the suite's one parts list
//    (plain numbers there, so the plugin still pulls in no solver).
//  - 42TM022: turns 930 : 540 (270 + 270 CT) and winding resistance 125 / 55 ohm from Xicon's 42TL022 row (same
//    1.5k CT : 600 CT, the EI-14 sibling of the EI-19 42TM; Xicon datasheet XC-600127, schematics/
//    xicon-42tl-series.pdf). Magnetising inductance NOT PUBLISHED: 0.4 H is the smallest that meets the series'
//    "+-3 dB from 300 Hz" at 1.5k in and out, an EI-19 core's geometry gives roughly 0.6 - 2.3 H; 1.0 H is used
//    (`octaviatest lm` shows the octave at 0.4 / 1.0 / 1.6 H). Leakage 1 % of it. The 1.5k side is the primary.
// KNOBS: Boost (Tycobrahe 1kB rheostat in the feedback pair's emitter bypass / Mayer Drive 10k reverse log, which here
//  stops at 500 ohm so the fuzz follows the guitar's volume: kMayerDriveMin below),
//  Volume (500kA / 1M log), Voicing, and guitar.hpp's Guitar volume / Guitar tone (the one guitar every Frost pedal
//  shares; the classic Octavia sound is the neck pickup with the tone rolled back).
#pragma once
#include "audio.hpp"
#include "parts.hpp"                                 // parts::k1N34A, parts::k1N4148, parts::kVT: the suite's one parts list
#include "guitar.hpp"
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <array>
#include <cmath>

#include <iterator>
#include <utility>
#include <vector>

namespace octavia {

enum Voicing { Tycobrahe = 0, Mayer, kVoicings };
inline constexpr const char *kVoicingNames[] = {"Tycobrahe (transformer)", "Roger Mayer (transistor)"};

enum { kBoost = 0, kVolume, kVoicing, kGuitarVolume, kGuitarTone };   // only ever APPEND (projects keep values by index)
inline constexpr frost::Param kParams[] = {
    {"Boost", 0, 100, 100, frost::Unit::Percent},       // Tycobrahe "Boost" 1kB / Mayer "Drive" 10k: max = most fuzz
    {"Volume", 0, 100, 60, frost::Unit::Percent},
    {"Voicing", 0, kVoicings - 1, Tycobrahe, frost::Unit::Indexed, kVoicingNames},
    guitar::kParams[guitar::kVolume],
    guitar::kParams[guitar::kTone],
};
inline constexpr frost::PedalInfo kInfo = {"Octavia", "Octv", "Octavia", kParams, std::size(kParams), frost::Io::MonoIn};

// ---- device models (see the header comment) ----
inline constexpr double kVT = parts::kVT;                 // thermal voltage at 27 C (parts.hpp)
inline constexpr double kInvVT = 1 / kVT;
inline constexpr double kMPSA13_Vsat = 0.64;   // this engine's fit (above), not a device number; the dies are parts::kMPSA13

inline constexpr double kXfmrNp = 930, kXfmrNs = 540, kXfmrRp = 125, kXfmrRs = 55, kXfmrLm = 1.0, kXfmrLeak = 0.01;
inline constexpr double kVcesat = 0.1;                    // a small-signal transistor's VCE(sat) (picked)
inline constexpr double kAmpInputHz = 5.0;               // the DC blocker that stands for the amp's input capacitor

inline double audioTaper(double k) { k = std::clamp(k, 0.0, 1.0); return (std::pow(10.0, 2 * k) - 1) / 99.0; }
// THE MAYER'S DRIVE KNOB (his ask, 2026-11-22: rolling the guitar's volume back must clean the fuzz up). As drawn,
// Drive is a 10k reverse-log rheostat from the 22 uF to ground, so at full it is ~0 ohm, the pair has no feedback
// left, and the splitter clips both ways at any guitar volume down to ~55 % (engine AND circuit: 100 % -> 70 % moved
// the output 0.1 / 0.9 dB). The pot now stops at kMayerDriveMin at the top (the same 10k taper below it), the
// circuit as a guide: at full Drive the pair keeps ~31 dB of gain, so a full-volume note is still squared (output
// within 0.3 dB of before) but each step back on the guitar is quieter and cleaner (octaviatest "cleans up").
// 500 ohm from a sweep of 300 / 400 / 500 / 650: the smallest whose 100 -> 85 % step drops > 1 dB. Engine and
// reference (octavia_circuit.hpp) both read mayerDriveOhms(), so the test still grades one against the other.
inline constexpr double kMayerDriveMin = 500.0;
inline double mayerDriveOhms(double drive, double rMin = kMayerDriveMin) {
    return rMin + (10e3 - rMin) * audioTaper(1 - std::clamp(drive, 0.0, 1.0));
}

// ---------------------------------------------------------------- DC by hand (prepare-time only)
template <class F> inline double bisectLog(F f, double lo, double hi) {   // f changes sign on [lo, hi] (log scale)
    double flo = f(lo);
    for (int i = 0; i < 200; i++) { double m = std::sqrt(lo * hi), fm = f(m); if ((fm > 0) == (flo > 0)) { lo = m; flo = fm; } else hi = m; }
    return std::sqrt(lo * hi);
}
inline double vbe(double ic, double is) { return kVT * std::log(ic / is + 1); }

// Tycobrahe, in MAGNITUDES (positive ground: every node is negative, |V| here). Unknown: Q3's collector current; walk
// Q3 -> Q2 -> Q1 -> the 47k / 1k2 node and close KCL at Q3's collector.
struct TycoDC { double uY, uX, uE1, uB1, uC1, uE2, uE3, ic3, ie1, ie2; };
inline TycoDC tycoDC() {
    const double Vth = 9.0 * 680 / 1680, Rth = 1.0 / (1 / 1000e3 + 1 / 680e3);
    const double is1 = parts::kMPSA18.Is, bf1 = parts::kMPSA18.Bf, is3 = parts::k2N6519.Is, bf3 = parts::k2N6519.Bf;
    TycoDC d{};
    auto run = [&](double ic3) {
        double ie3 = ic3 * (bf3 + 1) / bf3, uE3 = ie3 * 470, uE2 = uE3 + vbe(ic3, is3), ib3 = ic3 / bf3;
        double ie2 = uE2 / 22e3 + ib3, ic2 = ie2 * bf3 / (bf3 + 1), ib2 = ie2 / (bf3 + 1);
        double uC1 = uE2 + vbe(ic2, is3), ic1 = uC1 / 220e3 + ib2, ib1 = ic1 / bf1, ie1 = ic1 + ib1;
        double uB1 = Vth - ib1 * Rth, uE1 = uB1 + vbe(ic1, is1), uX = uE1 + ie1 * 1e3, uY = uX + ie1 * 47e3;
        d = TycoDC{uY, uX, uE1, uB1, uC1, uE2, uE3, ic3, ie1, ie2};
        return ic3 + ie1 - (9.0 - uY) / 1.2e3;
    };
    run(bisectLog(run, 1e-8, 7e-3));
    return d;
}
// an MPSA13 (two dies at Bf 100) emitter follower from a Thevenin base source into Re: {Ve, Ic total, Vb}
struct DarlingtonDC { double ve, ic, vb; };
inline DarlingtonDC darlingtonDC(double Vth, double Rth, double Re, double extraEmitterLoad = 0) {
    const double is = parts::kMPSA13.Is, bf = parts::kMPSA13.Bf; DarlingtonDC d{};
    auto run = [&](double ie) {
        double ico = ie * bf / (bf + 1), iei = ie / (bf + 1), ici = iei * bf / (bf + 1), ibi = iei / (bf + 1);
        double vb = Vth - ibi * Rth; d = {vb - vbe(ici, is) - vbe(ico, is), ico + ici, vb};
        return d.ve / Re + extraEmitterLoad - ie;
    };
    run(bisectLog(run, 1e-9, 1e-2));
    return d;
}
// Mayer: the Q1 / Q2 feedback pair (unknown: Q2's emitter current), then the splitter with the rectifier's bias
// currents through R15 2M2 / R16 820k into R17 100k (a fixed point), then Q4.
struct MayerDC { double vY, vX, vE1, vB1, vC1, vE2, ie1, ie2, vB3, vE3, vC3, vP, vP2, vQ, i15, i16, ve4; };
inline MayerDC mayerDC() {
    const double Vth = 9.0 * 680 / 1680, Rth = 1.0 / (1 / 1000e3 + 1 / 680e3), is1 = parts::k2N3906.Is, bf1 = parts::k2N3906.Bf;
    const double is = parts::kMPSA13.Is, bf = parts::kMPSA13.Bf;
    MayerDC d{};
    auto run = [&](double ie2) {
        double ico = ie2 * bf / (bf + 1), iei = ie2 / (bf + 1), ici = iei * bf / (bf + 1), ibi = iei / (bf + 1);
        double vE2 = ie2 * 39e3, vC1 = vE2 + vbe(ico, is) + vbe(ici, is);
        double ic1 = vC1 / 100e3 + ibi, ib1 = ic1 / bf1, ie1 = ic1 + ib1;
        double vB1 = Vth + ib1 * Rth, vE1 = vB1 + vbe(ic1, is1), vX = vE1 + ie1 * 220, vY = vX + ie1 * 47e3;
        d.vY = vY; d.vX = vX; d.vE1 = vE1; d.vB1 = vB1; d.vC1 = vC1; d.vE2 = vE2; d.ie1 = ie1; d.ie2 = ie2;
        return (9.0 - vY) / 39e3 - (ico + ici) - ie1;
    };
    run(bisectLog(run, 1e-9, 1e-2));
    const double nvt = parts::k1N4148.n * kVT;
    auto diodeV = [&](double i) { return nvt * std::log(i / parts::k1N4148.Is + 1); };
    double vq = 0, i15 = 0, i16 = 0; DarlingtonDC s{};
    for (int it = 0; it < 50; it++) {
        s = darlingtonDC(9.0 * 330 / 800, 1.0 / (1 / 470e3 + 1 / 330e3), 10e3, i16);
        double vC3 = 9.0 - 10e3 * (s.ic + i15);
        auto br = [&](double vn, double Rb) { return bisectLog([&](double i) { return vn - i * Rb - diodeV(i) - vq; }, 1e-12, 1e-4); };
        i15 = br(vC3, 2.2e6); i16 = br(s.ve, 820e3); vq = 100e3 * (i15 + i16);
        d.vC3 = vC3;
    }
    d.vB3 = s.vb; d.vE3 = s.ve; d.vQ = vq; d.i15 = i15; d.i16 = i16;
    d.vP = vq + diodeV(i15); d.vP2 = vq + diodeV(i16);
    d.ve4 = darlingtonDC(4.5, 1.1e6, 10e3).ve;
    return d;
}

// ---------------------------------------------------------------- small pieces
// SPEED (2026-11-22, the suite's 1 % aim; was 1.49 % for the Mayer, 0.95 % Tycobrahe): each core step is a few long
// chains of dependent arithmetic, each value waiting for the last, so what costs is LATENCY, not the count of
// operations: a libm log or a divide inside a chain stalls it. So the rectifier's curves (Wright omega, the soft-plus
// and the current share) are cubic tables filled once at load (no log, no exp, no divide on a note), and the divides
// the next step's solve needs are worked out from the last step's junction in parallel (MayerCore::prepSolve,
// TycoCore's rIn*). Measured on P-core cycles (rusage), 48 kHz: Mayer 1230 -> 714 cycles a sample, Tyco 775 -> 719.
//
// A smooth function as one cubic per interval: Hermite (the value and the slope at both ends), so the curve and its
// slope are continuous. Error <= h^4 / 384 x max |f''''|; each table below states its worst case. The caller keeps x
// inside [a, a + n h).
template <int N> struct CubicTable {
    double a = 0, invH = 1; std::array<std::array<double, 4>, N> c{};   // per interval: y0, slope, and the cubic's two
    template <class F, class D> CubicTable(double a0, double h, F f, D df) : a(a0), invH(1 / h) {
        for (int i = 0; i < N; i++) {
            double x0 = a0 + i * h, x1 = x0 + h, y0 = f(x0), y1 = f(x1), m0 = h * df(x0), m1 = h * df(x1);
            c[i] = {y0, m0, 3 * (y1 - y0) - 2 * m0 - m1, 2 * (y0 - y1) + m0 + m1};
        }
    }
    double operator()(double x) const {
        double u = (x - a) * invH; int i = std::min((int)u, N - 1); double t = u - i; const auto &k = c[i];   // x just under the top can round up
        return k[0] + t * (k[1] + t * (k[2] + t * k[3]));
    }
};
// Wright omega, w(x) = W(e^x), the solution of w + ln w = x. Exact by Newton at the table's nodes (filled once at
// load), slope w / (1 + w): [-8, 8) every 1/32, [8, 136) every 1/8; worst 1.2e-10 relative to max(1, w) (octaviatest
// "tables" checks it against Newton). Outside them (never on a normal note): the asymptotic or e^x start and one
// Fritsch-Shafer-Crowley step, 4e-15 relative -- what this whole function was before the tables (2 logs, 2 divides).
inline double omegaStep(double w, double r) { double a = (1 + w) * (1 + w + (2.0 / 3) * r); return w * (1 + r / (1 + w) * (a - 0.5 * r) / (a - r)); }
inline double omegaNewton(double x) {
    double y = x < -1 ? std::exp(x) : x < 1 ? 0.5 : x - std::log(x);
    for (int k = 0; k < 60; k++) y -= (y + std::log(y) - x) * y / (1 + y);
    return y;
}
inline const CubicTable<512> kOmegaLo{-8.0, 1.0 / 32, omegaNewton, [](double x) { double w = omegaNewton(x); return w / (1 + w); }};
inline const CubicTable<1024> kOmegaHi{8.0, 1.0 / 8, omegaNewton, [](double x) { double w = omegaNewton(x); return w / (1 + w); }};
inline double wrightOmega(double x) {
    if (x >= -8.0 && x < 8.0) return kOmegaLo(x);
    if (x >= 8.0 && x < 136.0) return kOmegaHi(x);
    if (x >= 136.0) { double L = std::log(x), w = x - L + L / x; return omegaStep(w, x - w - std::log(w)); }
    double w = std::exp(x); return omegaStep(w, -w);                  // ln w = x exactly
}
// softTail(t) = ln(1 + e^-t) and sigmoid(t) = 1 / (1 + e^-t) for t >= 0 (past 36 they are 0 and 1 to 2e-16), every
// 1/16: worst 5e-9 / 6e-9 absolute. A soft-plus is max(z, 0) + softTail(|z|).
inline constexpr double kSoftEnd = 36.0;
inline const CubicTable<576> kSoftTail{0.0, 1.0 / 16, [](double t) { return std::log1p(std::exp(-t)); },
                                       [](double t) { return -1 / (1 + std::exp(t)); }};
inline const CubicTable<576> kSigmoid{0.0, 1.0 / 16, [](double t) { return 1 / (1 + std::exp(-t)); },
                                      [](double t) { double s = 1 / (1 + std::exp(-t)); return s * (1 - s); }};
inline double softTail(double t) { return t < kSoftEnd ? kSoftTail(t) : 0.0; }
inline double sigmoid(double t) { return t < kSoftEnd ? kSigmoid(t) : 1.0; }


// nd Shockley diodes (Is, n), anodes at a and b, cathodes joined into R to ground: the cathode voltage, exactly.
// Sum of the diode currents = Is (e^((a-V)/nVt) + e^((b-V)/nVt) - nd) = Is (e^((P-V)/nVt) - nd) with
// P = nVt ln(e^(a/nVt) + e^(b/nVt)), so V/R = Is (e^((P-V)/nVt) - nd) and, with k = Is R / nVt and q = V / nVt,
// q = omega(ln k + P/nVt + nd k) - nd k.
struct Rectifier {
    double nvt = 0.03, inv = 1 / 0.03, is = 1e-9, R = 1e5, lnk = 0, k = 0;
    void set(double Is, double n, double r) { is = Is; nvt = n * kVT; inv = 1 / nvt; R = r; k = Is * R / nvt; lnk = std::log(k); }
    // both diodes; w1 = the share of the current through the diode at a. With d = (a - b) / nVt:
    // ln(e^(a/nVt) + e^(b/nVt)) = max/nVt + ln(1 + e^-|d|), and the share is the sigmoid of d.
    double two(double a, double b, double &w1) const {
        double d = (a - b) * inv, t = std::fabs(d), m = std::max(a, b) * inv, s = sigmoid(t);
        w1 = d >= 0 ? s : 1 - s;
        return nvt * (wrightOmega(lnk + m + softTail(t) + 2 * k) - 2 * k);
    }
    double one(double a) const { return nvt * (wrightOmega(lnk + a * inv + k) - k); }
};

// Q1's base node B1: the coupling cap Cin from the jack, Cb and Rb (the bias resistors, AC ground at their far ends)
// to ground, and Q1's base current, which is what loads the input when the feedback pair's emitter is held still (the
// Mayer at full Drive: B1 then sees hFE x (re + 220) ~ 190k). Solved with the pair: vB1 = p + q vX.
struct InputNode {
    double Gin = 0, Gcb = 0, Gr = 0, hin = 0, hcb = 0;
    void prepare(double Cin, double Cb, double Rb, double T) { Gin = 2 * Cin / T; Gcb = 2 * Cb / T; Gr = 1 / Rb; }
    // gB: the base current's conductance to the emitter side (Q1 conducting); ibIn: a fixed base current into B1
    void affine(double vin, double gB, double ibIn, double &p, double &q) const { affineR(vin, gB, ibIn, 1 / (g0() + gB), p, q); }
    // the same with r = 1 / (g0() + gB) worked out ahead (off the step's chain of dependent arithmetic)
    void affineR(double vin, double gB, double ibIn, double r, double &p, double &q) const { p = (Gin * vin - hin + hcb + ibIn) * r; q = gB * r; }
    double g0() const { return Gin + Gr + Gcb; }
    void update(double vin, double vB1) { hin = 2 * Gin * (vin - vB1) - hin; hcb = 2 * Gcb * vB1 - hcb; }
    void clear() { hin = hcb = 0; }
};

// one-pole high-pass, bilinear: g s tau / (1 + s tau)
struct OnePole {
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void hp(double tau, double fs, double g = 1) { double k = 2 * tau * fs; b0 = g * k / (1 + k); b1 = -b0; a1 = (1 - k) / (1 + k); }
    double run(double x) { double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
    void clear(double x = 0) { x1 = x; y1 = 0; }
};

// ---------------------------------------------------------------- the two cores (one oversampled step each)
// Node voltages are deviations from the DC point (real polarity: the Tycobrahe's are below ground); the rails are
// checked in absolute volts. A capacitor to ground is a trapezoid companion i = G v - h, then h <- 2 G v - h.
enum Rail { Lin = 0, Cut, Sat };

struct TycoCore {
    double T = 1 / 176400.0;
    TycoDC dc{}; double Yq = 0, Xq = 0, B1q = 0, E1q = 0, C1q = 0, E3q = 0;
    double g1e = 0, a1 = 0, Ie1q = 0, re2 = 0, b2 = 0, re3 = 0, a3 = 0, b3 = 0, Ie3q = 0;
    double Gcc = 0, Gr = 0, Gce = 0, Ge = 0, kE = 0, aE[3] = {}, rE[3] = {}, cDen[3] = {}, rC[3] = {}, Kslope = 0;
    double gr2 = 0, ib2 = 0, ib3 = 0, rGe = 0, a2 = 0;    // 1/re2, 1/(b2+1), 1/(b3+1), 1/Ge, Q2 alpha
    double Gb = 0, Lt = 0, Lm = 0, Rbr = 0, Cbr = 33e-6, Gz = 0, Rb = 1, Cz = 100e-6, Gyy = 0;
    double kLt = 0, kCb = 0, kCz = 0, kJb = 0, kLm = 0;   // 2 Lt/T, T/(2 Cbr), T/(2 Cz), kLt - kCb, Lm/Lt
    double n = 0, outRatio = 0; Rectifier rect; bool oneDiode = false;
    InputNode in; double gB = 0, rInL = 0, rInC = 0, rInS = 0;   // 0.1 uF into 150 pF || 680k || 820k (180k / 33 uF: AC ground);
                                                          // 1 / (g0 + the base's conductance) in each of Q1's modes
    double hc = 0, he = 0, vE3 = 0, iL = 0, vLb = 0, vCb = 0, iz = 0, vcz = 0;      // states
    double I2k = 0, dk = 0, J2 = 0;                                                  // Q2's operating point
    int lastQ1 = Lin, lastQ3 = Lin; double lastIc1s = 0;                              // where the last step ended
    double probeY = 0, probeP = 0, probeC1 = 0, probeE2 = 0, probeE3 = 0; int probeQ1 = 0, probeQ3 = 0;   // test access

    void prepare(double rate) {
        T = 1 / rate; dc = tycoDC();
        Yq = -dc.uY; Xq = -dc.uX; B1q = -dc.uB1; E1q = -dc.uE1; C1q = -dc.uC1; E3q = -dc.uE3;
        a1 = parts::kMPSA18.Bf / (parts::kMPSA18.Bf + 1); Ie1q = dc.ie1; g1e = 1 / (kVT / Ie1q + 1e3);
        a3 = parts::k2N6519.Bf / (parts::k2N6519.Bf + 1); b3 = parts::k2N6519.Bf; Ie3q = dc.ic3 / a3; re3 = kVT / dc.ic3;
        b2 = parts::k2N6519.Bf; a2 = b2 / (b2 + 1); re2 = kVT / (dc.ie2 * a2); ib2 = 1 / (b2 + 1); ib3 = 1 / (b3 + 1);
        Gcc = 2 * 1e-9 / T; Gr = 1 / 220e3; Gce = 2 * 220e-6 / T; Ge = 1 / 470.0 + Gce; kE = 1 / (re3 + 1 / Ge); rGe = 1 / Ge;
        // E2: -vE2/22k + ib3 = (vE2 - vC1)/re2, Q3 base current ib3 = ie3 - ic3, ie3 = kE (he/Ge - vE2):
        //  Lin: ic3 = a3 ie3 (ib3 = ie3/(b3+1));  Cut: ib3 = 0 (ac: -Ie3q/(b3+1));  Sat: ic3 = what Y needs, the base
        //  takes the rest (the BE junction then holds E2 to E3).  vE2 = aE vC1 + bE.
        Lm = kXfmrLm; Lt = kXfmrLm * (1 + kXfmrLeak); Rbr = kXfmrRp;
        Gb = 1 / (Rbr + 2 * Lt / T + T / (2 * Cbr));
        Gyy = 1 / 1.2e3 + 1 / 47e3 + Gb;
        kLt = 2 * Lt / T; kCb = T / (2 * Cbr); kCz = T / (2 * Cz); kJb = kLt - kCb; kLm = Lm / Lt;
        n = (kXfmrNs / 2) / kXfmrNp;
        in.prepare(0.1e-6, 150e-12, 372e3, T); gB = g1e / (parts::kMPSA18.Bf + 1);
        rInL = 1 / (in.g0() + gB); rInC = 1 / in.g0(); rInS = 1 / (in.g0() + g1e);
        clear();
    }
    void setKnobs(double boost, double vol) {
        Rb = std::max(1.0, 1e3 * (1 - std::clamp(boost, 0.0, 1.0)));            // 1kB, linear rheostat
        Gz = 1 / (Rb + T / (2 * Cz));
        double f = audioTaper(vol), bot = std::max(1.0, 500e3 * f), top = std::max(1.0, 500e3 * (1 - f));
        double botL = 1 / (1 / bot + 1 / 1e6);                                    // the next input's 1 Mohm
        rect.set(parts::k1N34A.Is, parts::k1N34A.n, top + botL + parts::k1N34A.Rs + kXfmrRs / 2); outRatio = botL / (top + botL);
    }
    void clear() {
        hc = he = vE3 = iL = vLb = vCb = iz = vcz = 0; in.clear(); probeY = Yq; probeP = 0;
        lastQ1 = lastQ3 = Lin; lastIc1s = 0;
        I2k = dc.ie2; dk = 0; relin(I2k * a2 / kVT);
    }
    // Q2 is an emitter follower that swings from off to many times its rest current, so it is re-linearised every
    // step about the last one (emitter current I2 = Ie2q exp(d / VT), d = vE2 - vC1): the straight line through
    // (dk, I2k) with slope I2k / VT. A fixed re2 made it drop a volt where the real one drops tens of millivolts.
    void relin(double g) {                                 // g: Q2 emitter conductance, 1/re2
        gr2 = g; J2 = (I2k - dc.ie2) - dk * gr2;
        // E2: -vE2/22k + ib3 = (vE2 - vC1)/re2 + J2, Q3 base current ib3 = ie3 - ic3, ie3 = kE (he/Ge - vE2):
        //  Lin: ic3 = a3 ie3;  Cut: ib3 = 0 (ac: -Ie3q/(b3+1));  Sat: ic3 = what Y needs, the base takes the rest.
        const double e0 = 1 / 22e3 + gr2;
        rE[Lin] = 1 / (e0 + kE * ib3); rE[Cut] = 1 / e0; rE[Sat] = 1 / (e0 + kE);           // reciprocals of the E2 sums
        // C1: -vC1 Gr + ((vE2 - vC1)/re2 + J2)/(b2+1) - ic1 - (Gcc vC1 - hc) = 0
        for (int m = 0; m < 3; m++) { aE[m] = gr2 * rE[m]; cDen[m] = Gr + Gcc + (1 - aE[m]) * gr2 * ib2; rC[m] = 1 / cDen[m]; }
        Kslope = a3 * kE * aE[Lin] * rC[Lin] * a1 * g1e;     // Q3 collector current per volt of (vB1 - vX)
    }

    // the chain Q1 collector current -> C1 -> Q2 -> E2 -> Q3's emitter current, with Q3 in mode m (ic3: Sat only)
    double bE(int m, double ic3) const {
        double heG = he * rGe;
        return ((m == Lin ? kE * heG * ib3 : m == Cut ? -Ie3q * ib3 : kE * heG - ic3) - J2) * rE[m];
    }
    double c1Of(int m, double ic1, double ic3 = 0) const { return (hc - ic1 + (bE(m, ic3) * gr2 + J2) * ib2) * rC[m]; }
    double e2Of(int m, double vC1, double ic3 = 0) const { return aE[m] * vC1 + bE(m, ic3); }
    double ie3Of(double vE2) const { return kE * (he * rGe - vE2); }
    double step(double vin) {
        double ip = iL, Jb = Gb * (kJb * ip + vLb - vCb);     // primary branch: i = Gb vY + Jb
        double hz = Gz * (vcz + kCz * iz);                                               // Boost leg: i = Gz vX - hz
        // Start where the last step ended (a held note stays in one state for many steps); if that guess is wrong
        // in the de-escalating direction, start again from all-linear and escalate, as a cold step does.
        int q1 = lastQ1, q3 = lastQ3 == Sat ? Lin : lastQ3; bool warm = q1 != Lin || q3 != Lin;
        double vX = 0, vY = 0, vC1 = 0, vE2 = 0, ie3 = 0, ie1 = 0, ic3 = 0, p = 0, q = 0, vB1 = 0;
        const double Ysat = E3q + vE3 - kVcesat;
        in.affineR(vin, gB, 0, rInL, p, q); vB1 = p;
        double ic1s = q1 == Sat ? lastIc1s : 0;   // Q1 saturated: the collector takes only what C1 can sink, the base the rest
        for (int pass = 0; pass < 10; pass++) {
            if (q1 == Cut) in.affineR(vin, 0, Ie1q * (1 / (parts::kMPSA18.Bf + 1)), rInC, p, q);
            else if (q1 == Sat) in.affineR(vin, g1e, ic1s, rInS, p, q);      // base current = ie1 - ic1: it charges the 0.1 uF
            else in.affineR(vin, gB, 0, rInL, p, q);
            const double c1Sat = E1q + vB1 + kVcesat - C1q;                         // Q1 saturated: C1 sits on its emitter
            // X: (vY - vX)/47k + ie1 = Gz vX - hz          Y: Gyy vY - vX/47k + Jb = ic3        (vB1 = p + q vX)
            double x1 = 1 / 47e3, x2 = -(1 / 47e3 + Gz), xr = -hz;
            if (q1 == Cut) xr += Ie1q; else { x2 -= g1e * (1 - q); xr -= g1e * p; }
            if (q3 == Sat) { vY = Ysat - Yq; vX = (xr - x1 * vY) / x2; }
            else {
                double y1 = Gyy, y2 = -1 / 47e3, yr = -Jb;
                if (q3 == Cut) yr -= a3 * Ie3q;
                else if (q1 == Lin) { y2 += Kslope * (1 - q); yr += a3 * ie3Of(e2Of(Lin, c1Of(Lin, 0))) + Kslope * p; }   // ic3 = I0 + K (vB1 - vX)
                else yr += a3 * ie3Of(e2Of(Lin, q1 == Cut ? c1Of(Lin, -a1 * Ie1q) : c1Sat));                             // Q1 off / saturated
                double rdet = 1 / (y1 * x2 - y2 * x1); vY = (yr * x2 - y2 * xr) * rdet; vX = (y1 * xr - yr * x1) * rdet;
            }
            vB1 = p + q * vX;
            ie1 = q1 == Cut ? -Ie1q : g1e * (vB1 - vX);
            ic3 = vY * Gyy - vX * (1 / 47e3) + Jb;
            double ic1 = q1 == Cut ? -a1 * Ie1q : a1 * ie1;
            vC1 = q1 == Sat ? c1Sat : c1Of(q3, ic1, ic3);
            vE2 = e2Of(q3, vC1, ic3);
            ie3 = q3 == Cut ? -Ie3q : ie3Of(vE2);
            int n1 = q1, n3 = q3;
            if (q1 == Lin && ie1 < -Ie1q) n1 = Cut;
            else if (q1 == Lin && vC1 < c1Sat) n1 = Sat;
            if (q3 == Lin && ie3 < -Ie3q) n3 = Cut;
            else if (q3 != Sat && Yq + vY > Ysat) n3 = Sat;
            double ic1n = ic1s, need1 = q1 == Sat ? hc + (bE(q3, ic3) * gr2 + J2) * ib2 - cDen[q3] * c1Sat : 0;
            if (warm) {
                warm = false;
                bool off = (q1 == Cut && g1e * (vB1 - vX) > -Ie1q) || (q1 == Sat && need1 >= a1 * ie1) ||
                           (q3 == Cut && ie3Of(vE2) > -Ie3q) || (q3 == Sat && ic3 > a3 * ie3);
                if (off) { q1 = q3 = Lin; ic1s = 0; continue; }
            }
            if (n1 == Sat) ic1n = std::min(q1 == Sat ? need1 : a1 * ie1, a1 * ie1);
            bool settled = n1 != Sat || std::fabs(ic1n - ic1s) < 1e-3 * Ie1q;
            ic1s = ic1n;
            if (n1 == q1 && n3 == q3 && settled) break;
            q1 = n1; q3 = n3;
        }
        lastQ1 = q1; lastQ3 = q3; lastIc1s = ic1s;
        in.update(vin, vB1);
        hc = 2 * Gcc * vC1 - hc;
        dk = std::clamp(vE2 - vC1, -30 * kVT, 5 * kVT); I2k = std::max(dc.ie2 * std::exp(dk * kInvVT), 1e-4 * dc.ie2);
        relin(I2k * a2 * kInvVT);
        vE3 = (he - ie3) * rGe; he = 2 * Gce * vE3 - he;
        double i = Gb * vY + Jb;
        double vL = kLt * (i - ip) - vLb; vCb += kCb * (i + ip); vLb = vL; iL = i;
        double izn = Gz * vX - hz; vcz += kCz * (izn + iz); iz = izn;
        double vp = kLm * vL, u = n * vp, w;
        probeY = Yq + vY; probeP = vp; probeC1 = C1q + vC1; probeE2 = -dc.uE2 + vE2; probeE3 = E3q + vE3; probeQ1 = q1; probeQ3 = q3;
        return (oneDiode ? rect.one(u) : rect.two(u, -u, w)) * outRatio;
    }
};

struct MayerCore {
    double T = 1 / 176400.0, rate = 176400, outRate = 44100;
    MayerDC dc{};
    double g1e = 0, a1 = 0, Ie1q = 0, Gr = 0, Gcc = 0, aD = 0, bD1 = 0, re2 = 0, Ie2q = 0, Gce2 = 0, Ge2 = 0, kE2 = 0, cDen = 0, Kslope = 0;
    double G6 = 0, R3b = 0, Gz = 0, Rd = 1, Cz = 22e-6, VbeD = 0, E3max = 0, B3sat = 0, Rsrc = 1e4, gF = 1;
    Rectifier rect; bool oneDiode = false;
    InputNode in; double gB = 0, rInL = 0, rInC = 0, rInS = 0;   // C2 10 nF into C3 470 pF || 680k || 820k; 1 / (g0 + base) by Q1 mode
    OnePole hp1, hp2, hp3;              // out: C10, C11 (+ Q4), C12 -- linear, so run at the host rate (post()), after the
                                        // way down: a corner of 12-16 Hz is the same filter at either rate
    double hc = 0, he2 = 0, vE2 = 0, h6 = 0, iz = 0, vcz = 0, vcP = 0, vcP2 = 0, iD1 = 0, iD2 = 0;   // states
    double kSat[3][2] = {};   // Q1 saturated: the slope of its fixed point, by Q2 mode and B3 clamp
    int lastQ1 = Lin, lastQ2 = Lin; bool lastB3 = false; double lastIc1s = 0;   // where the last step ended
    double J1 = 0;            // Q1 re-linearised each step: ie1 = g1e (vX - vB1) + J1 (deviations)
    double kCz = 0, rGe2 = 0, k6 = 0, c1K = 0, rcDen = 0, iaD = 0;   // T/(2 Cz), 1/Ge2, 1/(G6 + 1/R3b), kE2/(Ge2 bD1), 1/cDen, 1/aD
    double kSlope0 = 0, a6f = 0, b6f = 0, kT22 = 0;                 // Kslope / g1e; C6 into a free B3 (a6, b6 / h6); T / 22 uF
    double gmL = 0, eL = 1, Dc = 0, rdetL = 0, rdetC = 0;           // Q1's last gm and 1 + 220 gm; the pair's 1 / det, ahead
    double driveMin = kMayerDriveMin;                               // the Drive pot's end stop (test control: 0 = as drawn)
    double probeY = 0, probeE3 = 0, probeQ = 0, probeB3 = 0;                                                     // test access

    void prepare(double r, double out = 0) {   // out: the rate post() runs at (0: the core's own, a core used alone)
        rate = r; outRate = out > 0 ? out : r; T = 1 / r; dc = mayerDC();
        a1 = parts::k2N3906.Bf / (parts::k2N3906.Bf + 1); Ie1q = dc.ie1; g1e = 1 / (kVT / Ie1q + 220);
        Gr = 1 / 100e3; Gcc = 2 * 1e-9 / T;
        const double a = parts::kMPSA13.Bf / (parts::kMPSA13.Bf + 1);
        aD = a * a + a / (parts::kMPSA13.Bf + 1); bD1 = (parts::kMPSA13.Bf + 1) * (parts::kMPSA13.Bf + 1);
        Ie2q = dc.ie2; re2 = 2 * kVT / Ie2q;                // a Darlington's emitter resistance: twice one die's
        Gce2 = 2 * 100e-9 / T; Ge2 = 1 / 39e3 + Gce2; kE2 = 1 / (re2 + 1 / Ge2);
        cDen = Gr + Gcc + kE2 / bD1;
        Kslope = aD * kE2 / cDen * a1 * g1e;               // Q2 collector current per volt of (vX - vB1)
        G6 = 10e-9 / T;   /* C6: backward Euler -- Q3 base clamps B3, and a trapezoid cap between two held nodes rings forever */ R3b = 1 / (1 / 470e3 + 1 / 330e3);
        VbeD = dc.vB3 - dc.vE3;
        E3max = (9.0 - kMPSA13_Vsat) / (1 + aD); B3sat = E3max + VbeD;
        in.prepare(10e-9, 470e-12, 372e3, T); gB = g1e / (parts::k2N3906.Bf + 1); rInC = 1 / in.g0();
        rect.set(parts::k1N4148.Is, parts::k1N4148.n, 100e3);
        kCz = T / (2 * Cz); rGe2 = 1 / Ge2; k6 = 1 / (G6 + 1 / R3b); c1K = kE2 / (Ge2 * bD1); rcDen = 1 / cDen; iaD = 1 / aD;
        kSlope0 = aD * kE2 * rcDen * a1; a6f = G6 / (R3b * G6 + 1); b6f = -1 / (R3b * G6 + 1); kT22 = T / 22e-6;
        Rsrc = 1 / (1 / 100e3 + (dc.i15 + dc.i16) / (parts::k1N4148.n * kVT));   // R17 || the two diodes, small signal
        gF = 10e3 / (10e3 + 2 * kVT / (dc.ve4 / 10e3));                 // the Q4 follower's gain
        clear();
    }
    void setKnobs(double drive, double vol) {
        Rd = std::max(1.0, mayerDriveOhms(drive, driveMin));   // 10k reverse log, a rheostat, stopping at driveMin
        Gz = 1 / (Rd + T / (2 * Cz));
        Dc = (1 / 39e3 + 1 / 47e3 + a6f) * -(1 / 47e3 + Gz) + (1 / 47e3) * (1 / 47e3); prepSolve();
        double f = audioTaper(vol), bot = std::max(1.0, 1e6 * f), top = std::max(1.0, 1e6 * (1 - f));
        double botL = 1 / (1 / bot + 1 / 1.1e6), pot = top + botL;      // C11 into Q4's 2M2 / 2M2
        hp1.hp(10e-9 * (Rsrc + pot), outRate, botL / (Rsrc + pot));
        hp2.hp(10e-9 * (1.1e6 + 1 / (1 / bot + 1 / (top + Rsrc))), outRate, gF);
        hp3.hp(100e-9 * (1 / (1 / 150e3 + 1 / 1e6) + 2 * kVT / (dc.ve4 / 10e3)), outRate);
    }
    void clear() {
        hc = he2 = vE2 = h6 = iz = vcz = 0; iD1 = dc.i15; iD2 = dc.i16;
        // C8 charged to what THIS model's Q3 collector rests at (its alpha aD is the Darlington's to ~0.5%, which
        // is 14 mV at C3), so the diodes start on the DC point's current and no step reaches the output
        const double C3rest = 9.0 - aD * (dc.vE3 + 10e3 * dc.i16) - 10e3 * dc.i15;
        vcP = C3rest - dc.vP; vcP2 = dc.vE3 - dc.vP2;
        in.clear(); hp1.clear(); hp2.clear(); hp3.clear();     // step() returns Q less its rest, so hp1 starts at rest
        lastQ1 = lastQ2 = Lin; lastB3 = false; lastIc1s = 0; relin1(0);
        probeY = dc.vY; probeE3 = dc.vE3; probeQ = dc.vQ;
    }
    // Q1's emitter junction, re-linearised about the deviation d it was solved at last step (clamped as the Tycobrahe's
    // Q2): it runs at ~20 uA, where re ~ 1k3 swamps the 220 ohm under it, so a fixed tangent misses the junction's
    // rectification and at full Boost the 22 uF on X charges 0.14 V away from where the circuit holds it
    void relin1(double d) {
        d = std::clamp(d, -30 * kVT, 5 * kVT);
        const double I = std::max(Ie1q * std::exp(d * kInvVT), 1e-4 * Ie1q), gm = I * kInvVT, e = 1 + 220 * gm, r = 1 / e;
        g1e = gm * r; J1 = (I - Ie1q - gm * d) * r;                   // = g1e ((I - Ie1q) / gm - d), one divide
        gB = g1e * (1 / (parts::k2N3906.Bf + 1)); Kslope = kSlope0 * g1e;
        gmL = gm; eL = e; prepSolve();
    }
    // What the next step's solve needs from gm alone, each one divide and side by side, none waiting on another: the
    // input node's 1 / (g0 + gB) and 1 / (g0 + g1e), and (Q1 conducting, B3 free) the pair's 1 / det. With
    // G = g1e (1 - q) = gm g0 / den, den = g0 (1 + 220 gm) + gm / (hFE + 1):
    //   det = Dc - G (y1 + Kslope/g1e x1) (Q2 conducting),  Dc - G y1 (Q2 cut off),  Dc = y1 x2(G = 0) - y2(0) x1.
    void prepSolve() {
        const double g0 = in.g0(), gm = gmL, e = eL, den = g0 * e + gm * (1 / (parts::k2N3906.Bf + 1)), y1 = 1 / 39e3 + 1 / 47e3 + a6f;
        rInL = e / den; rInS = e / (g0 * e + gm);
        rdetL = den / (Dc * den - (y1 + kSlope0 * (1 / 47e3)) * g0 * gm); rdetC = den / (Dc * den - y1 * g0 * gm);
    }
    double c1Of(double ic1) const { return (ic1 + hc + c1K * he2) * rcDen; }
    double ie2Of(double vC1) const { return kE2 * (vC1 - he2 * rGe2); }
    double step(double vin) {
        const double jB = J1 * (1 / (parts::k2N3906.Bf + 1));
        double p = 0, q = 0, vB1 = 0;
        double hz = Gz * (vcz + kCz * iz);
        // start where the last step ended (Q2's saturation excepted: entered only from its linear solution, as the
        // cold step does, or it holds on too long); a wrong guess the other way restarts from all-linear
        int q1 = lastQ1, q2 = lastQ2; bool b3c = lastB3; int released = 0; bool warm = q1 != Lin || q2 != Lin || b3c;
        double ic1s = q1 == Sat ? lastIc1s : 0;   // Q1 saturated: the collector takes only what C1 can give, the base the rest
        double vX = 0, vY = 0, vC1 = 0, ie1 = 0, ie2 = 0, vB3 = 0, a6 = 0, b6 = 0;
        bool havePrev = false, prevB3 = false; int prevQ2 = Lin; double sPrev = 0, fPrev = 0;
        const double ySat = dc.vE2 + vE2 + kMPSA13_Vsat;
        for (int pass = 0; pass < 10; pass++) {
            if (q1 == Cut) in.affineR(vin, 0, -Ie1q * (1 / (parts::k2N3906.Bf + 1)), rInC, p, q);
            else if (q1 == Sat) in.affineR(vin, g1e, J1 - ic1s, rInS, p, q); // base current = ie1 - ic1: it charges C2
            else in.affineR(vin, gB, jB, rInL, p, q);
            const double c10 = dc.vE1 - kVcesat - dc.vC1;            // Q1 saturated: C1 meets its emitter, c10 + vB1
            if (!b3c) { a6 = a6f; b6 = h6 * b6f; } else { a6 = G6; b6 = -G6 * (B3sat - dc.vB3) - h6; }   // C6 into B3
            // X: (vY - vX)/47k = ie1 + Gz vX - hz          Y: vY/39k + (vY - vX)/47k + aD ie2 + a6 vY + b6 = 0
            double x1 = 1 / 47e3, x2 = -(1 / 47e3 + Gz), xr = -hz;
            if (q1 == Cut) xr -= Ie1q; else { x2 -= g1e * (1 - q); xr -= g1e * p - J1; }
            if (q2 == Sat) { vY = ySat - dc.vY; vX = (xr - x1 * vY) / x2; }
            else {
                double y1 = 1 / 39e3 + 1 / 47e3 + a6, y2 = -1 / 47e3, yr = -b6;
                if (q2 == Cut) yr += aD * Ie2q;
                else if (q1 == Lin) { y2 += Kslope * (1 - q); yr -= aD * ie2Of(c1Of(a1 * J1)) - Kslope * p; }   // aD ie2 = I0 + K (vX - vB1)
                else if (q1 == Cut) yr -= aD * ie2Of(c1Of(-a1 * Ie1q));                                 // Q1 off
                else { y2 += aD * kE2 * q; yr -= aD * kE2 * (c10 + p - he2 * rGe2); }                  // Q1 saturated: C1 = c10 + p + q vX
                double rdet = q1 == Lin && !b3c ? (q2 == Cut ? rdetC : rdetL) : 1 / (y1 * x2 - y2 * x1);
                vY = (yr * x2 - y2 * xr) * rdet; vX = (y1 * xr - yr * x1) * rdet;
            }
            vB1 = p + q * vX;
            const double c1Sat = c10 + vB1;
            ie1 = q1 == Cut ? -Ie1q : g1e * (vX - vB1) + J1;
            vC1 = q1 == Sat ? c1Sat : c1Of(a1 * ie1);
            ie2 = q2 == Cut ? -Ie2q : q2 == Sat ? -(vY * (1 / 39e3) + (vY - vX) * (1 / 47e3) + a6 * vY + b6) * iaD : ie2Of(vC1);
            vB3 = b3c ? B3sat - dc.vB3 : (G6 * vY - h6) * k6;
            int n1 = q1, n2 = q2; bool nb = b3c;
            if (q1 == Lin && ie1 < -Ie1q) n1 = Cut;
            else if (q1 == Lin && vC1 > c1Sat) n1 = Sat;
            if (q2 == Lin && ie2 < -Ie2q) n2 = Cut;
            else if (q2 != Sat && dc.vY + vY < ySat) n2 = Sat;
            if (!b3c && dc.vB3 + vB3 > B3sat && released < 2) nb = true;
            // held at B3sat, Q3's base can only take current, never give it: once C6 stops feeding it, let go
            if (b3c && G6 * (vY - vB3) - h6 - vB3 / R3b < 0) { nb = false; released++; }
            double ic1n = ic1s, need1 = q1 == Sat ? cDen * c1Sat - hc - c1K * he2 : 0;
            if (warm) {
                warm = false;
                bool off = (q1 == Cut && g1e * (vX - vB1) + J1 > -Ie1q) || (q1 == Sat && need1 >= a1 * ie1) ||
                           (q2 == Cut && ie2Of(vC1) > -Ie2q) || (q2 == Sat && ie2 > ie2Of(vC1));
                if (off) { q1 = q2 = Lin; b3c = false; released = 0; ic1s = 0; continue; }
            }
            if (n1 == Sat) {
                // inside one set of modes the collector current Q1 needs is an affine map of the one it was given,
                // F(s) = f0 + k s, so plain iteration crawls when k is near 1: solve s = F(s) with the slope k
                // measured on earlier passes (kept per Q2 mode and clamp: it changes only with the knobs)
                double f = q1 == Sat ? need1 : a1 * ie1;
                if (q1 == Sat) {
                    double &k = kSat[q2][b3c];
                    if (havePrev && prevQ2 == q2 && prevB3 == b3c && std::fabs(ic1s - sPrev) > 1e-6 * Ie1q)
                        k = (f - fPrev) / (ic1s - sPrev);
                    havePrev = true; sPrev = ic1s; fPrev = f; prevQ2 = q2; prevB3 = b3c;
                    if (k < 0.98) f = (f - k * ic1s) / (1 - k);
                }
                ic1n = std::min(f, a1 * ie1);
            }
            bool settled = n1 != Sat || std::fabs(ic1n - ic1s) < 1e-3 * Ie1q;
            ic1s = ic1n;
            if (n1 == q1 && n2 == q2 && nb == b3c && settled) break;
            q1 = n1; q2 = n2; b3c = nb;
        }
        lastQ1 = q1; lastQ2 = q2; lastB3 = b3c; lastIc1s = ic1s;
        relin1(vX - vB1 - 220 * ie1);                                  // the junction's own share of (vX - vB1)
        in.update(vin, vB1);
        hc = 2 * Gcc * vC1 - hc;
        vE2 = (ie2 + he2) * rGe2; he2 = 2 * Gce2 * vE2 - he2;
        h6 = G6 * (vY - vB3);
        double izn = Gz * vX - hz; vcz += kCz * (izn + iz); iz = izn;
        // the splitter: Q3 a Darlington follower (soft cut-off over 2 VT), its collector the emitter current x alpha
        const double s = 2 * kVT, z = (dc.vB3 + vB3 - VbeD) * (0.5 * kInvVT);
        double E3 = std::min(E3max, s * (std::max(z, 0.0) + softTail(std::fabs(z))));   // s ln(1 + e^z)
        double C3 = 9.0 - aD * (E3 + 10e3 * iD2) - 10e3 * iD1;
        double P = C3 - vcP, P2 = E3 - vcP2, Q, w1;
        if (oneDiode) { Q = rect.one(P); iD1 = Q * (1 / 100e3) + parts::k1N4148.Is; iD2 = 0; }
        else { Q = rect.two(P, P2, w1); double it = Q * (1 / 100e3) + 2 * parts::k1N4148.Is; iD1 = w1 * it - parts::k1N4148.Is; iD2 = (1 - w1) * it - parts::k1N4148.Is; }
        vcP += kT22 * (iD1 - vcP * (1 / 2.2e6)); vcP2 += kT22 * (iD2 - vcP2 * (1 / 820e3));     // C8 || R15, C9 || R16
        probeY = dc.vY + vY; probeE3 = E3; probeQ = Q; probeB3 = dc.vB3 + vB3;
        return Q - dc.vQ;
    }
    double post(double q) { return hp3.run(hp2.run(hp1.run(q))); }   // at the host rate
};

// ---------------------------------------------------------------- the Frost suite engine
inline constexpr double kCoreRate = 176400.0;             // the cores run here (4x at 44.1 / 48 kHz)
class Engine {
public:
    double voltsPerFS = 1.0, fsPerVolt = 1.0;             // 1 V at the jack = 0 dBFS in; 1 V out = 0 dBFS
    bool octaveOffMod = false;                            // the test's control: one diode cut (set before prepare)
    bool noGuitar = false;                                // test only: drive the jack directly, as the reference is
    double coreRate = kCoreRate;                          // test only: compare other rates (set before prepare)
    double mayerDriveMin = kMayerDriveMin;                // test only: 0 = the Mayer's Drive as drawn (before 2026-11-22)
    void prepare(double sampleRate, int) {
        fs = sampleRate; R = std::max(1, (int)std::lround(coreRate / fs)); fsHi = fs * R;
        os.prepare(R, 32);                                 // the suite's one streaming oversampler (audio.hpp)
        ty.prepare(fsHi); my.prepare(fsHi, fs); ty.oneDiode = my.oneDiode = octaveOffMod; my.driveMin = mayerDriveMin;
        gtr.prepare(fs);
        hpA = std::exp(-2 * M_PI * kAmpInputHz / fs);
        design();
        reset();
    }
    void reset() {
        os.reset();
        ty.clear(); my.clear(); gtr.reset(); hpX = hpY = 0; hpPrimed = false;
    }
    void set(int id, float v) {
        switch (id) {
            case kBoost: boostK = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kVolume: volK = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kVoicing: {
                int m = std::clamp((int)std::lround(v), 0, kVoicings - 1);
                if (m != voicing) { voicing = m; if (m == Tycobrahe) ty.clear(); else my.clear(); hpPrimed = false; dirty = true; }
                break;
            }
            case kGuitarVolume: gVol = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kGuitarTone: gTone = std::clamp(v / 100.0, 0.0, 1.0); break;
        }
    }
    void process(float *Lb, float *Rb, int n) {
        if (dirty || boostK != applied[0] || volK != applied[1] || gVol != gtr.volume() || gTone != gtr.toneKnob()) design();
        for (int i = 0; i < n; i++) {
            double x = Lb[i] * voltsPerFS;
            if (!noGuitar) x = gtr.process(x);
            double y = voicing == Tycobrahe ? os.process(x, [&](double u) { return ty.step(u); })
                                            : my.post(os.process(x, [&](double u) { return my.step(u); }));
            if (!hpPrimed) { hpX = y; hpY = 0; hpPrimed = true; }      // start the amp's coupling cap charged
            double o = y - hpX + hpA * hpY; hpX = y; hpY = o;
            if (!std::isfinite(o)) { o = 0; reset(); }
            Lb[i] = (float)(o * fsPerVolt);
            if (Rb && Rb != Lb) Rb[i] = Lb[i];
        }
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.1; }
    // test access
    int oversample() const { return R; }
    const TycoCore &tyco() const { return ty; }
    const MayerCore &mayer() const { return my; }

private:
    void design() {
        ty.setKnobs(boostK, volK); my.setKnobs(boostK, volK); applied[0] = boostK; applied[1] = volK;
        // what the guitar plugs into. Tycobrahe: 0.1 uF into 680k || 820k. Mayer: R1 2M2 at the jack || (C2 10 nF
        // into 680k || 820k), as an admittance (1/R1 + s C (Rb + R1)/R1) / (1 + s C Rb)
        guitar::Load ld;
        if (voicing == Tycobrahe) { ld.R = 372e3; ld.C = 0.1e-6; }
        else { const double C = 10e-9, Rb = 372e3, R1 = 2.2e6; ld.yn = {1 / R1, C * Rb / R1 + C, 0}; ld.yd = {1, C * Rb, 0}; }
        gtr.setLoad(ld); gtr.set(gVol, gTone);
        dirty = false;
    }
    TycoCore ty; MayerCore my; guitar::Pickup gtr; audio::StreamOversampler os;
    double fs = 44100, fsHi = 176400; int R = 4;

    double boostK = kParams[kBoost].def / 100.0, volK = kParams[kVolume].def / 100.0;
    double gVol = kParams[kGuitarVolume].def / 100.0, gTone = kParams[kGuitarTone].def / 100.0;
    int voicing = (int)kParams[kVoicing].def; bool dirty = true;
    double applied[2] = {-1, -1};
    double hpA = 0.999, hpX = 0, hpY = 0; bool hpPrimed = false;
};

} // namespace octavia
