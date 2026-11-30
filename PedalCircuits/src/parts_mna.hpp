// OFFLINE ONLY (test reference circuits): builds mna:: parts from the one parts list (parts.hpp), so a reference
// circuit never retypes a device's numbers. Never include this in a plugin's audio path (SUITE.md, "Circuits are
// guides"). Owner: the FrostSuite session.
//   mna::Diode *d = parts::diode(c, "a", "k", parts::k1N4148);
//   mna::BJT *q = parts::bjt(c, "c", "b", "e", parts::k2SC2240);
#pragma once
#include "mna.hpp"
#include "parts.hpp"
#include <string>

namespace parts {

// A diode with series resistance gets an internal node "<A>.<K>.rs" for it; pass a Circuit you add parts to.
inline mna::Diode *diode(mna::Circuit &c, const std::string &A, const std::string &K, const Diode &m) {
    if (m.Rs <= 0) return new mna::Diode(c, A, K, m.Is, m.n);
    std::string mid = A + "." + K + ".rs";
    c.parts.push_back(new mna::Res(c, A, mid, m.Rs));
    return new mna::Diode(c, mid, K, m.Is, m.n);
}
inline mna::Diode *zener(mna::Circuit &c, const std::string &A, const std::string &K, const Zener &m) {
    return new mna::Diode(c, A, K, m.Is, m.n, m.Vbr);
}
inline mna::BJT *bjt(mna::Circuit &c, const std::string &C, const std::string &B, const std::string &E, const BJT &m) {
    return new mna::BJT(c, C, B, E, m.Is, m.Bf, m.Br, m.pnp);
}
inline mna::JFET *jfet(mna::Circuit &c, const std::string &D, const std::string &G, const std::string &S, const JFET &m) {
    return new mna::JFET(c, D, G, S, m.Vto, m.beta, m.lambda);
}
inline mna::OpAmp *opamp(mna::Circuit &c, const std::string &p, const std::string &n, const std::string &o,
                         const std::string &id, const OpAmp &m, const std::string &ref = "0") {
    return new mna::OpAmp(c, p, n, o, id, m.A0, m.gbw, m.slew, m.outLo, m.outHi, m.rout, ref);
}

}  // namespace parts
