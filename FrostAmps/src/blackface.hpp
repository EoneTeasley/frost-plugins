// FROST SUITE: the Fender blackface AB763 amp HEAD (no speaker), built from Fender's own schematics:
//   Vibroverb AB763 (1964)  schematics/vibroverb-ab763-fender-reprint.pdf + vibroverb-ab763.pdf  (Stevie Ray Vaughan)
//   Super Reverb AB763      schematics/super-reverb-ab763.pdf                                      (Stevie Ray Vaughan)
//   Deluxe Reverb AB763     schematics/deluxe-reverb-ab763.pdf                                     (Mark Speer, Khruangbin)
// Every value below is read off those sheets; schematics/AB763-NOTES.md has each one with its source tag. Values that
// are NOT on a schematic are marked ESTIMATE where they are set (the rectifier's source resistance, the choke, the
// output transformer's magnetizing inductance, the second stage's source resistance, the neon lamp and the LDR).
//
// Signal path (both channels mix into one phase inverter, as on the amp):
//   NORMAL : 34k (input 1) -> V1A 12AX7 -> tone stack -> volume (bright) -> V1B (cathode shared with V2B) -> .047 -> 220k -> mix
//   VIBRATO: 34k -> V2A -> tone stack (Super: Middle pot) -> volume (bright) -> V2B -> .02 -> { 500 pF -> 12AT7 reverb driver
//            (both halves) -> TR4 -> spring tank -> 220k -> V4A recovery -> .003 -> Reverb pot -> 470k } + { 3.3M // 10 pF dry }
//            -> V4B -> .1 -> node T (Intensity pot + LDR "roach" to ground) -> 220k -> mix
//   mix -> .001 -> 12AT7 long-tail phase inverter (820 ohm feedback from the speaker) -> .1 -> 220k bias feeds, 1500 stoppers
//       -> two 6L6GC (Vibroverb, Super) or 6V6GT (Deluxe), 470 ohm screens -> output transformer -> speaker terminals.
//   Supply: GZ34 + first filter (node A, the transformer centre tap) -> choke -> B (screens, reverb driver, vibrato)
//       -> C (phase inverter) -> D (preamp). Every node sags with the current the amp draws: that is the "sag".
//
// The VIBRATO is a tremolo (on every AB763 sheet, all three models): a 12AX7 phase-shift oscillator (V5A) drives V5B,
// whose plate current lights a neon lamp sealed with an LDR; the LDR shunts the vibrato channel to ground through the
// Intensity pot. It never touches the power-tube bias (bias "wiggle" is the 1963 brown 6G16 Vibroverb, not AB763).
//
// REVERB: not this file's. ../../PedalCircuits/src/springreverb.hpp (namespace springreverb, another session's) carries
// the AB763 send -> 12AT7 driver -> TR4 -> tank -> recovery path; the shipping engine calls its processWet() on the
// send at node N and adds the wet at V4B's grid, the Reverb knob setting its kMix. (The circuit reference simulates the
// driver and recovery itself around the same tank, and the test holds the two within 3 dB of each other.)
//
// HEAD ONLY: the output transformer drives a resistor at the model's rated speaker impedance (8 ohm Vibroverb and
// Deluxe, 2 ohm Super). The output is the voltage at the speaker terminals, 40 V peak = 0 dBFS (kOutVoltsFS). The input
// is guitar volts, 1 V = 0 dBFS (the same as every Frost pedal), into the high-gain jack 1 of the chosen channel.
//
// TWO ENGINES. blackface::Engine (below, "THE LIGHT ENGINE") is what the plugin runs: tables and IIR filters built from
// those parts in prepare(), no circuit solved per sample (his ruling of 2026-11-22, FrostSuite/SUITE.md: "Circuits are
// guides, not the engine"), about 2% of a core. blackface_circuit.hpp holds the whole circuit solved by the DK method
// (dk.hpp): it never ships; tools/blackfacetest.cpp grades the light engine against it and against the
// published numbers. Internal rate about 96 kHz (2x at 44.1/48 kHz).
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../PedalCircuits/src/audio.hpp"
#include "../../PedalCircuits/src/springreverb.hpp"
#include "dk.hpp"                     // FrostAmps' one solver (was tubes_blackface.hpp, now attic/)
#include <complex>
#include <cstring>
#include <iterator>
#include <mutex>
#include <thread>

