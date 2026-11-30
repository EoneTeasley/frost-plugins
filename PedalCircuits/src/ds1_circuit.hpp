// The Boss DS-1 Distortion as a CIRCUIT, every part with its schematic value, on the circuit solver (src/mna.hpp).
// OFFLINE REFERENCE ONLY since 2026-11-22 (FrostSuite/SUITE.md, "Circuits are guides, not the engine": this ran in
// the plugin at 17% of a core in FL). tools/ds1test.cpp checks it against hand math, then grades the plugin's light
// engine (src/ds1.hpp) against it. It is never included by the plugin.
// Source: "BOSS DS-1 DISTORTION (dual op-amp version)", drawn 01/2008 by Muhammad Iqbal (thanks to Brett Miller for
// part values), as posted by Thermionic Studios: schematics/ds1-dual-opamp.png. Hollow circles on that drawing are
// the 4.5 V reference (R24/R25 10k/10k, C15 47 uF); ground symbols are ground.
//
// What is NOT simulated, and why:
//  - the electronic footswitch (Q4/Q5 flip-flop, Q8 bypass JFET, LED). The pedal is always ON here, so the two
//    effect-path switch JFETs Q6 and Q7 are drawn as their ON channel resistance (2SK30A at Vgs = 0, ~250 ohm).
//  - D1 (reverse-polarity shunt) and C23 (supply bulk cap): the supply here is an ideal 9 V.
// Device models: 2SC2240 = a Toshiba-attributed SPICE set (Is 99.13 fA, Bf 352.8, Br 1.663); Q3 (2SC732 on the
// Japanese board, unnamed on this drawing) uses the same numbers; 1N4148 = the 1N914 die (Is 2.52 nA, n 1.752);
// M5223AL = a single-supply LM358/NJM2904-class dual (Electrosmash names the NJM2904 for this board): A0 100 dB,
// GBW 1 MHz, 0.5 V/us, output from ~0.05 V to V+ - 1.5 V.
#pragma once
#include "mna.hpp"
#include "parts_mna.hpp"
#include "audio.hpp"
#include <map>

