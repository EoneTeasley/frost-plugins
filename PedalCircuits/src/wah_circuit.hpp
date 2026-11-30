// The wah as a CIRCUIT -- the Vox V846 and the Cry Baby GCB-95, every part with its schematic value, on the circuit
// solver (src/mna.hpp). OFFLINE REFERENCE ONLY (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling
// 2026-11-22): tools/wahtest.cpp grades THIS against the published measurements, fits the plugin's light engine
// (src/wah.hpp) to it ("wahtest fit" prints the table), and grades the engine against it. Never included by the plugin.
// Sources for every value: the header of src/wah.hpp.
#pragma once
#include "wah.hpp"
#include "guitar.hpp"
#include "mna.hpp"
#include "parts_mna.hpp"
#include <algorithm>
#include <memory>
#include <string>

namespace wah {
using namespace mna;

// ---------------------------------------------------------------- the two pedals' part values
struct Spec {
    const char *name;
    bool buffer;            // GCB-95: MPSA13 emitter-follower input buffer
    double R4, R7, R8, C2;  // Q1 emitter, the "Q" resistor across L1, Q1 bias divider bottom, the feedback cap
    double L, Ldcr;         // inductor
    parts::BJT q;           // Q1 / Q2, from the one parts list (src/parts.hpp)
    Taper taper;
};
inline constexpr double kC3Esr = 0.16 / (2 * M_PI * 120 * 4.7e-6);   // 45.2 ohm
inline Spec V846() { return {"Vox V846 (1967)", false, 470, 33e3, 82e3, 10e-9, 0.510, 15, parts::kBC109B, Taper::Linear}; }
inline Spec GCB95() { return {"Cry Baby GCB-95", true, 390, 33e3, 82e3, 10e-9, 0.650, 17.5, parts::kMPSA18, Taper::S}; }
inline Spec specFor(int model) { return model == 1 ? GCB95() : V846(); }

struct Circuit2 {                // one built pedal: the netlist plus handles on the parts the knobs and tests touch
    Circuit c; VSrc *in = nullptr; Res *potTop = nullptr, *potBot = nullptr; int outIdx = -1; Spec spec{};
    double wiper = -1;
    void part(Element *e) { c.parts.push_back(e); }
    void R(std::string a, std::string b, double v) { part(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { part(new Cap(c, a, b, v)); }
    void Q(std::string col, std::string base, std::string em, const parts::BJT &m) { part(parts::bjt(c, col, base, em, m)); }
    void setWiper(double w) {                                  // 100k track; 10 ohm ends (a real track never reaches 0)
        w = std::min(1.0 - 1e-4, std::max(1e-4, w));
        if (w == wiper) return;
        wiper = w; potTop->R = 100e3 * (1 - w); potBot->R = 100e3 * w; c.invalidate();
    }
    double vout() const { return c.x[outIdx]; }
    ~Circuit2() { for (auto *e : c.parts) delete e; }
};

// the guitar in front, part by part (the same parts and pot laws as src/guitar.hpp, which the plugin runs as a filter):
// the source is then the pickup's emf, and the wah's IN node is the guitar's jack
struct GuitarIn { double vol01 = 1, tone01 = 1; };

inline Circuit2 *build(const Spec &s, double wiper = 0.5, const GuitarIn *g = nullptr) {
    auto *p = new Circuit2; Circuit &c = p->c; p->spec = s;
    p->part(new VSrc(c, "V9", "0", 9.0));
    if (g) {
        const guitar::Parts &gp = guitar::kStrat;
        double f = std::clamp(guitar::audioTaper(g->vol01), 1e-4, 1 - 1e-4), rt = std::max(gp.tonePot * guitar::audioTaper(g->tone01), 10.0);
        p->in = new VSrc(c, "EMF", "0", 0.0); p->part(p->in);
        p->part(new Ind(c, "EMF", "PU", gp.L, gp.Rcoil)); p->C("PU", "0", gp.Cp);         // the coil and its capacitance
        p->R("PU", "TN", rt); p->C("TN", "0", gp.toneC);                                    // tone pot + cap
        p->R("PU", "IN", gp.volPot * (1 - f)); p->R("IN", "0", gp.volPot * f);              // volume pot, wiper = the jack
        p->C("IN", "0", gp.cable);                                                          // the cable
    } else { p->in = new VSrc(c, "IN", "0", 0.0); p->part(p->in); }
    std::string drive = "IN";
    if (s.buffer) {   // GCB-95 input buffer: Cin1 10n, Rin1 2M2 + Cin2 22p to ground, Rin2 1M8 from Q0's collector,
                      // Rin3 1k collector to +9, MPSA13 darlington (two NPN dies), Rin4 10k emitter to ground
        p->C("IN", "B0", 10e-9); p->R("B0", "0", 2.2e6); p->C("B0", "0", 22e-12);
        p->R("C0", "B0", 1.8e6); p->R("V9", "C0", 1e3);
        p->Q("C0", "B0", "M0", parts::kMPSA13);                 // MPSA13 = two dies (parts.hpp: one die, ~10,000 the pair)
        p->Q("C0", "M0", "E0", parts::kMPSA13);
        p->R("E0", "0", 10e3);
        drive = "E0";
    }
    // Q1 stage: R1 68k, C1 10n into the base; R2 1k5 from the base to the tank node X; R3 22k collector, R4 emitter
    p->R(drive, "N1", 68e3); p->C("N1", "B1", 10e-9);
    p->R("B1", "X", 1.5e3);
    p->R("V9", "C1", 22e3); p->Q("C1", "B1", "E1", s.q); p->R("E1", "0", s.R4);
    // the tank: L1 || R7 from X to the bias node Y; Y = R6 470k from the collector, R8 + C3 4.7u to ground
    p->part(new Ind(c, "X", "Y", s.L, s.Ldcr)); p->R("X", "Y", s.R7);
    // C3 is an aluminium electrolytic: its loss sits in series with the tank's return and is what tames the heel
    // peak (ideal parts give Q 14.5 / +21.8 dB at the heel; the pedals measure Q ~10 / +19.5 dB). ESR from the
    // Nichicon UVR datasheet's max tan d 0.16 at 120 Hz (25 V row): 0.16 / (2 pi 120 Hz 4.7 uF) = 45 ohm.
    p->R("C1", "Y", 470e3); p->R("Y", "0", s.R8); p->C("Y", "Y3", 4.7e-6); p->R("Y3", "0", kC3Esr);
    // output: C5 0.22u from the collector to the pot's top P (= the OUT jack), VR1 100k to ground, wiper W
    p->C("C1", "P", 0.22e-6);
    p->potTop = new Res(c, "P", "W", 50e3); p->potBot = new Res(c, "W", "0", 50e3); p->part(p->potTop); p->part(p->potBot);
    // Q2 follower: R5 470k bias from Q1's collector, C4 0.22u from the wiper, R9 1k collector, R10 10k emitter;
    // C2 from its emitter back to the tank node X closes the loop that makes C2 look bigger
    p->R("C1", "B2", 470e3); p->C("W", "B2", 0.22e-6);
    p->R("V9", "C2", 1e3); p->Q("C2", "B2", "E2", s.q); p->R("E2", "0", 10e3);
    p->C("E2", "X", s.C2);
    p->R("P", "0", 1e6);                                       // the next pedal / amp input
    c.finalize(); p->outIdx = c.node("P");
    p->setWiper(wiper);
    return p;
}

// DC operating point (power-up), then the run rate
inline void settle(Circuit &c, double dt) {
    c.be = true; c.dt = 1e-4; c.settle(3.0);
    c.be = false; c.dt = dt; c.settle(0.05);
}

}  // namespace wah