namespace blackface {
using namespace dk;

enum : int { pModel, pChannel, pVolume, pTreble, pMiddle, pBass, pBright, pReverb, pSpeed, pIntensity, pVibrato };
inline constexpr const char *kModelNames[] = {"Vibroverb", "Super Reverb", "Deluxe Reverb"};
inline constexpr const char *kChannelNames[] = {"Normal", "Vibrato"};
// The knobs read like the amp: 1 to 10. Middle is only on the Super Reverb's Vibrato channel; Bright is a switch on the
// Vibroverb and Super (the Deluxe has none: its Vibrato channel has a fixed 47 pF, its Normal channel nothing).
inline constexpr frost::Param kParams[] = {
    {"Model", 0, 2, 0, frost::Unit::Indexed, kModelNames},
    {"Channel", 0, 1, 1, frost::Unit::Indexed, kChannelNames},
    {"Volume", 1, 10, 4, frost::Unit::Generic},
    {"Treble", 1, 10, 6, frost::Unit::Generic},
    {"Middle", 1, 10, 5, frost::Unit::Generic},
    {"Bass", 1, 10, 4, frost::Unit::Generic},
    {"Bright", 0, 1, 0, frost::Unit::Switch},
    {"Reverb", 1, 10, 3, frost::Unit::Generic},
    {"Speed", 1, 10, 5, frost::Unit::Generic},
    {"Intensity", 1, 10, 1, frost::Unit::Generic},
    {"Vibrato pedal", 0, 1, 1, frost::Unit::Switch},
};
inline constexpr frost::PedalInfo kInfo = {"Blackface AB763 head", "BfAB", "Blackface", kParams, std::size(kParams), frost::Io::MonoIn};

inline constexpr double kInVoltsFS = 1.0;     // guitar volts at 0 dBFS in
inline constexpr double kOutVoltsFS = 40.0;   // speaker-terminal volts at 0 dBFS out

// ------------------------------------------------------------------ the three amps, as drawn
struct AmpModel {
    const char *name;
    // supply (node A = rectifier output and output transformer centre tap)
    double hvAC, nodeA, capA, capBCD, rBC, rCD, chokeH, chokeR;
    double bias;
    // preamp
    double midCap;          // tone stack mid cap
    bool superMiddle;       // Vibrato channel Middle pot (10k-A) instead of 6.8k
    double brightN, brightV; bool brightSwitch;   // bright caps (0 = none); switched or fixed
    // phase inverter feedback shunt, power stage
    double nfbShunt; const PentodeModel *tube; double otZpp, load;
    double nodeB, nodeC, nodeD;   // the schematic's printed supply voltages (Deluxe D: Robinette [R1], not printed)
};
inline constexpr AmpModel kModels[3] = {
    // Vibroverb AB763 [S-VV]: 355 VAC, A 465 V, 2x70 uF in series, 1k / 4.7k, 125C1A choke, -55 V; .047 mid; 120 pF bright
    // switches; 820/47 NFB; 2x 6L6GC; 125A7A 4k:8 ohm [R2]
    {"Vibroverb", 355, 465, 35e-6, 20e-6, 1e3, 4.7e3, 4.0, 100, -55, 0.047e-6, false, 120e-12, 120e-12, true, 47, &k6L6GC, 4000, 8, 460, 450, 410},
    // Super Reverb AB763 [S-SR]: 360 VAC, A 465 V, same supply; -52 V; .022 mid, Middle 10k-A on Vibrato; 820/100 NFB;
    // 2x 6L6GC; 125A9A 4.2k:2 ohm [R2]
    {"Super Reverb", 360, 465, 35e-6, 20e-6, 1e3, 4.7e3, 4.0, 100, -52, 0.022e-6, true, 120e-12, 120e-12, true, 100, &k6L6GC, 4200, 2, 460, 450, 410},
    // Deluxe Reverb AB763 [S-DR]: 330 VAC, A 420 V, 2x16 uF in parallel, 16 uF B/C/D, 10k / 10k, 125C3A choke, -35 V;
    // .047 mid; Vibrato 47 pF fixed bright, Normal none; 820/47 NFB; 2x 6V6GT; 125A1A 6.6k:8 ohm [R2]
    {"Deluxe Reverb", 330, 420, 32e-6, 16e-6, 10e3, 10e3, 4.0, 150, -35, 0.047e-6, false, 0, 47e-12, false, 47, &k6V6GT, 6600, 8, 415, 325, 280},
};
// ESTIMATES (not on any sheet): choke inductance and resistance above; and these (except the TR4 ratio)
inline constexpr double kOtMagnetizingH = 20.0;    // output transformer primary inductance (sets the low-end corner)
inline constexpr double kOtPrimaryOhms = 90.0;     // each half-primary's copper
inline constexpr double kTr4ZPrimary = 22800.0;    // 125A20B reverb transformer: 22,800 : 8 ohm (Hammond 1750A, listed as
                                                   // the 125A20B / 022921 replacement: hammfg.com cross-reference)
// the tank's coils: Accutronics Type 4 "A" input (8 ohm at 1 kHz) and "B" output (2250 ohm at 1 kHz), published DC
// resistance and inductance as springreverb.hpp carries them (Elliott Sound Products, Tables 1 and 3)
inline constexpr double kTr4CoreLossOhms = 220e3;  // ESTIMATE: the reverb transformer's core loss, ~10x its 22.8k primary
inline constexpr double kTankCoilOhms = springreverb::kInCoilOhmDC, kTankCoilH = springreverb::kInCoilH;
inline constexpr double kTankOutOhms = springreverb::kOutCoilOhmDC, kTankOutH = springreverb::kOutCoilH;
inline constexpr double kTr4PrimaryH = 10.0;        // 125A20B primary inductance
inline constexpr double kGZ34Drop = 15.0;          // rectifier drop at the idle current

// pot tapers: rotation 0..1 -> share of the track from the counter-clockwise end. A = audio: 30% of the track at half
// a turn (Duncan's tone-stack calculator assumes exactly this for Fender's audio pots [D]; with it, Robinette's measured
// Deluxe Reverb chain at "all pots at half" -- 1.6 V at V1A's plate -> 47 mV at V1B's grid -- comes out within 1 dB,
// while a 10%-at-half taper misses it by 10 dB: tools/blackfacetest.cpp section 4). L = linear, RA = reverse audio.
inline double tapA(double r) { const double k = 1.6945957; return (std::exp(k * r) - 1.0) / (std::exp(k) - 1.0); }
inline double tapRA(double r) { return 1.0 - tapA(1.0 - r); }
inline double knob(double v) { return std::min(1.0, std::max(0.0, (v - 1.0) / 9.0)); }   // 1..10 -> rotation
inline double potR(double r) { return std::max(r, 10.0); }                                     // a wiper end is never 0 ohm

// small-signal plate impedance of an idle 12AX7 with a 100k load: rp (62.5k) || 100k [datasheet rp]
inline constexpr double kIdlePlateOhms = 62.5e3 * 100e3 / (62.5e3 + 100e3);

// 7025/12AX7 interelectrode capacitances, from src/tubes.hpp (tubes::k7025, as the Dumble drawing lists them: grid-plate
// 2.4 pF, grid-cathode 2.3 pF). In the reference only the grid-plate one is a part: multiplied by
// the stage gain (Miller) it is ~150 pF and makes a ~30 kHz pole on the 34k input; grid-cathode 2.3 pF and
// plate-cathode 0.9 pF put their poles in the MHz and each would cost a state per tube per sample for nothing.
inline constexpr double kCgp = tubes::k7025.cgp, kCgk = tubes::k7025.ccg;
inline void addTriodeCaps(Net &n, const std::string &g, const std::string &p, const std::string &k) {
    (void)k; n.C(g, p, kCgp);
}

// The tone stack exactly as drawn, from node `in` to the treble wiper `out`. Returns resistor ids for the knobs.
struct StackIds { int trebTop, trebBot, bass, mid, volTop, volBot, bright; };
inline StackIds addToneStack(Net &n, const AmpModel &m, int channel, const std::string &in, const std::string &vol) {
    StackIds s{};
    n.C(in, "TT", 250e-12);                       // treble cap
    s.trebTop = n.R("TT", "TW", 125e3); s.trebBot = n.R("TW", "TB", 125e3);   // treble 250k-A
    n.R(in, "NS", 100e3);                         // slope resistor
    n.C("NS", "TB", 0.1e-6);                      // bass cap
    n.C("NS", "MM", m.midCap);                    // mid cap
    s.bass = n.R("TB", "MM", 125e3);              // bass 250k-A as a rheostat
    s.mid = n.R("MM", "0", (m.superMiddle && channel == 1) ? 10e3 : 6800.0);   // 6.8k, or the Super's 10k-A Middle
    s.volTop = n.R("TW", vol, 500e3); s.volBot = n.R(vol, "0", 500e3);         // volume 1M-A
    const double cb = channel == 0 ? m.brightN : m.brightV;
    s.bright = -1;
    if (cb > 0) { n.C("TW", "BR", cb); s.bright = n.R("BR", vol, m.brightSwitch ? 1e12 : 1.0); }
    return s;
}
inline void setStack(Net &n, const StackIds &s, const AmpModel &m, int channel, double vol, double treb, double mid, double bass, bool bright) {
    const double t = tapA(knob(treb)), b = tapA(knob(bass)), v = tapA(knob(vol));
    n.setR(s.trebTop, potR(250e3 * (1 - t))); n.setR(s.trebBot, potR(250e3 * t));
    n.setR(s.bass, potR(250e3 * b));
    if (m.superMiddle && channel == 1) n.setR(s.mid, potR(10e3 * tapA(knob(mid))));
    n.setR(s.volTop, potR(1e6 * (1 - v))); n.setR(s.volBot, potR(1e6 * v));
    if (s.bright >= 0 && m.brightSwitch) n.setR(s.bright, bright ? 1.0 : 1e12);
}


// =====================================================================================================================
// THE LIGHT ENGINE (what ships). His ruling of 2026-11-22 (FrostSuite/SUITE.md, "Circuits are guides, not the
// engine"): no circuit solved per sample. Every number still comes from the schematics and the tube data:
//   - each tube stage is a TABLE (grid volts -> plate volts) built in prepare() from src/tubes.hpp's curves, the stage's
//     plate load, its cathode bias point and the grid-current clamp through its source resistance;
//   - the tone stack + volume + bright cap is the schematic's own linear network, reduced to a small state-space
//     filter whenever a knob moves (no tube in it, so no solver runs per sample: it is an IIR filter);
//   - the coupling caps, the dry feed and the mixer are first-order filters and resistor dividers from the parts;
//   - the phase inverter, the two power tubes, the output transformer and the negative feedback are ONE static
//     closed-loop curve (PI input volts -> speaker volts) solved in prepare() from the same tubes and parts, with the
//     power supply (rectifier, first filter, choke, screen filter) run as three state variables for the sag;
//   - the tremolo is an LFO at the phase-shift network's own frequency driving the same lamp + LDR model;
//   - the reverb is springreverb.hpp's own AB763 send -> wet path (processWet), the owner's code by path.
// The full circuit (blackface_circuit.hpp) is the offline reference tools/blackfacetest.cpp grades this against.
// Runs at ~96 kHz (2x at 44.1/48 kHz) around everything, so the tables' clipping does not alias into the band.
// =====================================================================================================================

// first-order section by the bilinear transform: H(s) = (n1 s + n0) / (d1 s + d0)
struct FirstOrder {
    double b0 = 1, b1 = 0, a1 = 0, x1 = 0, y1 = 0;
    void design(double rate, double n1, double n0, double d1, double d0) {
        const double K = 2 * rate, d = d1 * K + d0;
        b0 = (n1 * K + n0) / d; b1 = (n0 - n1 * K) / d; a1 = (d0 - d1 * K) / d;
    }
    void highpass(double rate, double rc) { design(rate, rc, 0, rc, 1); }
    void lowpass(double rate, double rc) { design(rate, 0, 1, rc, 1); }
    double tick(double x) { const double y = b0 * x + b1 * x1 - a1 * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0; }
};

// a monotonic table, linear between 2048 points, held at its ends
struct Table {
    double lo = -1, hi = 1, inv = 1; std::vector<double> y;
    template <class F> void fill(double a, double b, int n, F f) {
        lo = a; hi = b; y.resize(n + 1); inv = n / (b - a);
        for (int i = 0; i <= n; i++) y[i] = f(a + (b - a) * i / n);
    }
    double operator()(double x) const {
        double p = (x - lo) * inv;
        if (p <= 0) return y.front();
        const int n = (int)y.size() - 1;
        if (p >= n) return y.back();
        const int i = (int)p; const double f = p - i;
        return y[i] + f * (y[i + 1] - y[i]);
    }
};

template <class F> inline double bisect(F f, double lo, double hi, int iters = 60) {   // f(lo) and f(hi) differ in sign
    double flo = f(lo);
    for (int k = 0; k < iters; k++) {
        const double m = 0.5 * (lo + hi), fm = f(m);
        if ((fm < 0) == (flo < 0)) { lo = m; flo = fm; } else hi = m;
    }
    return 0.5 * (lo + hi);
}

// one 12AX7 gain stage: plate load rl from supply, cathode bypassed (AC cathode held at its DC point), the grid fed
// through rsrc (grid current clamps the positive peaks there). rkDC = the cathode resistor times the number of tubes
// sharing it (the AB763 second stages share one 820 ohm with their twin).
struct TriodeStage {
    const TriodeModel *t = &k12AX7; double supply = 0, rl = 100e3, rkDC = 1500, rsrc = 34e3;
    double ip0 = 0, vk = 0, vp0 = 0, gm = 0, rp = 0;
    double ip(double vgk, double vpk) const { double i, dg, dp; triodePlate(*t, vgk, vpk, i, dg, dp); return i; }
    void solveDC() {
        ip0 = bisect([&](double I) { return ip(-rkDC * I, supply - rl * I - rkDC * I) - I; }, 0.0, supply / rl);
        vk = rkDC * ip0; vp0 = supply - rl * ip0;
        double i, dg, dp; triodePlate(*t, -vk, vp0 - vk, i, dg, dp); gm = dg; rp = 1.0 / dp;
    }
    double rOut() const { return rl * rp / (rl + rp); }
    // the cathode's bypass cap is not a short at low frequencies: the gain falls by (rl + rp) / (rl + rp + (mu + 1) Zk).
    // As a shelf on the grid's signal, normalised to 1 where the cap is a short. rkAC: the cathode resistance one
    // triode sees (a shared cathode: the resistor in parallel with the other triode's (rp + rl) / (mu + 1))
    void cathodeShelf(FirstOrder &f, double rate, double rkAC, double ck) const {
        const double mu = gm * rp, tc = rkAC * ck;
        f.design(rate, tc, 1, tc, 1 + (mu + 1) * rkAC / (rl + rp));
    }
    double gain() const { return gm * rOut(); }
    // the plate's swing for a source voltage vs at the grid's far end
    double plateFor(double vs) const {
        double vg = vs;
        if (vs - vk > -1.5) {
            vg = bisect([&](double g) { double ig, gg; gridConduction(*t, g - vk, ig, gg); return g + rsrc * ig - vs; }, vs - 60.0, vs);
        }
        const double vp = bisect([&](double p) { return (supply - p) / rl - ip(vg - vk, p - vk); }, vk, supply);
        return vp - vp0;
    }
    void build(Table &tb, double range) const { tb.fill(-range, range, 2048, [&](double v) { return plateFor(v); }); }
};

// the long-tailed 12AT7 phase inverter at its DC point, and its small-signal gains (first grid driven, second grid
// held): each plate's swing per volt, and how much of the input the tail (where the 1M grid leaks return) follows
struct PhaseInverter {
    double supply = 0, rl1 = 82e3, rl2 = 100e3, rk = 470, rtail = 22e3;
    double it = 0, vkt = 0, vp1 = 0, vp2 = 0, g1 = 0, g2 = 0, tailFollow = 0, rp1 = 0, rp2 = 0;
    static double ipAt(double vgk, double vpk) { double i, dg, dp; triodePlate(k12AT7, vgk, vpk, i, dg, dp); return i; }
    double plateFor(double rl, double vgk, double vkt_) const {   // plate voltage of one side at a given grid-cathode
        return bisect([&](double p) { return (supply - p) / rl - ipAt(vgk, p - vkt_); }, vkt_, supply, 40);
    }
    void solve() {
        auto sides = [&](double I, double &a, double &b, double &ia, double &ib) {
            const double kt = I * (rk + rtail), vgk = -rk * I;      // grids sit at the tail (K) through their 1M leaks
            a = plateFor(rl1, vgk, kt); b = plateFor(rl2, vgk, kt); ia = (supply - a) / rl1; ib = (supply - b) / rl2;
        };
        it = bisect([&](double I) { double a, b, ia, ib; sides(I, a, b, ia, ib); return ia + ib - I; }, 1e-6, 2 * supply / rl1);
        double ia, ib; sides(it, vp1, vp2, ia, ib); vkt = it * (rk + rtail);
        // small signal: unknowns vk (cathodes), p1, p2 for 1 V on the first grid
        double gm1, gm2, d;
        { double i; triodePlate(k12AT7, -rk * it, vp1 - vkt, i, gm1, d); rp1 = 1 / d; }
        { double i; triodePlate(k12AT7, -rk * it, vp2 - vkt, i, gm2, d); rp2 = 1 / d; }
        // i1 = gm1 (1 - vk) + (p1 - vk)/rp1 ; i2 = gm2 (0 - vk) + (p2 - vk)/rp2 ; p1 = -rl1 i1 ; p2 = -rl2 i2 ; vk = (i1 + i2)(rk + rtail)
        // -> solve the 3x3 by substitution: p = -rl (gm vg' + (p - vk)/rp)  =>  p (1 + rl/rp) = -rl (gm vg' - vk/rp)
        const double a1 = 1 + rl1 / rp1, a2 = 1 + rl2 / rp2, rt = rk + rtail;
        // p1 = -rl1 (gm1 - (gm1 + 1/rp1) vk) / a1 ; p2 = rl2 (gm2 + 1/rp2) vk / a2
        // i1 = -p1/rl1, i2 = -p2/rl2 ; vk = rt (i1 + i2)
        const double c1 = gm1 / a1, e1 = (gm1 + 1 / rp1) / a1, e2 = (gm2 + 1 / rp2) / a2;
        const double vk = rt * c1 / (1 + rt * (e1 + e2));
        g1 = -rl1 * (c1 - e1 * vk); g2 = rl2 * e2 * vk;
        tailFollow = vk * rtail / rt;                              // node K (bottom of the 470) per volt in
    }
    double inputOhms() const { return 1e6 / std::max(0.05, 1 - tailFollow); }   // the 1M leak, bootstrapped by the tail
};

// PI + power tubes + output transformer + feedback, as static curves of the PI input (volts), at the idle supply
struct PowerAmp {
    const AmpModel *m = nullptr; PhaseInverter pi; double nHalf = 0, beta = 0, bScreen = 0;
    double idleI = 0;
    // Each PI plate drives its power grid through a .1 uF cap into node GA (220k to the bias supply, 1500 ohm to the
    // grid). The plates are solved LOADED by that, so a grid driven past 0 V clamps against the PI side that is cutting
    // off (its plate rising through 82k / 100k), as on the amp. GRID BLOCKING: that grid current charges the cap, the
    // grids' average falls below the bias (the circuit reference: -55 V -> -82 V on a Vibroverb at full tilt) and both
    // tubes draw less. One state, `off` (both caps' extra charge, alike), indexes closed-loop tables built at these
    // offsets, and charges by the cap current they give.
    static constexpr int kOffsets = 8; static constexpr double kOffsetStep = 14.0;   // 0..98 V below the bias
    Table closed[kOffsets], current[kOffsets], capI[kOffsets];   // speaker volts; plate + screen amps; mean cap amps
    static constexpr double kScreenOhms = 470;   // each screen's 470 to node B (all three schematics)
    static constexpr double kCoupleF = 0.1e-6;   // the PI -> power grid coupling caps
    static constexpr double kFeedOhms = 220e3, kStopOhms = 1500;
    Table netG, netI;   // node GA (volts above the bias) -> the power grid's volts, and the current into GA
    void tube(double g, double vp, double &ia, double &is) const {   // one pentode: screen through its 470, plate
        double J[3][3], v2 = bScreen, v = vp;                          // through its half-primary's copper
        for (int k = 0; k < 4; k++) {
            pentode(*m->tube, g, v2, v, ia, is, J);
            v2 = 0.5 * (v2 + bScreen - kScreenOhms * is); v = 0.5 * (v + std::max(0.0, vp - kOtPrimaryOhms * ia));
        }
        pentode(*m->tube, g, v2, v, ia, is, J);
    }
    void tubes(double gA, double gB, double vo, double &ia, double &ib, double &is) const {
        double sa, sb;
        tube(gA, m->nodeA - nHalf * vo, ia, sa); tube(gB, m->nodeA + nHalf * vo, ib, sb);
        is = sa + sb;
    }
    // one PI plate loaded by its GA network: returns the plate, and the current it sends into GA
    double plateLoaded(double rl, double vgk, double kt, double vp0, double off, double &iga) const {
        const double p = bisect([&](double p) { return (pi.supply - p) / rl - PhaseInverter::ipAt(vgk, p - kt) - netI(p - vp0 - off); }, kt, pi.supply, 40);
        iga = netI(p - vp0 - off); return p;
    }
    // vd across the PI's grids, the caps `off` volts past their idle charge: both power grids and the mean cap current
    void piSolve(double vd, double off, double &gA, double &gB, double &cap) const {
        const double vg = pi.it * pi.rtail; double a = pi.vp1, b = pi.vp2, ia = 0, ib = 0;
        bisect([&](double I) {
            const double kt = I * (pi.rk + pi.rtail);
            a = plateLoaded(pi.rl1, vg + vd - kt, kt, pi.vp1, off, ia); b = plateLoaded(pi.rl2, vg - kt, kt, pi.vp2, off, ib);
            return (pi.supply - a) / pi.rl1 - ia + (pi.supply - b) / pi.rl2 - ib - I;
        }, 1e-7, 2 * pi.supply / pi.rl1, 40);
        gA = netG(a - pi.vp1 - off); gB = netG(b - pi.vp2 - off); cap = 0.5 * (ia + ib);
    }
    void build(const AmpModel &model, double rangeIn) {
        m = &model; bScreen = model.nodeB;
        pi.supply = model.nodeC; pi.solve();
        nHalf = 0.5 * std::sqrt(model.otZpp / model.load);
        beta = model.nfbShunt / (820.0 + model.nfbShunt);                 // speaker -> 820 -> feedback node -> shunt
        // GA's network: u volts above the bias -> grid volts (the 1500 stopper against the grid's diode) and the current
        // GA takes (the 220k to the bias + the grid's)
        std::vector<double> ii(4097);
        netG.fill(-500, 400, 4096, [&, i = 0](double u) mutable {
            const double ga = model.bias + u; double g = ga, ig = 0, gg;
            if (ga > -2.0) { g = bisect([&](double x) { double c, d; gridCurrent(*m->tube, x, c, d); return x + kStopOhms * c - ga; }, ga - 80.0, ga); gridCurrent(*m->tube, g, ig, gg); }
            ii[i++] = u / kFeedOhms + ig; return g;
        });
        netI = netG; netI.y = ii;
        double s = 1;
        for (int j = 0; j < kOffsets; j++) {
            const double off = j * kOffsetStep;
            Table pgA, pgB, pc; std::vector<double> yb(513), yc(513);
            pgA.fill(-rangeIn, rangeIn, 512, [&, i = 0](double vd) mutable { double ga; piSolve(vd, off, ga, yb[i], yc[i]); i++; return ga; });
            pgB = pgA; pgB.y = yb; pc = pgA; pc.y = yc;
            auto openLoop = [&](double vd, double *itot) {   // speaker volts for vd across the PI's grids
                const double gA = pgA(vd), gB = pgB(vd), vmax = m->nodeA / nHalf;   // driven plate at 0 V: the bracket holds
                const double vo = bisect([&](double v) { double a, b, q; tubes(gA, gB, v, a, b, q); return nHalf * m->load * (a - b) - v; }, -vmax, vmax, 36);
                if (itot) { double a, b, q; tubes(gA, gB, vo, a, b, q); *itot = a + b + q; }
                return vo;
            };
            // the open loop, tabled on its own input, gives the closed loop by one more 1-D solve per point
            Table ol; ol.fill(-rangeIn, rangeIn, 2048, [&](double vd) { return openLoop(vd, nullptr); });
            const double olMax = std::max(std::fabs(ol.y.front()), std::fabs(ol.y.back()));
            // sign: the transformer is wired so the loop is negative feedback (the amp is stable): vd = vin - s beta vo
            if (j == 0) s = ol(1e-3) > ol(-1e-3) ? 1.0 : -1.0;
            closed[j].fill(-rangeIn, rangeIn, 2048, [&](double vin) {
                return bisect([&](double vo) { return ol(vin - s * beta * vo) - vo; }, -1.01 * olMax, 1.01 * olMax, 50);
            });
            std::vector<double> cc(513);
            current[j].fill(-rangeIn, rangeIn, 512, [&, i = 0](double vin) mutable {
                const double vd = vin - s * beta * closed[j](vin); double c; openLoop(vd, &c); cc[i++] = pc(vd); return c;
            });
            capI[j] = current[j]; capI[j].y = cc;
        }
        idleI = current[0](0);
        gClosed = (closed[0](0.01) - closed[0](-0.01)) / 0.02; sLoop = s;
    }
    // the 1M grid leak returns to node K, which follows the grid twice over: through the tail (open loop), and because
    // the feedback holds the pair's grids together (G2 sits on the feedback node through its .1 uF), so only
    // vin - s beta vo of the input is across the pair at all
    double inputOhms() const { return 1e6 / std::max(0.02, (1 - pi.tailFollow) * (1 - sLoop * beta * gClosed)); }
    double gClosed = 0, sLoop = 1;
    // one sample of the power amp: speaker volts, supply amps and mean cap amps for PI input x at offset `off`
    void eval(double x, double off, double &vo, double &i, double &ic) const {
        const double p = std::min(kOffsets - 1.0001, std::max(0.0, off / kOffsetStep));
        const int j = (int)p; const double f = p - j;
        vo = closed[j](x) + f * (closed[j + 1](x) - closed[j](x));
        i = current[j](x) + f * (current[j + 1](x) - current[j](x));
        ic = capI[j](x) + f * (capI[j + 1](x) - capI[j](x));
    }
};

// the vibrato oscillator's rate (Hz) and its neon's peak current (mA) at each 1/32 of the Speed knob's turn, per model. Its rate is set by the
// phase-shift ladder AND by V5B's grid clamping the ladder on every up-swing and V5A's part-bypassed cathode, which no
// linear formula holds; so it is MEASURED from the circuit reference's oscillator (blackface_circuit.hpp, the whole
// V5A/V5B/neon netlist) by tools/blackfacetest --speed-table, and pasted here. Re-run that if the oscillator changes.
inline constexpr double kSpeedHz[3][33] = {   // tools/blackfacetest --speed-table (the circuit's oscillator rate, Hz)
    {3.700, 3.757, 3.818, 3.882, 3.950, 4.022, 4.098, 4.179, 4.265, 4.356, 4.453,
     4.556, 4.666, 4.783, 4.908, 5.041, 5.184, 5.337, 5.501, 5.679, 5.870, 6.077,
     6.303, 6.549, 6.821, 7.121, 7.457, 7.838, 8.275, 8.788, 9.404, 10.175, 11.197},   // Vibroverb
    {3.701, 3.757, 3.818, 3.882, 3.950, 4.022, 4.098, 4.179, 4.265, 4.356, 4.453,
     4.556, 4.666, 4.783, 4.907, 5.041, 5.184, 5.337, 5.501, 5.679, 5.870, 6.077,
     6.303, 6.549, 6.821, 7.121, 7.458, 7.838, 8.275, 8.788, 9.404, 10.175, 11.197},   // Super Reverb
    {3.713, 3.771, 3.832, 3.897, 3.965, 4.037, 4.114, 4.195, 4.282, 4.373, 4.471,
     4.575, 4.685, 4.802, 4.928, 5.062, 5.206, 5.360, 5.525, 5.703, 5.896, 6.104,
     6.331, 6.579, 6.851, 7.154, 7.491, 7.874, 8.314, 8.829, 9.449, 10.224, 11.250},   // Deluxe Reverb
};
inline constexpr double kLampPeakMA[3][33] = {   // tools/blackfacetest --speed-table (the circuit's neon peak current, mA)
    {1.655, 1.655, 1.654, 1.653, 1.651, 1.648, 1.644, 1.640, 1.634, 1.627, 1.619,
     1.609, 1.598, 1.585, 1.571, 1.555, 1.536, 1.516, 1.494, 1.469, 1.442, 1.412,
     1.378, 1.342, 1.302, 1.259, 1.211, 1.158, 1.099, 1.034, 0.961, 0.878, 0.781},   // Vibroverb
    {1.655, 1.655, 1.654, 1.653, 1.651, 1.648, 1.644, 1.640, 1.634, 1.627, 1.618,
     1.609, 1.598, 1.585, 1.571, 1.554, 1.536, 1.516, 1.494, 1.469, 1.441, 1.411,
     1.378, 1.342, 1.302, 1.258, 1.210, 1.158, 1.099, 1.034, 0.961, 0.878, 0.781},   // Super Reverb
    {1.473, 1.474, 1.473, 1.473, 1.471, 1.469, 1.466, 1.462, 1.457, 1.451, 1.444,
     1.436, 1.427, 1.416, 1.403, 1.389, 1.373, 1.356, 1.336, 1.314, 1.290, 1.264,
     1.235, 1.203, 1.168, 1.129, 1.087, 1.040, 0.988, 0.930, 0.865, 0.791, 0.704},   // Deluxe Reverb
};
// the neon is lit (> 0.02 mA) 24.3% of each cycle on average

struct LightAmp {
    const AmpModel *m = nullptr;
    TriodeStage v1, v2, v4;          // input stage, second stage (cathode shared), recovery V4B (cathode shared)
    Table t1, t2, t4;
    PowerAmp pwr;
    double rSupply = 0, iRest = 0, vPeak = 0;   // rectifier source resistance, the rest of the amp's idle current
    double speedHz[33], lampPeakA[33];
    void build(const AmpModel &model) {
        m = &model;
        v1.supply = v2.supply = v4.supply = model.nodeD;
        v1.rkDC = 1500; v1.rsrc = 34e3;
        v2.rkDC = 2 * 820; v2.rsrc = kV2SourceOhms;
        v4.rkDC = 2 * 820; v4.rsrc = 220e3 * 470e3 / (220e3 + 470e3);
        v1.solveDC(); v2.solveDC(); v4.solveDC();
        v1.build(t1, 40); v2.build(t2, 60); v4.build(t4, 60);
        pwr.build(model, 30);
        // the supply: the rectifier's source resistance is whatever holds node A at the schematic's voltage with
        // the whole amp's idle current (same rule as the circuit reference)
        vPeak = model.hvAC * std::sqrt(2.0) - kGZ34Drop;
        iRest = 2 * v1.ip0 + 2 * v2.ip0 + 2 * v4.ip0 + pwr.pi.it + kDriverIdleAmps + kVibratoIdleAmps;
        rSupply = (vPeak - model.nodeA) / (pwr.idleI + iRest);
        int w = 2; for (int k = 0; k < 3; k++) if (std::strcmp(model.name, kModels[k].name) == 0) w = k;
        for (int k = 0; k <= 32; k++) { speedHz[k] = kSpeedHz[w][k]; lampPeakA[k] = 1e-3 * kLampPeakMA[w][k]; }
    }
    static constexpr double kV2SourceOhms = 150e3;      // ESTIMATE: the volume wiper's resistance at mid travel
    static constexpr double kDriverIdleAmps = 4e-3;     // reverb driver pair, ~9 V on 2.2k (schematic cathode volts)
    static constexpr double kVibratoIdleAmps = 1.2e-3;  // V5A + V5B
};

// the three amps' tables depend on nothing but the schematics, so they are built once per process (the first
// instance pays, every later one copies) -- never on the audio thread
inline const LightAmp &builtAmp(int m) {
    static LightAmp amps[3]; static std::once_flag once;
    std::call_once(once, [] {
        std::thread t[3]; for (int k = 0; k < 3; k++) t[k] = std::thread([k] { amps[k].build(kModels[k]); });
        for (auto &x : t) x.join();
    });
    return amps[m];
}

class Engine {
public:
    void prepare(double sampleRate, int maxBlock) {
        fs = sampleRate; R = std::max(1, (int)std::lround(96000.0 / fs)); rate = fs * R; T = 1.0 / rate;
        h = audio::lowpass(48 * R + 1, 0.9 / R, 9.0); L = (int)h.size();
        xh.assign(2 * (L / R + 2), 0.0); yh.assign(2 * (L + R), 0.0);
        for (int a = 0; a < 3; a++) {
            amps[a] = builtAmp(a);
            for (int c = 0; c < 2; c++) {
                Net &n = stackNet[a][c]; n = Net();
                n.V("S", "0"); n.R("S", "P1", amps[a].v1.rOut());
                stack[a][c] = addToneStack(n, kModels[a], c, "P1", "VW");
                n.C("VW", "0", kCgk + kCgp * (1 + amps[a].v2.gain()));   // V2B's input capacitance (Miller)
                n.out("VW"); n.out("P1");   // V2B's grid, and V1A's plate as the stack loads it
            }
        }
        chunk = std::max(1, maxBlock);
        ub.assign(chunk * R, 0.0); front.assign(chunk * R, 0.0); send.assign(chunk * R, 0.0f);
        spring.prepare(rate, chunk * R);
        knobsDirty = true; applyKnobs(true);
        reset();
    }
    void reset() {
        std::fill(xh.begin(), xh.end(), 0.0); std::fill(yh.begin(), yh.end(), 0.0); xi = yi = 0;
        for (auto &row : stackNet) for (auto &n : row) n.zero();
        for (FirstOrder *f : {&inLP, &hpN, &dry, &hpT, &hpPI, &hpOut, &shelf1, &shelf2, &shelf4}) f->reset();
        spring.reset();
        LightAmp &a = amps[model];
        supA = a.m->nodeA; iChoke = a.iRest; supB = supA - a.m->chokeR * iChoke; block = 0;
        phase = 0; lampI = 0; ldrG = kLdrDark; ctl = 0; gMix = mixGain(); dgMix = 0;
    }
    void set(int id, float value) { if (id >= 0 && id < (int)std::size(kParams) && knobs[id] != value) { knobs[id] = value; knobsDirty = true; } }
    int latency() const { return (L - 1) / R; }
    double tail() const { return spring.tail(); }

