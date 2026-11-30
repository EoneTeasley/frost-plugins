// The Marshall 1959 Super Lead 100 ("plexi") as a CIRCUIT: every part with its schematic value, solved per sample by
// dk.hpp, FrostAmps' one DK solver. This is the OFFLINE REFERENCE for the plugin's light engine (src/plexi.hpp):
// his ruling of 2026-11-22 (FrostSuite/SUITE.md, "Circuits are guides, not the engine") keeps circuit solves out of
// the audio path, so this file is only ever included by tools/plexitest.cpp, which grades the light engine against
// it. It costs about 24 % of one core at 48 kHz; the plugin never runs it.
//
// HEAD ONLY: the output is the voltage across a 16 ohm load on the 16 ohm tap (a
// resistor, not a speaker); Frost Cab supplies the 4x12. 0 dBFS out = 100 V at the speaker terminals, so the amp's
// full 100 W into 16 ohms (56.6 V peak) is -4.9 dBFS. Guitar in: 0 dBFS = 1 V at the input jack x Input level.
//
// Source: "MARSHALL 1959", Unicord drawing 70-6-11 rev B, July 1970 (schematics/marshall-1959-unicord-1970.gif, from
// drtube.com); year notes from Fremstedal's history of the 100 W circuit (schematics/marshall-1959-unicord-1970.txt).
// Read off that drawing:
//   inputs   68k + 68k per channel pair, 1M at the jack (High input = the two 68k in parallel, 34k)
//   V1 ECC83 High Treble half: 100k plate, 2.7k || 0.68u cathode, 2.2n coupling, 1M Volume I with 5000p bright cap
//            (top lug to wiper), 470k || 500p mixing resistor
//   V1 Normal half: 100k plate, 820 || 250u cathode, 22n coupling, 1M Volume II, 470k mixing resistor
//   V2a ECC83: grid = the mix point, 100k plate, 820 || 0.68u cathode; DC-coupled straight to V2b
//   V2b cathode follower: plate on the preamp supply, 100k cathode resistor, drives the tone stack
//   stack    33k slope, 500p treble cap, 250k Treble, 22n bass cap, 1M Bass (rheostat), 22n mid cap to the 25k
//            Middle pot's wiper; stack output = Treble wiper, straight to the phase inverter's 22n
//   V3 ECC83 long-tail pair: 1M grid leaks to the 470 ohm bias / 10k tail junction, 82k / 100k plate loads, 47p plate
//            to plate, second grid's 0.1u to the feedback node; 22n out to each EL34 pair
//   feedback 47k from the 16 ohm tap into the bottom of the 10k tail; Presence = 5k pot there to ground, wiper 0.1u
//   power    4 x EL34 in two parallel pairs, 5.6k grid stoppers, 220k grid leaks to the bias supply, 1k screen
//            resistors, cathodes grounded (fixed bias); OT centre tap on the main B+, screens after the choke
//   supply   main 50u (100u+100u in series), choke (3 H, 110 ohm: Fremstedal), screens 50u with 56k+56k bleeders,
//            20k/1W to the PI node (50u || 50u), 10k/1W to V2 (50u), 10k/1W to V1 (50u)
// Assumed (no published figure found; each says so where it is used): OT Dagnall C1998 / Drake 1202-119 primary
// 1.75k plate to plate (Fremstedal), magnetising 30 H, leakage 7 mH, 35 ohm a half, 0.3 ohm secondary; mains +
// rectifier as 490 V behind 120 ohm (no ripple, no hum); bias -43 V (37 mA, 17.5 W a tube at idle = 70 % of
// the EL34 25 W rating, the usual setting); tone pots linear,
// volume pots audio (10 % at mid-rotation); 1959 plates "460-490 V" (Fremstedal) is the check on the supply.
// Not simulated: hum and rectifier ripple, heater, OT core saturation, the speaker's impedance (a 16 ohm resistor),
// the bias supply's own sag, microphonics. The four EL34s are two matched pairs, each pair solved as one tube with
// twice the current (exact for matched tubes).
#pragma once
#include "plexi.hpp"
#include "dk.hpp"
#include "../../PedalCircuits/src/audio.hpp"

