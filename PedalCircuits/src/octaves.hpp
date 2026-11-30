// The fuzz section's circuit, and the five octave-section voices' names and level taper.
//  Fuzz    : the Blue Box with its octave side taken out, i.e. the Blue Box at Blend 0 (fuzz only), every value as in
//            circuits.hpp; its Output pot is the section's level.
//  Octaves : since 2026-11-18 DIGITAL and polyphonic (src/octaver.hpp), his pick after the circuit version (a Blue Box
//            flip-flop divider for -1/-2, diode rectifiers for +1/+2) measured on his take as following the note 0-38%
//            of the time ("the octave part is just messed up really bad and does not work"). Those circuits are gone;
//            the last copy is in the 2026-11-18 scratch backup, not here (one octave section, never two).
#pragma once
#include "circuits.hpp"

namespace pedals {

// true = solve Z1B as the full op-amp (the reference the comparator was checked against)
inline bool gFullSchmitt = false;

// audioTaper (each octave voice's slider) is in bbp90_knobs.hpp, shared with the light engine

enum Voice { kDryV = 0, kSub1V, kSub2V, kUp1V, kUp2V, kVoices };
static const char *kVoiceName[kVoices] = {"dry", "sub1", "sub2", "up1", "up2"};

// the Blue Box with its octave side removed = the Blue Box at Blend 0 (the 25k blend pot's wiper grounds N13 and
// leaves 25k from N17 to ground); every other value as circuits.hpp
inline Pedal *BlueBoxFuzz(double output = 0.7) {
    auto *p = blueBoxFront(gFullSchmitt); Circuit &c = p->c;   // circuits.hpp: the front end through Q1
    p->R("N9", "B2", 1e6); p->add(parts::bjt(c, "N15", "B2", "0", parts::kMPS2222));
    p->C("N5", "ND", 47e-6); p->add(parts::diode(c, "0", "ND", parts::k1N914)); p->add(parts::diode(c, "ND", "N11", parts::k1N914));
    p->C("N11", "0", 47e-6); p->R("N11", "0", 56e3); p->R("N11", "N15", 56e3);
    p->R("N15", "N16", 56e3); p->R("N15", "N17", 56e3);
    p->R("N16", "0", 56e3); p->R("N16", "N17", 56e3);         // N13 is ground at Blend 0
    p->R("N17", "0", 25e3);
    p->C("N16", "N18", 0.05e-6);
    p->pot("N18", "OUT", "0", 50e3, 1 - output, "output");
    p->C("OUT", "0", 0.01e-6);
    p->R("OUT", "0", 1e6);
    p->out = "OUT";
    c.finalize(); p->outIdx = c.node("OUT");
    return p;
}
inline void setBlueBoxFuzz(Pedal *p, double output) { p->knob("output", 1 - output); }

} // namespace pedals