    void process(float *Lb, float *Rb, int n) {
        if (knobsDirty) applyKnobs(false);
        const int nxh = (int)xh.size() / 2, nyh = (int)yh.size() / 2;
        for (int at = 0; at < n; at += chunk) {
            const int cnt = std::min(chunk, n - at);
            for (int s = 0; s < cnt; s++) {                        // up: 2x by the polyphase low-pass
                xi = xi + 1 == nxh ? 0 : xi + 1;
                xh[xi] = xh[xi + nxh] = Lb[at + s] * kInVoltsFS;
                const double *xw = &xh[xi + nxh];
                for (int ph = 0; ph < R; ph++) {
                    double u = 0;
                    for (int k = ph, mm = 0; k < L; k += R, mm++) u += h[k] * xw[-mm];
                    ub[s * R + ph] = u * R;
                }
            }
            run(ub.data(), ub.data(), cnt * R);
            for (int s = 0; s < cnt; s++) {                        // down: the same low-pass, every R-th output
                for (int ph = 0; ph < R; ph++) { yi = yi + 1 == nyh ? 0 : yi + 1; yh[yi] = yh[yi + nyh] = ub[s * R + ph]; }
                double o = 0; const double *yw = &yh[yi + nyh];
                for (int k = 0; k < L; k++) o += h[k] * yw[-k];
                Lb[at + s] = (float)(o / kOutVoltsFS);
                if (Rb != Lb) Rb[at + s] = Lb[at + s];
            }
        }
    }

