// The Tube Screamer as a CIRCUIT -- TS808, TS9, TS10, every part with its schematic value, on the circuit solver
// (src/mna.hpp). OFFLINE REFERENCE ONLY (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling
// 2026-11-22): tools/tstest.cpp checks this against hand math from the schematics, then grades the plugin's light
// engine (src/tubescreamer.hpp) against it. It is never included by the plugin.
// Sources and the per-model part values: src/tubescreamer.hpp (Values) and schematics/ts9-ts10-SOURCES.txt.
#pragma once
#include "tubescreamer.hpp"
#include "parts_mna.hpp"                               // mna:: parts from the suite's one parts list

namespace tubescreamer {
using namespace mna;

// the devices: parts::kJRC4558D (100 dB, 3 MHz, 1 V/us, swing on 9 V), parts::k2N4401 (beta 100 puts Q1's base and
// emitter where GGG's voltage chart has them), parts::k1N914

struct Pedal {
    Circuit c; VSrc *in = nullptr; Res *drive = nullptr, *toneA = nullptr, *toneB = nullptr, *volA = nullptr, *volB = nullptr;
    Model model = TS808; int outIdx = -1;
    void R(std::string a, std::string b, double v) { c.parts.push_back(new Res(c, a, b, v)); }
    Res *Rp(std::string a, std::string b, double v) { auto *r = new Res(c, a, b, v); c.parts.push_back(r); return r; }
    void C(std::string a, std::string b, double v) { c.parts.push_back(new Cap(c, a, b, v)); }
    void add(Element *e) { c.parts.push_back(e); }
    Pedal() = default;
    Pedal(const Pedal &) = delete;
    ~Pedal() { for (auto *e : c.parts) delete e; }

    // knobs 0..1 as on the pedal: drive (R19 500k log, a rheostat), tone (R20 20k, wiper towards IC1b's - input
    // = brighter), level (R21 100k log)
    void knobs(double dr, double tone, double level) {
        drive->R = part::driveOhms(dr);
        double t = part::toneFrac(tone); toneA->R = 20e3 * t; toneB->R = 20e3 * (1 - t);
        double l = part::levelFrac(level); volB->R = 100e3 * l; volA->R = 100e3 * (1 - l);
        c.invalidate();
    }
    double vout() const { return c.x[outIdx]; }
};

inline Pedal *build(Model m = TS808, double dr = 0.5, double tone = 0.5, double level = 0.5) {
    const Values v = values(m);
    auto *p = new Pedal; Circuit &c = p->c; p->model = m;
    p->add(new VSrc(c, "V9", "0", 9.0));
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // Vr: R9 10k / R10 10k divider, C7 47 uF
    p->R("V9", "VR", 10e3); p->R("VR", "0", 10e3); p->C("VR", "0", 47e-6);
    // input buffer: R22 1M5 pulldown, C1 0.022 uF, R1 1k, R2 510k bias, Q1 2N4401 follower, R3 10k
    p->R("IN", "0", 1.5e6); p->C("IN", "A1", 0.022e-6); p->R("A1", "B1", 1e3);
    if (v.ownBias) {                                          // TS10: 510k from its own 8.2k / 22k divider, 10 uF
        p->R("B1", "BB", 510e3); p->R("V9", "BB", 8.2e3); p->R("BB", "0", 22e3); p->C("BB", "0", 10e-6);
    } else p->R("B1", "VR", 510e3);
    p->add(parts::bjt(c, "V9", "B1", "E1", parts::k2N4401)); p->R("E1", "0", 10e3);
    // clipping amp IC1a: C2 1 uF (TS10: then R4 220) into +, R5 10k to Vr; feedback R7 51k + R19 Drive 500k, C4 51 pF,
    // D1/D2 1N914 back to back; ground leg C3 0.047 uF + R6 4k7 to Vr
    if (v.r4 > 0) { p->C("E1", "P0", 1e-6); p->R("P0", "P1", v.r4); }
    else p->C("E1", "P1", 1e-6);
    p->R("P1", "VR", 10e3);
    p->add(parts::opamp(c, "P1", "N1", "O1", "IC1a", parts::kJRC4558D));
    p->R("N1", "DR", 51e3); p->drive = p->Rp("DR", "O1", 250e3);
    p->C("N1", "O1", 51e-12); p->add(parts::diode(c, "N1", "O1", parts::k1N914)); p->add(parts::diode(c, "O1", "N1", parts::k1N914));
    p->C("N1", "G1", 0.047e-6); p->R("G1", "VR", 4.7e3);
    // tone: R8 1k, C5 0.22 uF to ground, R16 10k to Vr (TS10: +9 V); IC1b + at that node; R20 Tone 20k from it to
    // IC1b's -, wiper through C9 0.22 uF + R11 220 to ground; R17 1k feedback
    p->R("O1", "T", 1e3); p->C("T", "0", 0.22e-6); p->R("T", v.toneTo9V ? "V9" : "VR", 10e3);
    p->add(parts::opamp(c, "T", "M", "O2", "IC1b", parts::kJRC4558D));
    p->toneA = p->Rp("T", "TW", 10e3); p->toneB = p->Rp("TW", "M", 10e3);
    p->C("TW", "TQ", 0.22e-6); p->R("TQ", "0", 220);
    p->R("M", "O2", 1e3);
    // level: C8 1 uF, R18 1k, R21 Volume 100k log to Vr; C10 0.1 uF (TS10 C11 1 uF) to Q2, R12 510k bias from Vr
    p->C("O2", "H", 1e-6); p->R("H", "VT", 1e3);
    p->volA = p->Rp("VT", "VW", 50e3); p->volB = p->Rp("VW", "VR", 50e3);
    p->C("VW", "B2", v.c10); p->R("B2", "VR", 510e3);
    // output buffer Q2 2N4401, R14 10k; then R15 in series, C11 10 uF, R13 to ground (the model's values)
    p->add(parts::bjt(c, "V9", "B2", "E2", parts::k2N4401)); p->R("E2", "0", 10e3);
    p->R("E2", "F", v.r15); p->C("F", "OUT", 10e-6); p->R("OUT", "0", v.r13);
    p->R("OUT", "0", 1e6);                                    // the amp's input
    c.finalize(); p->outIdx = c.node("OUT");
    p->knobs(dr, tone, level);
    return p;
}

inline void powerUp(Circuit &c, double fineDt) {
    // coarse backward Euler from the supply switching on, then long steps until the slowest cap has settled (the
    // TS9/TS10 output: 10 uF into 100k, 0.9 s; the TS10 Level coupling 1 uF into about 330k), then the real step
    c.be = true; c.dt = 2e-5; c.settle(0.2);
    c.dt = 1e-3; c.settle(12.0);
    c.dt = 2e-5; c.settle(0.05);
    c.be = false; c.dt = fineDt; c.settle(0.05);
}

} // namespace tubescreamer
