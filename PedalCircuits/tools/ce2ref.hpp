// TEST ONLY: the BOSS CE-2 Chorus solved part by part on the house circuit solver (src/mna.hpp). This is the OFFLINE
// REFERENCE that tools/ce2test.cpp checks against published CE-2 measurements and hand math, and grades the plugin's
// light engine (src/ce2.hpp) against. Never include it from a plugin: no circuit is solved per sample in the audio
// path (FrostSuite/SUITE.md "Circuits are guides"). Part values, device constants and the bucket brigade (B, C, D)
// come from ce2.hpp, so the reference and the engine cannot drift apart on a part's value; what differs is how A, E and
// F are run: here every resistor, capacitor, transistor and op-amp is a solver element.
//
//  A. FRONT, MNA at the host rate: input buffer Q1 (2SC732TM follower) and the pre-emphasis IC1a (uPC4558C).
//  C. The clock oscillator (D1, R38 150k, C22 47p, MN3101 OX1 -> OX3, Q5 2SC945, R39 33k, R40 2k7, D2) simulated at
//     5 ns steps for Q4-emitter voltages 1..7 V: simulateClock() -- the numbers ce2.hpp's kClock holds.
//  E. BACK, MNA at the host rate: C14, R20, R22, Q9 (on: 250 ohm), the mixer / de-emphasis IC1b, R25, C17, R26, 1M.
//  F. LFO, MNA at host rate / 8: IC2 TL022 -- IC2a a Schmitt trigger, IC2b an integrator, RATE VR1 + R31, DEPTH VR2,
//     R35 + C21, Q4 (2SC945) into R36 / R37.
// Each circuit carries its own copy of the 4.5 V divider (R27 4k7, VR3 10k at mid, R28 4k7, C18 47u); it feeds only
// bias resistors and op-amp inputs, so splitting it changes nothing measurable.
#pragma once
#include "ce2.hpp"
#include "mna.hpp"
#include "parts_mna.hpp"
#include <memory>
#include <string>