    // a block at the internal rate, guitar volts in, speaker volts out (in place is fine). Two passes, because the tank
    // is called once per block (springreverb's rule): the preamp up to the reverb send for the whole block, the tank
    // on the send, then everything after it
    void run(const double *in, double *out, int n) {
        for (int i = 0; i < n; i++) { front[i] = preamp(in[i]); send[i] = (float)front[i]; }
        if (channel == 1) spring.processWet(send.data(), n);       // the tank's wet at V4B's grid (owner's code)
        for (int i = 0; i < n; i++) out[i] = rest(front[i], send[i]);
    }
    // one step (the test tool's probe; the plugin runs whole blocks through run())
    double tick(double vin) { double o; run(&vin, &o, 1); return o; }

private:
    // V1A -> stack + volume -> V2B; returns node N (the .02 uF's far end: the send) on the Vibrato channel, V2B's plate
    // on the Normal
    double preamp(double vin) {
        LightAmp &a = amps[model];
        double su[1] = {a.t1(shelf1.tick(inLP.tick(vin)))};         // V1A's plate, unloaded (the stage's Thevenin)
        Net &sn = stackNet[model][channel]; sn.step(su);
        tap.v1p = sn.y[1]; tap.v2g = sn.y[0];
        tap.v2p = a.t2(shelf2.tick(tap.v2g));
        return channel == 1 ? hpN.tick(tap.v2p) : tap.v2p;
    }
    double rest(double fr, double wet) {
        LightAmp &a = amps[model];
        // the tremolo and the mixer's gains move at a control rate (controlStep, every kCtl samples: 12 kHz), ramped
        // linearly between; the counter is state, so how the host slices its blocks never changes a sample
        if (ctl == 0) controlStep();
        ctl = ctl + 1 == kCtl ? 0 : ctl + 1;
        gMix += dgMix;
        double mix;
        if (channel == 0) mix = fr * gMix;
        else {
            tap.g4 = dry.tick(fr) + wet;                            // the dry feed (3.3M // 10 pF) + the tank
            const double v4 = hpT.tick(a.t4(shelf4.tick(tap.g4)));  // .1 uF into node T (unloaded)
            tap.v4p = v4 * gMix;                                    // node T = V4B's plate as the mixer loads it
            mix = tap.v4p * gTtoPI;
        }
        tap.pig = hpPI.tick(mix);                                  // .001 uF into the bootstrapped grid leak
        // power amp at the sagging supply: the clipping level follows node A, the small-signal gain does not
        const double k = supA / a.m->nodeA;
        double vo, iPlates, ig;
        a.pwr.eval(tap.pig / k, block / k, vo, iPlates, ig); vo *= k; iPlates *= k; ig *= k;
        block = std::min(k * PowerAmp::kOffsetStep * (PowerAmp::kOffsets - 1), std::max(0.0, block + T / PowerAmp::kCoupleF * ig));   // the caps: grid current in, 220k out
        // supply: rectifier (Thevenin) -> A (first filter) -> choke -> B (screen filter) -> the rest of the amp
        supA += T / a.m->capA * ((a.vPeak - supA) / a.rSupply - iPlates - iChoke);
        iChoke += T / a.m->chokeH * (supA - supB - a.m->chokeR * iChoke);
        supB += T / a.m->capBCD * (iChoke - a.iRest);
        tap.A = supA; tap.B = supB; tap.blk = block; tap.spk = hpOut.tick(vo);
        return tap.spk;
    }