namespace plexi { namespace circuit {

constexpr double kVrect = 490.0, kRsupply = 120.0, kVbias = -43.0;
constexpr double kRaa = 1750.0, kLoad = 16.0, kLmag = 30.0, kLleak = 7e-3, kRpri = 35.0, kRsec = 0.3;
constexpr double kCot = 300e-12;           // OT primary winding capacitance (assumed)

// A tube with its interelectrode capacitances (datasheets: ECC83 Cgp 1.7p, Cgk 1.6p, Cpk 0.46p; EL34 Cg1 15.2p, Ca 8.4p,
// Cag1 1.1p): they set how fast a clipped edge can move, so a stage with them is a well-posed circuit at any drive.
// Parasitics whose time constants are far under one circuit step (and the OT leakage and winding capacitance) are
// integrated with backward Euler: the trapezoid rule would ring them at Nyquist; their effect is ultrasonic anyway.
// Cgp is kept where its Miller multiple lands in the guitar band (V2a: ~100 pF against the ~235k mixer, about 6 kHz;
// V1: ~100 pF against the 34k/68k grid stoppers, 45 kHz, integrated as a parasitic); the rest are left out (their
// poles are ultrasonic and each costs a state on every sample).
inline void tri(dk::Net &n, const char *g, const char *p, const char *k, int miller = 0) {   // miller: 0 none, 1 parasitic (BE), 2 in band
    n.triode(g, p, k, &dk::k12AX7);
    if (miller) n.C(g, p, 1.7e-12, miller == 1);
}
inline void pent(dk::Net &n, const char *g1, const char *g2, const char *p) {   // a matched PAIR: one tube, twice the current
    n.pentode(g1, g2, p, "0", &tubes::kEL34, 2);
}

// ---------------- the preamp: inputs, V1 (both channels), volumes, mixer, V2a, V2b cathode follower, tone stack ------
// Node names (the test probes "gN" and "pN", the Normal half's grid and plate). Tube ports, in order: V1 High Treble
// (grid, plate) 0-1, V1 Normal 2-3, V2a 4-5, V2b 6-7.
struct Preamp {
    dk::Net n;
    int rInHT, rInN, rHTj, rjN, rHTg, rNg, volHa, volHb, volNa, volNb, trA, trB, bass, midA, midB;
    int vsV1, vsV2;
    enum { uIn, uV1, uV2 };
    enum { yOut, yI1, yI2 };                                   // yI1, yI2: the current the supply delivers into V1, V2
    void build() {
        n.V("in", "0");
        rInHT = n.R("in", "gHT", 34e3); rInN = n.R("in", "gN", 34e3); rHTj = n.R("gHT", "j", 68e3); rjN = n.R("j", "gN", 34e3);
        rHTg = n.R("gHT", "0", 34e3); rNg = n.R("gN", "0", 34e3); n.R("in", "0", 1e6); n.R("j", "0", 1e6);
        vsV1 = n.V("V1", "0"); vsV2 = n.V("V2", "0");
        n.R("V1", "pHT", 100e3); n.R("kHT", "0", 2.7e3); n.C("kHT", "0", 0.68e-6); tri(n, "gHT", "pHT", "kHT", 1);
        n.R("V1", "pN", 100e3); n.R("kN", "0", 820); n.C("kN", "0", 250e-6); tri(n, "gN", "pN", "kN", 1);
        n.C("pHT", "tHT", 2.2e-9); volHa = n.R("tHT", "wHT", 5e5); volHb = n.R("wHT", "0", 5e5); n.C("tHT", "wHT", 5e-9);
        n.C("pN", "tN", 22e-9); volNa = n.R("tN", "wN", 5e5); volNb = n.R("wN", "0", 5e5);
        n.R("wHT", "mix", 470e3); n.C("wHT", "mix", 500e-12); n.R("wN", "mix", 470e3);
        n.R("V2", "p2a", 100e3); n.R("k2a", "0", 820); n.C("k2a", "0", 0.68e-6); tri(n, "mix", "p2a", "k2a", 2);
        tri(n, "p2a", "V2", "T"); n.R("T", "0", 100e3);
        const std::string O = addStack(n, "T", trA, trB, bass, midA, midB);
        n.C(O, "Ol", 22e-9); n.R("Ol", "0", 1e6);              // the phase inverter's input, as a load
        n.out(O); n.outI(vsV1); n.outI(vsV2);
    }
    // The 1959's tone stack, from the stack's input node; returns the output node (the Treble wiper). tc: the treble
    // cap (the test's control swaps it).
    static std::string addStack(dk::Net &n, const std::string &T, int &trA, int &trB, int &bass, int &midA, int &midB,
                                double tc = 500e-12) {
        n.C(T, "st.c", tc); n.R(T, "st.s", 33e3);
        trA = n.R("st.c", "st.O", 125e3); trB = n.R("st.O", "st.b", 125e3);
        n.C("st.s", "st.b", 22e-9); bass = n.R("st.b", "st.mt", 5e5);
        midA = n.R("st.mt", "st.mw", 12.5e3); midB = n.R("st.mw", "0", 12.5e3); n.C("st.s", "st.mw", 22e-9);
        return "st.O";
    }
    static void setStack(dk::Net &n, int trA, int trB, int bass, int midA, int midB, double t, double l, double m) {
        n.setR(trA, rmin((1 - t) * 250e3)); n.setR(trB, rmin(t * 250e3));
        n.setR(bass, rmin(l * 1e6));
        n.setR(midA, rmin((1 - m) * 25e3)); n.setR(midB, rmin(m * 25e3));
    }
    void setKnobs(double vol1, double vol2, double tre, double bas, double mid, int jumper) {
        const double open = 1e12;
        double f1 = audioTaper(vol1), f2 = audioTaper(vol2);
        n.setR(volHa, rmin((1 - f1) * 1e6)); n.setR(volHb, rmin(f1 * 1e6));
        n.setR(volNa, rmin((1 - f2) * 1e6)); n.setR(volNb, rmin(f2 * 1e6));
        setStack(n, trA, trB, bass, midA, midB, tre, bas, mid);
        double inHT = open, inN = open, HTj = open, jN = open, HTg = open, Ng = open;
        if (jumper == 0) { inHT = 34e3; Ng = 34e3; }               // High input of High Treble; Normal's jacks empty (grounded)
        else if (jumper == 1) { inN = 34e3; HTg = 34e3; }
        else { inHT = 68e3; HTj = 68e3; jN = 34e3; }               // guitar in HT input I, patch from HT input II to Normal input I
        n.setR(rInHT, inHT); n.setR(rInN, inN); n.setR(rHTj, HTj); n.setR(rjN, jN);
        n.setR(rHTg, HTg); n.setR(rNg, Ng);
    }
};

// ---------------- the phase inverter, power amp, output transformer, feedback, presence and power supply -------------
struct PowerAmp {
    dk::Net n;
    int presA, presB, rNfb;
    enum { uIn, uRect, uBias, uI1, uI2 };                      // uI1, uI2: current INTO the V1, V2 nodes (minus the draw)
    enum { yOut, yV1, yV2, yP, yS, yPI };
    void build() {
        n.V("in", "0");
        n.C("in", "g1", 22e-9); n.R("g1", "X", 1e6); n.R("X", "K", 470); n.R("X", "F", 10e3);
        n.R("g2", "X", 1e6); n.C("g2", "F", 0.1e-6);
        presA = n.R("F", "pw", 2.5e3); presB = n.R("pw", "0", 2.5e3); n.C("pw", "0", 0.1e-6);
        rNfb = n.R("out", "F", 47e3);
        n.V("rect", "0");
        n.R("rect", "P", kRsupply); n.C("P", "0", 50e-6);
        n.R("P", "Lc", 110); n.L("Lc", "S", 3.0); n.C("S", "0", 50e-6); n.R("S", "0", 112e3);
        n.R("S", "PI", 20e3); n.C("PI", "0", 100e-6);
        n.R("PI", "V2", 10e3); n.C("V2", "0", 50e-6); n.R("V2", "V1", 10e3); n.C("V1", "0", 50e-6);
        n.V("bias", "0");
        n.I("V1"); n.I("V2");
        n.R("PI", "pa", 82e3); n.R("PI", "pb", 100e3); n.C("pa", "pb", 47e-12);
        tri(n, "g1", "pa", "K"); tri(n, "g2", "pb", "K");
        n.C("pa", "cA", 22e-9); n.R("cA", "bias", 220e3); n.R("cA", "gA", 5.6e3 / 2);
        n.C("pb", "cB", 22e-9); n.R("cB", "bias", 220e3); n.R("cB", "gB", 5.6e3 / 2);
        n.R("S", "sA", 1e3 / 2); n.R("S", "sB", 1e3 / 2);
        pent(n, "gA", "sA", "pA"); pent(n, "gB", "sB", "pB");
        // the OT: two half primaries and the secondary on one ideal core, as two ideal transformers sharing the
        // secondary (each half : secondary = nHalf, the secondary's current balancing both halves: the same equations)
        double nHalf = std::sqrt(kRaa / kLoad) / 2;               // half primary : secondary turns
        n.R("pA", "wA", kRpri); n.R("pB", "wB", kRpri);
        n.X("wA", "P", "sec", "0", nHalf); n.X("P", "wB", "sec", "0", nHalf);
        n.L("wA", "wB", kLmag);
        n.C("wA", "wB", kCot, true);
        n.R("sec", "sec2", kRsec); n.L("sec2", "out", kLleak / (4 * nHalf * nHalf), true); n.R("out", "0", kLoad);
        n.out("out"); n.out("V1"); n.out("V2"); n.out("P"); n.out("S"); n.out("PI");
    }
    void setPresence(double p) { n.setR(presA, rmin((1 - p) * 5e3)); n.setR(presB, rmin(p * 5e3)); }
};

// ---------------- the whole head, run at the circuit rate -----------------------------------------------------------
struct Amp {
    Preamp pre; PowerAmp pwr;
    double T = 1.0 / 96000;
    double ua[3] = {}, ub[5] = {};
    void build() { pre.build(); pwr.build(); }
    void compile(double t) { pre.n.compile(t); pwr.n.compile(t); }
    long misses() const { return pre.n.misses + pwr.n.misses; }
    // one circuit step: guitar volts in, speaker volts out
    double step(double vin) {
        ua[Preamp::uIn] = vin; ua[Preamp::uV1] = pwr.n.y[PowerAmp::yV1]; ua[Preamp::uV2] = pwr.n.y[PowerAmp::yV2];
        pre.n.step(ua);
        ub[PowerAmp::uIn] = pre.n.y[Preamp::yOut]; ub[PowerAmp::uRect] = kVrect; ub[PowerAmp::uBias] = kVbias;
        ub[PowerAmp::uI1] = -pre.n.y[Preamp::yI1]; ub[PowerAmp::uI2] = -pre.n.y[Preamp::yI2];   // the preamp's draw
        pwr.n.step(ub);
        return pwr.n.y[PowerAmp::yOut];
    }
    // power-up: the DC operating point of the two blocks together (the power block's DC with the preamp's draw, the
    // preamp's DC at the supply that gives; repeated until the draw settles), the states loaded from it, then a settle
    // at rate
    void powerUp(double rate) {
        T = 1.0 / rate;
        double d1 = 0, d2 = 0, v1 = 0, v2 = 0;
        for (int it = 0; it < 12; it++) {
            double u5[5] = {0, kVrect, kVbias, -d1, -d2};
            pwr.n.operatingPoint(u5);
            v1 = pwr.n.dcNode("V1"); v2 = pwr.n.dcNode("V2");
            double u3[3] = {0, v1, v2};
            pre.n.operatingPoint(u3);
            double n1 = pre.n.dcSourceCurrent(pre.vsV1), n2 = pre.n.dcSourceCurrent(pre.vsV2);
            bool settled = std::fabs(n1 - d1) < 1e-9 && std::fabs(n2 - d2) < 1e-9;
            d1 = n1; d2 = n2;
            if (settled) break;
        }
        pre.n.startFromDC(T); pwr.n.startFromDC(T);
        pwr.n.y[PowerAmp::yV1] = v1; pwr.n.y[PowerAmp::yV2] = v2;
        for (long k = 0, n = (long)(0.3 * rate); k < n; k++) step(0.0);
    }
};

class Engine {
public:
    void prepare(double sampleRate, int maxBlock) {
        fs = sampleRate; (void)maxBlock;
        R = std::max(1, (int)std::lround(circuitRate / fs));
        if (!built) { amp.build(); built = true; }
        applyKnobs();
        amp.powerUp(fs * R);
        os.prepare(R, 32, 9.0);                           // the suite's one streaming oversampler (audio.hpp), the Plexi's own Kaiser beta 9
        dirtyPre = dirtyPwr = false;
    }
    void reset() { os.reset(); }
    void set(int id, float value) {
        if (id < 0 || id >= kNumParams || knob[id] == value) return;
        knob[id] = value;
        if (id == kPresence) dirtyPwr = true; else if (id != kInput) dirtyPre = true;
    }
    void process(float *L_, float *R_, int n) {
        if (dirtyPre || dirtyPwr) {
            applyKnobs();
            if (dirtyPre) amp.pre.n.compile(amp.T);
            if (dirtyPwr) amp.pwr.n.compile(amp.T);
            dirtyPre = dirtyPwr = false;
        }
        double vin = std::pow(10.0, knob[kInput] / 20.0);
        for (int k = 0; k < n; k++) L_[k] = processSample(L_[k] * vin);
        if (R_ && R_ != L_) for (int k = 0; k < n; k++) R_[k] = L_[k];
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.5; }

    // ---- for the test tool ----
    Amp amp; bool built = false; double circuitRate = 96000.0; int R = 2;
    float knob[kNumParams] = {5, 5, 5, 5, 7, 5, 2, 0};
    float processSample(float volts) {
        const double o = os.process(volts, [this](double u) { return amp.step(u); });   // the core gets u x R
        return (float)(o / plexi::kOutVolts);
    }
private:
    void applyKnobs() {
        auto k01 = [&](int id) { return knob[id] / 10.0; };
        amp.pre.setKnobs(k01(kVol1), k01(kVol2), k01(kTreble), k01(kBass), k01(kMiddle), (int)std::lround(knob[kJumper]));
        amp.pwr.setPresence(k01(kPresence));
    }
    double fs = 48000; audio::StreamOversampler os;
    bool dirtyPre = false, dirtyPwr = false;
};

}}  // namespace plexi::circuit