namespace ce2ref {
using namespace mna;
using namespace ce2;

// every device from the suite's one parts list (src/parts.hpp) through its mna:: builders (src/parts_mna.hpp)
inline BJT *Q2SC732(Circuit &c, std::string C, std::string B, std::string E) { return parts::bjt(c, C, B, E, parts::k2SC732); }
inline BJT *Q2SC945(Circuit &c, std::string C, std::string B, std::string E) { return parts::bjt(c, C, B, E, parts::k2SC945); }
inline Diode *D1S1588(Circuit &c, std::string A, std::string K) { return parts::diode(c, A, K, parts::k1S1588); }
inline OpAmp *UPC4558(Circuit &c, std::string p, std::string n, std::string o, std::string id) { return parts::opamp(c, p, n, o, id, parts::kUPC4558); }
inline OpAmp *TL022(Circuit &c, std::string p, std::string n, std::string o, std::string id) { return parts::opamp(c, p, n, o, id, parts::kTL022); }

// A circuit with named-part helpers (the DS-1's pattern)
struct Board {
    Circuit c;
    struct Pot { Res *a, *b; double total; };
    void R(std::string a, std::string b, double v) { c.parts.push_back(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { c.parts.push_back(new Cap(c, a, b, v)); }
    template <class T> T *add(T *e) { c.parts.push_back(e); return e; }
    Pot pot(std::string a, std::string w, std::string b, double total, double posFromA) {
        Pot p{add(new Res(c, a, w, 1)), add(new Res(c, w, b, 1)), total}; setPot(p, posFromA); return p;
    }
    static void setPot(Pot &p, double pos) { pos = std::min(0.999, std::max(0.001, pos)); p.a->R = p.total * pos; p.b->R = p.total * (1 - pos); }
    void supply() {                          // 9 V and the 4.5 V divider R27 4k7 / VR3 10k (mid) / R28 4k7, C18 47u
        add(new VSrc(c, "V9", "0", kV9));
        R("V9", "t3", 4.7e3); R("t3", "VR", 5e3); R("VR", "b3", 5e3); R("b3", "0", 4.7e3); C("VR", "0", 47e-6);
    }
    ~Board() { for (auto *e : c.parts) delete e; }
    void settle(double dt) { c.be = true; c.dt = 2e-5; c.settle(3.0); c.be = false; c.dt = dt; c.settle(0.05); }
};

// A. input buffer + pre-emphasis. In: IN (volts). Out: PRE (IC1a pin 1, swings around VR).
struct Front : Board {
    VSrc *in = nullptr; int pre = -1, vr = -1;
    Front() {
        supply();
        in = add(new VSrc(c, "IN", "0", 0.0));
        C("IN", "a1", kC1); R("a1", "B1", kR1); R("B1", "VR", kR2);
        add(Q2SC732(c, "V9", "B1", "E1")); R("E1", "0", kR3);
        C("E1", "n2", kC2);
        R("n2", "NEG", kR4); C("n2", "n5", kC3); R("n5", "NEG", kR5);
        R("NEG", "PRE", kR6); C("NEG", "PRE", kC4);
        R("VR", "POS", 10e3);                                                    // R7
        add(UPC4558(c, "POS", "NEG", "PRE", "IC1A"));
        c.finalize(); pre = c.node("PRE"); vr = c.node("VR");
    }
};

// E. mixer / de-emphasis + output. In: DRY (IC1a's output, delayed to line up), WET (Q3's emitter). Out: OUT.
struct Back : Board {
    VSrc *dry = nullptr, *wet = nullptr; Res *wetSwitch = nullptr; int out = -1, vr = -1;
    Back() {
        supply();
        dry = add(new VSrc(c, "DRY", "0", 4.5)); wet = add(new VSrc(c, "WET", "0", 4.5));
        C("WET", "w1", kC14); R("w1", "VR", kR20); R("w1", "w2", kR22);
        wetSwitch = add(new Res(c, "w2", "SUM", kSwitchOn));
        R("DRY", "SUM", kR21);
        R("SUM", "OB", kR24); C("SUM", "c15", kC15); R("c15", "OB", kR23); C("SUM", "OB", kC16);
        add(UPC4558(c, "VR", "SUM", "OB", "IC1B"));
        R("OB", "o25", kR25); C("o25", "OUT", kC17); R("OUT", "0", kR26);
        R("OUT", "0", kRload);                                                   // the next input (amp / pedal)
        c.finalize(); out = c.node("OUT"); vr = c.node("VR");
    }
};

// F. LFO. Out: E4 (Q4's emitter, which drives the clock's clamp through R36 / R37).
struct Lfo : Board {
    Pot rate, depth; int e4 = -1, sq = -1, tri = -1, vr = -1;
    Lfo(double r, double d) {
        supply();
        add(new Comparator(c, "SP", "VR", "SQ", kTLlo, kTLhi, 0.5e6, 200));    // IC2a, Schmitt trigger
        R("SQ", "SP", kR30); R("TRI", "SP", kR29);
        rate = pot("SQ", "W1", "r31", kVR1, 1 - r);                             // VR1: wiper to the square at full Rate
        R("r31", "VR", kR31);
        R("W1", "INV", kR32); C("INV", "TRI", kC19);
        add(TL022(c, "VR", "INV", "TRI", "IC2B"));
        depth = pot("TRI", "W2", "VR", kVR2, 1 - d);                            // VR2
        R("W2", "B4", kR35); C("B4", "0", kC21);
        add(Q2SC945(c, "V9", "B4", "E4"));
        R("E4", "MID", kR36); R("MID", "0", kR37);
        c.finalize(); e4 = c.node("E4"); sq = c.node("SQ"); tri = c.node("TRI"); vr = c.node("VR");
    }
    void knobs(double r, double d) { setPot(rate, 1 - r); setPot(depth, 1 - d); c.invalidate(); }
};

// C. the clock oscillator, part by part. In: Q4's emitter voltage. Run at 5 ns steps.
struct ClockOsc : Board {
    VSrc *ve = nullptr; int ox1 = -1, ox3 = -1;
    explicit ClockOsc(double r38 = 150e3) {
        add(new VSrc(c, "V9", "0", kV9));                                        // +9Vreg
        ve = add(new VSrc(c, "VE", "0", 3.0));
        R("VE", "MID", kR36); R("MID", "0", kR37);
        add(D1S1588(c, "MID", "OX1"));                                           // D1: the clamp ("offset" voltage)
        R("V9", "OX1", r38);                                                     // R38: charges C22
        C("OX1", "OX3", 47e-12);                                                 // C22
        add(new VSrc(c, "VTH", "0", kMN3101Vth));
        add(new Comparator(c, "OX1", "VTH", "OX3", 0.0, 9.0, 9.0 / 50e-9, 1e3)); // MN3101 OX1 -> OX2 -> OX3
        R("OX3", "B5", 33e3); add(Q2SC945(c, "C5", "B5", "0"));                 // R39, Q5
        C("B5", "0", 25e-12); C("B5", "C5", 3e-12);                             // Q5's Cbe (fT 250 MHz at ~1 mA), Cob 3 pF
        R("V9", "C5", 2.7e3); add(D1S1588(c, "OX1", "C5"));                     // R40, D2: Q5 discharges C22
        c.finalize(); ox1 = c.node("OX1"); ox3 = c.node("OX3");
    }
    // oscillator frequency (Hz) at a Q4-emitter voltage: the mean period of OX1 rising through the inverter threshold
    // (each crossing is one cycle of the MN3101's oscillator), after 3 warm-up cycles
    double frequency(double vE, double dt = 5e-9) {
        ve->Vv = vE; c.be = true; c.dt = dt; c.settle(200e-9); c.be = false;
        double prev = c.v(ox1), t = 0, first = -1, last = -1; int edges = 0; const double th = kMN3101Vth;
        while (t < 200e-6 && edges < 11) {
            c.step(); t += dt; double v = c.v(ox1);
            if (prev < th && v >= th) { double te = t - dt * (v - th) / (v - prev); edges++; if (edges == 4) first = te; if (edges >= 4) last = te; }
            prev = v;
        }
        return edges >= 6 ? (edges - 4) / (last - first) : 0;
    }
};

// The oscillator frequency against Q4's emitter voltage, worked out by simulating the circuit above at each point.
inline ClockTable simulateClock(double r38 = 150e3) {
    ClockTable t{}; ClockOsc o(r38);
    for (int i = 0; i < ClockTable::n; i++) t.f[i] = o.frequency(ClockTable::v0 + i * ClockTable::dv);
    return t;
}
inline const ClockTable &simClock() { static const ClockTable t = simulateClock(); return t; }

// ---------------- the pedal, every stage on the solver ----------------
class Engine {
public:
    bool noise = true, wetOnly = false, dryOnly = false, skipRecon = false, bbdThd = true; int stages = kStages;
    const ClockTable *table = nullptr;         // default: simClock()
    double holdFcp = 0, lastFcp = 0, lastVe = 0;
    std::vector<double> *tapRecon = nullptr;

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        if (!table) table = &simClock();
        bbd.prepare(fs); R = bbd.oversample();
        front = std::make_unique<Front>(); back = std::make_unique<Back>(); lfo = std::make_unique<Lfo>(k[0], k[1]);
        applied[0] = k[0]; applied[1] = k[1];
        front->settle(1 / fs); back->settle(1 / fs);
        lfo->c.be = true; lfo->c.dt = 2e-4; lfo->c.settle(1.0); lfo->c.be = false; lfo->c.dt = kLfoDiv / fs; lfo->c.settle(0.2);
        bbd.reset(); lfoCount = 0;
        veA = veB = lfo->c.v(lfo->e4);
    }
    void reset() { bbd.reset(); lfoCount = 0; }
    void set(int id, float value) { if (id >= 0 && id < 2) k[id] = std::min(1.0, std::max(0.0, value / 100.0)); }
    int latency() const { return bbd.latency(); }
    double tail() const { return 0.5; }

    void process(float *Lb, float *Rb, int n) {
        if (k[0] != applied[0] || k[1] != applied[1]) { lfo->knobs(k[0], k[1]); applied[0] = k[0]; applied[1] = k[1]; }
        bbd.noise = noise; bbd.skipRecon = skipRecon; bbd.bbdThd = bbdThd; bbd.stages = stages; bbd.tapRecon = tapRecon;
        for (int i = 0; i < n; i++) {
            Lb[i] = (float)tick(Lb[i]);
            if (Rb != Lb) Rb[i] = Lb[i];
        }
        lastVe = veB; lastFcp = holdFcp > 0 ? holdFcp : 0.5 * (*table)(veB);
    }
    double fcpAt(double ve) const { return 0.5 * (*table)(ve); }
    const Bucket &bucket() const { return bbd; }
    Front &frontCircuit() { return *front; }
    Back &backCircuit() { return *back; }
    Lfo &lfoCircuit() { return *lfo; }

private:
    static constexpr int kLfoDiv = 8;
    double tick(double vin) {
        // LFO: one solver step every kLfoDiv host samples; Q4's emitter is interpolated in between
        if (lfoCount == 0) { veA = veB; lfo->c.step(); veB = lfo->c.v(lfo->e4); }
        double fc[16];
        for (int ph = 0; ph < R; ph++) {
            double ve = veA + (veB - veA) * ((lfoCount * R + ph + 1.0) / (R * kLfoDiv));
            fc[ph] = holdFcp > 0 ? holdFcp : 0.5 * (*table)(ve);
        }
        lfoCount = (lfoCount + 1) % kLfoDiv;

        Front &F = *front; F.in->Vv = vin; F.c.step();
        double pre = F.c.v(F.pre) - F.c.v(F.vr);
        double dryD, wetV = bbd.tick(pre, fc, dryD);

        Back &B = *back;
        B.dry->Vv = B.c.v(B.vr) + (wetOnly ? 0.0 : dryD);
        B.wet->Vv = 4.5 + (dryOnly ? 0.0 : wetV);
        B.c.step();
        return B.c.v(B.out);
    }

    double fs = 48000; int R = 4;
    double k[2] = {0.5, 0.5}, applied[2] = {-1, -1};
    std::unique_ptr<Front> front; std::unique_ptr<Back> back; std::unique_ptr<Lfo> lfo;
    Bucket bbd; double veA = 0, veB = 0; int lfoCount = 0;
};

}  // namespace ce2ref