    // the LFO at the network's frequency, the lamp lit on the positive part of each swing, the LDR following it
    void controlStep() {
        phase += kCtl * lfoHz * T; if (phase >= 1) phase -= 1;
        const double sw = std::sin(2 * M_PI * phase);
        lampI = pedal ? lampPeak * std::max(0.0, (sw - kLampStrike) / (1 - kLampStrike)) : 0.0;
        const double target = kLdrDark + kLdrLit * std::pow(lampI / 0.2e-3, kLdrGamma);
        ldrG += (target - ldrG) * (target > ldrG ? ldrRise : ldrFall);
        dgMix = (mixGain() - gMix) / kCtl;
    }
    // the mixer, mid-band: each side's plate through its resistors into the PI's grid (the Intensity pot and the LDR hang
    // on node T of the vibrato side whichever channel plays). Normal: V2B's plate -> PI grid. Vibrato: V4B's unloaded
    // plate -> node T (then gTtoPI, fixed, to the PI grid).
    double mixGain() const {
        const double rldr = 1.0 / ldrG, z1 = rIntTop + rIntBot * rldr / (rIntBot + rldr);
        if (channel == 0) {
            const double zv = 220e3 + z1 * rOut4 / (z1 + rOut4), zm = zv * rPI / (zv + rPI);
            return zm / (rOut2 + 220e3 + zm);
        }
        const double zm = (220e3 + rOut2) * rPI / (220e3 + rOut2 + rPI), z2 = 220e3 + zm, zt = z1 * z2 / (z1 + z2);
        return zt / (rOut4 + zt);
    }

public:
    struct Taps { double v1p = 0, v2g = 0, v2p = 0, g4 = 0, v4p = 0, pig = 0, spk = 0, A = 0, B = 0, blk = 0; } tap;
    LightAmp amps[3];
    int model = 0, channel = 1;
    double lampI = 0, ldrG = kLdrDark, lfoHz = 5, lampPeak = 1e-3;
    int circuitRate() const { return (int)rate; }
    springreverb::Engine spring;
    static constexpr double kLdrDark = 1.0 / 10e6;   // ESTIMATE: CdS cell dark resistance ~10 Mohm (as the reference)
    static constexpr double kLdrLit = 1.0 / 6e3;     // ESTIMATE: ~6 kohm at 0.2 mA of neon current
    static constexpr double kLdrGamma = 0.9;         // ESTIMATE: CdS conductance ~ light^0.9
    static constexpr double kLampStrike = 0.72;      // the neon is lit 24% of each cycle in the circuit reference (--speed-table)

private:
    double fs = 48000, rate = 96000, T = 1.0 / 96000; int R = 2;
    std::vector<double> h, xh, yh, ub, front; std::vector<float> send; int L = 0, xi = 0, yi = 0, chunk = 1;
    Net stackNet[3][2]; StackIds stack[3][2];
    FirstOrder inLP, hpN, dry, hpT, hpPI, hpOut, shelf1, shelf2, shelf4;
    float knobs[std::size(kParams)] = {};
    bool knobsDirty = true, pedal = true;
    double rIntTop = 50e3, rIntBot = 0, rPI = 2e6;
    double supA = 0, supB = 0, iChoke = 0, block = 0, phase = 0, ldrRise = 0, ldrFall = 0;
    static constexpr int kCtl = 8;   // control-rate divider: 96 kHz / 8 = 12 kHz
    int ctl = 0; double gMix = 0, dgMix = 0, gTtoPI = 0, rOut2 = 0, rOut4 = 0;

