// The two real circuits, every part with its schematic value.
//  Blue Box : CJLectronics archive schematic of the MXR Blue Box (M103), schematics/bb-cj-archive.jpg
//  Phase 90 : General Guitar Gadgets "script" Phase 90 replica, schematics/p90-ggg-sc.png
#pragma once
#include "mna.hpp"
#include "bbp90_knobs.hpp"
#include "parts_mna.hpp"

namespace pedals {
using namespace mna;

// device models: the suite's one parts list (src/parts.hpp), built as mna:: parts by parts_mna.hpp (parts::opamp,
// parts::bjt, parts::diode, parts::zener, parts::jfet); only the RC4558-as-comparator form is this file's own
inline Comparator *RC4558comp(Circuit &c, std::string p, std::string n, std::string o) {    // RC4558 as a comparator
    return new Comparator(c, p, n, o, parts::kRC4558.outLo, parts::kRC4558.outHi, parts::kRC4558.slew, parts::kRC4558.rout);
}

struct Pedal {
    Circuit c; VSrc *in = nullptr; std::string out;
    std::vector<Element *> &P() { return c.parts; }
    void R(std::string a, std::string b, double v) { c.parts.push_back(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { c.parts.push_back(new Cap(c, a, b, v)); }
    void add(Element *e) { c.parts.push_back(e); }
    struct Pot { Res *a, *b; double total; };
    std::map<std::string, Pot> pots; Res *rheo = nullptr; int outIdx = -1;
    void pot(std::string a, std::string w, std::string b, double total, double pos, std::string name = "") {  // pos 0..1 from a to b
        auto *ra = new Res(c, a, w, 1), *rb = new Res(c, w, b, 1); add(ra); add(rb);
        Pot p{ra, rb, total}; setPot(p, pos); if (!name.empty()) pots[name] = p;
    }
    static void setPot(Pot &p, double pos) { pos = std::min(0.999, std::max(0.001, pos)); p.a->R = p.total * pos; p.b->R = p.total * (1 - pos); }
    void knob(const std::string &name, double pos) { setPot(pots.at(name), pos); c.invalidate(); }   // a knob turned
    double vout() const { return c.x[outIdx]; }
};

// ---------------- MXR Blue Box ----------------
// the Blue Box's front end, shared by BlueBox() and the fuzz section (octaves.hpp BlueBoxFuzz): supply, bias, input
// network, Z1A, the coupling into Z1B, Z1B (the full op-amp, or the comparator form) and the Q1 squarer
inline Pedal *blueBoxFront(bool fullSchmitt) {
    auto *p = new Pedal; Circuit &c = p->c;
    p->add(new VSrc(c, "V9", "0", 9.0));
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // bias: 56k / 56k divider, 10 uF
    p->R("V9", "VB", 56e3); p->R("VB", "0", 56e3); p->C("VB", "0", 10e-6);
    // input network
    p->C("IN", "Na", 0.01e-6); p->R("Na", "N1", 150e3); p->R("N1", "VB", 1e6); p->C("N1", "VB", 0.001e-6);
    // Z1A: gain 1 + 470k / 1k, 330 pF across the 470k, 1k + 10 uF to VB
    p->add(parts::opamp(c, "N1", "N4", "N5", "Z1A", parts::kRC4558));
    p->R("N4", "N5", 470e3); p->C("N4", "N5", 330e-12); p->R("N4", "Nb", 1e3); p->C("Nb", "VB", 10e-6);
    // into Z1B: 0.05 uF, 56k to VB
    p->C("N5", "N6", 0.05e-6); p->R("N6", "VB", 56e3);
    // Z1B Schmitt trigger: 10k to VB, 1M positive feedback
    if (fullSchmitt) p->add(parts::opamp(c, "N7", "N6", "N7o", "Z1B", parts::kRC4558));
    else p->add(RC4558comp(c, "N7", "N6", "N7o"));            // the comparator form (see mna.hpp Comparator)
    p->R("N7", "VB", 10e3); p->R("N7o", "N7", 1e6);
    // Q1 squarer: 56k / 10k base divider, 10k collector load
    p->R("N7o", "N8", 56e3); p->R("N8", "0", 10e3); p->add(parts::bjt(c, "N9", "N8", "0", parts::kMPS2222)); p->R("N9", "V9", 10e3);
    return p;
}

// knobs: blend 0..1 (0 = fuzz side only: the 25k pot grounds the octave side; 1 = most two-octaves-down; measured
// on his take by tools/analyze.py), output 0..1
inline Pedal *BlueBox(double blend = 0.5, double output = 0.7) {
    auto *p = blueBoxFront(true); Circuit &c = p->c;
    // CD4013: two divide-by-two flip-flops (D tied to /Q), FF-A clocked by Q1, FF-B by FF-A's Q
    p->add(new DFF(c, "N9", "QAn", "QA", "QAn", 9.0, 500));
    p->add(new DFF(c, "QA", "QBn", "QB", "QBn", 9.0, 500));
    // Q2: the fuzz square (from Q1 collector), Q3: the two-octaves-down square (from FF-B)
    p->R("N9", "B2", 1e6); p->add(parts::bjt(c, "N15", "B2", "0", parts::kMPS2222));
    p->R("QB", "B3", 1e6); p->add(parts::bjt(c, "N10", "B3", "0", parts::kMPS2222));
    // envelope charge pump: 47 uF tantalum, two 1N914, 47 uF reservoir, 56k loads
    p->C("N5", "ND", 47e-6); p->add(parts::diode(c, "0", "ND", parts::k1N914)); p->add(parts::diode(c, "ND", "N11", parts::k1N914));
    p->C("N11", "0", 47e-6); p->R("N11", "0", 56e3); p->R("N11", "N10", 56e3); p->R("N11", "N15", 56e3);
    // output mixing network
    p->R("N10", "N13", 56e3);
    p->R("N15", "N16", 56e3); p->R("N15", "N17", 56e3);
    p->R("N16", "N13", 56e3); p->R("N16", "N17", 56e3);
    p->pot("N13", "0", "N17", 25e3, blend, "blend");         // Blend 25k, wiper grounded
    p->C("N16", "N18", 0.05e-6);
    p->pot("N18", "OUT", "0", 50e3, 1 - output, "output");   // Output 50k, wiper = out (knob up = less to ground side)
    p->C("OUT", "0", 0.01e-6);
    p->R("OUT", "0", 1e6);                                   // the next input (amp / pedal) load
    p->out = "OUT";
    c.finalize(); p->outIdx = c.node("OUT");
    return p;
}
inline void setBlueBox(Pedal *p, double blend, double output) { p->knob("blend", blend); p->knob("output", 1 - output); }

// ---------------- MXR Phase 90 (script) ----------------
// speed 0..1 (knob), the 500k reverse-log rheostat; bias = the 250k trimmer's wiper position 0..1 from VZ
// revLog (the speed rheostat) and autoBias (the 250k trimmer) are in bbp90_knobs.hpp, shared with the light engine
inline Pedal *Phase90(double speed = 0.4, double bias = -1) {
    if (bias < 0) bias = autoBias();
    auto *p = new Pedal; Circuit &c = p->c;
    p->add(new VSrc(c, "V9", "0", 9.0));
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // reference: R16 10k, D2 5.1 V zener, C6 10 uF
    p->R("V9", "VZ", 10e3); p->add(parts::zener(c, "0", "VZ", parts::kZener5V1)); p->C("VZ", "0", 10e-6);
    // input buffer IC1
    p->R("IN", "Ia", 10e3); p->C("Ia", "P1", 10e-9); p->R("P1", "VZ", 470e3);
    p->add(parts::opamp(c, "P1", "A0", "A0", "IC1", parts::kLM741));
    // four all-pass stages IC2..IC5: 10k / 10k, 47 nF, 22k || 2N5952 to VZ
    std::string prev = "A0";
    for (int k = 2; k <= 5; k++) {
        std::string n = "N" + std::to_string(k), pp = "P" + std::to_string(k), o = "O" + std::to_string(k);
        p->R(prev, n, 10e3); p->R(n, o, 10e3); p->C(prev, pp, 47e-9); p->R(pp, "VZ", 22e3);
        p->add(parts::jfet(c, pp, "GR", "VZ", parts::k2N5952));
        p->add(parts::opamp(c, pp, n, o, "IC" + std::to_string(k), parts::kLM741));
        prev = o;
    }
    // gate rail: R17 1M from the 250k bias trimmer, R18 3.9M from the LFO, C10 47 nF to the source rail
    p->pot("VZ", "TW", "0", 250e3, bias, "bias");          // b = fraction of the 250k from VZ to the wiper
    p->R("TW", "GR", 1e6); p->R("X", "GR", 3.9e6); p->C("VZ", "GR", 47e-9);
    // LFO IC6
    p->C("X", "0", 15e-6); p->R("X", "N6", 150e3); p->C("N6", "J", 10e-9); p->R("J", "O6", 4.7e3);
    p->rheo = new Res(c, "X", "J", 500e3 * std::max(0.002, revLog(speed)));   // speed rheostat
    p->add(p->rheo);
    p->R("O6", "P6", 470e3); p->R("P6", "VZ", 150e3);
    p->add(parts::opamp(c, "P6", "N6", "O6", "IC6", parts::kLM741));
    // output mixer Q5: wet (IC5) and dry (A0) summed at the base through 150k each, 150k collector feedback
    p->add(parts::bjt(c, "C5", "B5", "VZ", parts::k2N4125));
    p->R("O5", "B5", 150e3); p->R("A0", "B5", 150e3); p->R("C5", "B5", 150e3); p->R("C5", "0", 56e3);
    p->C("C5", "M", 47e-9); p->R("M", "0", 150e3); p->R("M", "OUT", 10e3);
    p->R("OUT", "0", 1e6);
    p->out = "OUT";
    c.finalize(); p->outIdx = c.node("OUT");
    return p;
}
inline void setPhase90(Pedal *p, double speed) { p->rheo->R = 500e3 * std::max(0.002, revLog(speed)); p->c.invalidate(); }

} // namespace pedals