namespace ds1circuit {
using namespace mna;

// device numbers from the suite's one parts list (src/parts.hpp, via parts_mna.hpp)

struct DS1 {
    Circuit c; VSrc *in = nullptr; int outIdx = -1;
    struct Pot { Res *a, *b; double total; };
    std::map<std::string, Pot> pots;
    void R(std::string a, std::string b, double v) { c.parts.push_back(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { c.parts.push_back(new Cap(c, a, b, v)); }
    void add(Element *e) { c.parts.push_back(e); }
    void pot(std::string a, std::string w, std::string b, double total, double pos, std::string name) {   // pos 0..1 from a
        auto *ra = new Res(c, a, w, 1), *rb = new Res(c, w, b, 1); add(ra); add(rb);
        pots[name] = Pot{ra, rb, total}; setPot(pots[name], pos);
    }
    static void setPot(Pot &p, double pos) { pos = std::min(0.999, std::max(0.001, pos)); p.a->R = p.total * pos; p.b->R = p.total * (1 - pos); }
    double vout() const { return c.x[outIdx]; }

    // knobs 0..1, clockwise = 1: dist (more gain), tone (brighter), level (louder)
    void knobs(double dist, double tone, double level) {
        setPot(pots.at("dist"), dist);       // VR1 100kB: OUT end -> wiper share grows with Dist
        setPot(pots.at("tone"), tone);       // VR3 20kB: from the low-pass end (R16/C12) to the high-pass end (C11/R15/R17)
        setPot(pots.at("level"), 1 - level); // VR2 100kB: wiper toward the top as Level goes up
        c.invalidate();
    }
};

inline DS1 *build(double dist = 0.5, double tone = 0.5, double level = 0.5) {
    auto *p = new DS1; Circuit &c = p->c;
    p->add(new VSrc(c, "V9", "0", 9.0));
    // power: R24 / R25 10k divider, C15 47 uF -> VR (the hollow circles)
    p->R("V9", "VR", 10e3); p->R("VR", "0", 10e3); p->C("VR", "0", 47e-6);
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // input buffer Q1: R1 1k, C1 47n, R2 470k to VR, emitter follower R3 10k to ground
    p->R("IN", "a1", 1e3); p->C("a1", "B1", 47e-9); p->R("B1", "VR", 470e3);
    p->add(parts::bjt(c, "V9", "B1", "E1", parts::k2SC2240)); p->R("E1", "0", 10e3);
    // C2 0.47 uF, R4 100k to VR, switch Q6 (on), R5 1M to VR, C3 47n
    p->C("E1", "S6", 0.47e-6); p->R("S6", "VR", 100e3);
    p->R("S6", "D6", parts::k2SK30A_on); p->R("D6", "VR", 1e6); p->C("D6", "B2", 47e-9);
    // transistor booster Q2: R6 100k base to ground, R7 470k + C4 250p collector to base, R8 10k to V+, R9 22 emitter
    p->R("B2", "0", 100e3); p->R("C2", "B2", 470e3); p->C("C2", "B2", 250e-12); p->R("V9", "C2", 10e3);
    p->add(parts::bjt(c, "C2", "B2", "E2", parts::k2SC2240)); p->R("E2", "0", 22);
    // C5 68n, R10 100k to VR, R39 47k into IC1A (buffer), D8 1N4148 from ground to pin 3
    p->C("C2", "a5", 68e-9); p->R("a5", "VR", 100e3); p->R("a5", "P3", 47e3); p->add(parts::diode(c, "0", "P3", parts::k1N4148));
    p->add(parts::opamp(c, "P3", "O1", "O1", "IC1A", parts::kM5223));
    // IC1B gain stage: + from IC1A; - through R11 100k from the Dist wiper; VR1 100kB from OUT to R13 4k7 + C8 0.47u
    // to ground; C7 100p from OUT to the wiper; R40 1k from OUT to V+
    p->add(parts::opamp(c, "O1", "N6", "O7", "IC1B", parts::kM5223));
    p->R("N6", "W1", 100e3);
    p->pot("O7", "W1", "b1", 100e3, dist, "dist");
    p->R("b1", "c8", 4.7e3); p->C("c8", "0", 0.47e-6);
    p->C("O7", "W1", 100e-12);
    p->R("O7", "V9", 1e3);
    // clipper: R14 2k2, C9 0.47 uF (NP), D4 / D5 1N4148 back to back and C10 10n, all to VR
    p->R("O7", "a14", 2.2e3); p->C("a14", "T", 0.47e-6);
    p->add(parts::diode(c, "T", "VR", parts::k1N4148)); p->add(parts::diode(c, "VR", "T", parts::k1N4148)); p->C("T", "VR", 10e-9);
    // tone: R16 6k8 + C12 100n to VR (low side); C11 22n + R15 2k2 then R17 6k8 to VR (high side); VR3 20kB between
    p->R("T", "LP", 6.8e3); p->C("LP", "VR", 100e-9);
    p->C("T", "a11", 22e-9); p->R("a11", "HP", 2.2e3); p->R("HP", "VR", 6.8e3);
    p->pot("LP", "TW", "HP", 20e3, tone, "tone");
    // level: VR2 100kB from the tone wiper to VR, wiper -> R18 10k -> switch Q7 (on) -> R19 1M to VR, C13 47n
    p->pot("TW", "LW", "VR", 100e3, 1 - level, "level");
    p->R("LW", "S7", 10e3); p->R("S7", "D7", parts::k2SK30A_on); p->R("D7", "VR", 1e6); p->C("D7", "B3", 47e-9);
    // output buffer Q3: R20 1M base to VR, emitter R21 10k to ground, R22 1k, C14 1 uF, R23 100k to ground
    p->R("B3", "VR", 1e6);
    p->add(parts::bjt(c, "V9", "B3", "E3", parts::k2SC2240)); p->R("E3", "0", 10e3);
    p->R("E3", "a22", 1e3); p->C("a22", "OUT", 1e-6); p->R("OUT", "0", 100e3);
    p->R("OUT", "0", 1e6);                                   // the next input (amp / pedal) load
    c.finalize(); p->outIdx = c.node("OUT");
    return p;
}
inline void destroy(DS1 *p) { if (!p) return; for (auto *e : p->c.parts) delete e; delete p; }

// The streaming circuit path the plugin ran until 2026-11-22 (4 x 44.1 kHz = 176.4 kHz): kept for the reference
// renders in tools/ds1test.cpp, never in the plugin.
struct CircuitEngine {
    DS1 *p = nullptr; int R = 4; audio::StreamOversampler os;   // the one streaming oversampler, 64 taps per R
    double voltsPerFS = 1.0, fsPerVolt = 1.0;               // guitar volts at 0 dBFS in; 1 V out = 0 dBFS
    double k[3] = {-1, -1, -1};
    ~CircuitEngine() { destroy(p); }
    int latency() const { return os.latency(); }
    void prepare(double fs, double dist, double tone, double level, double circuitRate = 176400.0) {   // not real-time
        destroy(p);
        R = std::max(1, (int)std::lround(circuitRate / fs));
        p = build(dist, tone, level); k[0] = dist; k[1] = tone; k[2] = level;
        os.prepare(R, 64);
        Circuit &c = p->c;
        c.be = true; c.dt = 2e-5; c.settle(4.0);            // power-up
        c.be = false; c.dt = 1.0 / (fs * R); c.settle(0.05);
    }
    void knobs(double dist, double tone, double level) {
        if (dist == k[0] && tone == k[1] && level == k[2]) return;
        p->knobs(dist, tone, level); k[0] = dist; k[1] = tone; k[2] = level;
    }
    void clearFilters() { os.reset(); }
    float process(float in) {
        const double o = os.process(in * voltsPerFS, [&](double u) { p->in->Vv = u; p->c.step(); return p->vout(); });
        return (float)(o * fsPerVolt);
    }
};

} // namespace ds1circuit