    void applyKnobs(bool all) {
        const int newModel = (int)std::lround(std::min(2.0f, std::max(0.0f, knobs[pModel])));
        const int newChannel = knobs[pChannel] >= 0.5f ? 1 : 0;
        const bool switched = newModel != model || newChannel != channel;
        model = newModel; channel = newChannel;
        LightAmp &a = amps[model];
        for (int ai = 0; ai < 3; ai++) for (int c = 0; c < 2; c++) {
            if (!all && (ai != model || c != channel)) continue;
            setStack(stackNet[ai][c], stack[ai][c], kModels[ai], c, knobs[pVolume], knobs[pTreble], knobs[pMiddle], knobs[pBass], knobs[pBright] >= 0.5f);
            if (stackNet[ai][c].dirty) stackNet[ai][c].compile(T);
        }
        const double rv = knob(knobs[pReverb]);                  // Reverb 100k-L
        spring.set(springreverb::kMix, (float)(10.0 * rv));
        const double iv = tapRA(knob(knobs[pIntensity]));        // Intensity 50k-RA
        rIntTop = potR(50e3 * (1 - iv)); rIntBot = potR(50e3 * iv);
        const double sp = knob(knobs[pSpeed]) * 32; const int si = std::min(31, (int)sp);
        lfoHz = a.speedHz[si] + (sp - si) * (a.speedHz[si + 1] - a.speedHz[si]);
        lampPeak = a.lampPeakA[si] + (sp - si) * (a.lampPeakA[si + 1] - a.lampPeakA[si]);
        pedal = knobs[pVibrato] >= 0.5f;
        rPI = a.pwr.inputOhms();
        rOut2 = a.v2.rOut(); rOut4 = a.v4.rOut();
        { const double zm = (220e3 + rOut2) * rPI / (220e3 + rOut2 + rPI); gTtoPI = zm / (220e3 + zm); }
        if (switched || all) { gMix = mixGain(); dgMix = 0; }
        // fixed filters of this amp: grid-stopper + Miller at V1A, the .02 to node N (driver 1M // dry 3.3M + 220k),
        // the dry feed 3.3M // 10 pF into 220k // (470k + the Reverb wiper), V4B's .1 into node T, the PI's .001
        inLP.lowpass(rate, 34e3 * (kCgk + kCgp * (1 + a.v1.gain())));
        hpN.highpass(rate, 0.02e-6 * (a.v2.rOut() + 1e6 * 3.52e6 / 4.52e6));
        const double rw = 100e3 * rv * (1 - rv) + 1e3, rl = 1 / (1 / 220e3 + 1 / (470e3 + rw)), rs = 3.3e6, c10 = 10e-12;
        const double zt0 = 50e3 * 220e3 / 270e3, g4 = a.v4.gm * a.v4.rOut() * zt0 / (a.v4.rOut() + zt0);
        const double cin = kCgk + kCgp * (1 + g4);                  // V4B's grid: Cgk + Cgp (1 + its gain)
        dry.design(rate, rl * rs * c10, rl, rs * rl * (c10 + cin), rs + rl);
        hpT.highpass(rate, 0.1e-6 * (a.v4.rOut() + 50e3));
        const double zmix = 1 / (1 / (220e3 + a.v2.rOut()) + 1 / (220e3 + a.v4.rOut()));
        hpPI.highpass(rate, 0.001e-6 * (rPI + zmix));
        hpOut.highpass(rate, 1.0 / (2 * M_PI * 5.0));            // DC guard on the output (5 Hz)
        // the cathodes' 25 uF bypass caps: V1A on its own 1500; the second stages and V4A/V4B in pairs on one 820 each
        auto shared = [](const TriodeStage &st) { const double other = (st.rp + st.rl) / (st.gm * st.rp + 1); return 820.0 * other / (820.0 + other); };
        a.v1.cathodeShelf(shelf1, rate, 1500, 25e-6);
        a.v2.cathodeShelf(shelf2, rate, shared(a.v2), 25e-6);
        a.v4.cathodeShelf(shelf4, rate, shared(a.v4), 25e-6);
        ldrRise = 1.0 - std::exp(-kCtl * T / 0.005); ldrFall = 1.0 - std::exp(-kCtl * T / 0.040);   // as the reference (ESTIMATES)
        if (switched && !all) reset();
        knobsDirty = false;
    }
};

}  // namespace blackface
