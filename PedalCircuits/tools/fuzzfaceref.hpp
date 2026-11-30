// TEST ONLY: the Fuzz Face solved part by part on the house circuit solver (src/mna.hpp), with the guitar's pickup coil
// as mna::Ind. This is the OFFLINE REFERENCE that tools/fuzzfacetest.cpp grades the plugin's light engine
// (src/fuzzface.hpp) against. Never include it from a plugin: no circuit is solved per sample in the audio path
// (FrostSuite/SUITE.md "Circuits are guides"). Values, devices and knob laws come from fuzzface.hpp / guitar.hpp, so
// the reference and the engine cannot drift apart on a part's value.
#pragma once
#include "fuzzface.hpp"
#include "mna.hpp"
#include <string>

namespace fuzzref {
using namespace fuzzface;

// One Fuzz Face with the guitar in front of it. Node names in NPN sense; the germanium (PNP) pedal runs on -9 V
// (positive ground) and every voltage is the mirror image.
struct FuzzFace {
    mna::Circuit c; mna::VSrc *in = nullptr; int outIdx = -1; int kind = Germanium; double s = -1;
    mna::BJT *q1 = nullptr, *q2 = nullptr; mna::ISrc *leak[4] = {};
    mna::Res *gTop = nullptr, *gBot = nullptr, *tone = nullptr, *fTop = nullptr, *fBot = nullptr, *vTop = nullptr, *vBot = nullptr, *r1 = nullptr;
    bool buffered = false;            // control: the input source drives IN directly (no pickup, no loading)
    Knobs k;
    void add(mna::Element *e) { c.parts.push_back(e); }
    mna::Res *R(std::string a, std::string b, double v) { auto *r = new mna::Res(c, a, b, v); add(r); return r; }
    void C(std::string a, std::string b, double v) { add(new mna::Cap(c, a, b, v)); }
    double vout() const { return c.x[outIdx]; }
    static void split(mna::Res *top, mna::Res *bot, double total, double fracBottom) {
        double f = std::clamp(fracBottom, 1e-4, 1 - 1e-4);
        top->R = total * (1 - f); bot->R = total * f;
    }
    void apply(const Knobs &n) {
        k = n; const guitar::Parts &g = guitar::kStrat;
        if (!buffered) {
            split(gTop, gBot, g.volPot, audioTaper(k.guitar));
            tone->R = std::max(g.tonePot * audioTaper(k.tone), 10.0);
        }
        split(fTop, fBot, kFuzzPot, k.fuzz);
        split(vTop, vBot, kVolPot, audioTaper(k.volume));
        r1->R = biasR1(k.bias);
        Pair p = devices(kind, k.tempC);
        auto dev = [&](mna::BJT *q, const Device &d, mna::ISrc *lc, mna::ISrc *lb) {
            q->Is = d.Is; q->Bf = d.Bf; q->Br = d.Br; q->vcrit = 0;
            lc->I = s * d.Icbo; lb->I = -s * d.Icbo;     // Icbo into the collector, out of the base (NPN sense)
        };
        dev(q1, p.q1, leak[0], leak[1]); dev(q2, p.q2, leak[2], leak[3]);
        c.invalidate();
    }
};

inline FuzzFace *build(int kind, const Knobs &kn = Knobs(), bool buffered = false, double r1Override = 0) {
    using namespace mna;
    const guitar::Parts &g = guitar::kStrat;
    auto *f = new FuzzFace; Circuit &c = f->c; f->kind = kind; f->buffered = buffered;
    Pair p = devices(kind, kn.tempC); f->s = p.pnp ? -1 : 1;
    f->add(new VSrc(c, "VS", "0", f->s * kSupply));
    if (buffered) {
        f->in = new VSrc(c, "IN", "0", 0.0); f->add(f->in);
    } else {   // emf -> coil (L + winding R) -> P; C across it; tone pot + cap; volume pot P - IN - ground; cable
        f->in = new VSrc(c, "EMF", "0", 0.0); f->add(f->in);
        f->add(new Ind(c, "EMF", "P", g.L, g.Rcoil));
        f->C("P", "0", g.Cp);
        f->tone = f->R("P", "tn", g.tonePot); f->C("tn", "0", g.toneC);
        f->gTop = f->R("P", "IN", 1); f->gBot = f->R("IN", "0", 1);
        f->C("IN", "0", g.cable);
    }
    f->C("IN", "B1", kCin);
    f->q1 = new BJT(c, "C1", "B1", "0", p.q1.Is, p.q1.Bf, p.q1.Br, p.pnp); f->add(f->q1);
    f->r1 = f->R("C1", "VS", biasR1(kn.bias));
    f->q2 = new BJT(c, "C2", "C1", "E2", p.q2.Is, p.q2.Bf, p.q2.Br, p.pnp); f->add(f->q2);
    f->R("E2", "B1", kRfb);
    f->fTop = f->R("E2", "W", 1); f->fBot = f->R("W", "0", 1); f->C("W", "0", kCfuzz);
    f->R("C2", "OJ", kRc2); f->R("OJ", "VS", p.rTop);
    f->C("OJ", "OC", kCout);
    f->vTop = f->R("OC", "VO", 1); f->vBot = f->R("VO", "0", 1);
    f->R("VO", "0", kLoad);
    const char *ln[4] = {"C1", "B1", "C2", "C1"};
    for (int i = 0; i < 4; i++) { f->leak[i] = new ISrc(c, ln[i]); f->add(f->leak[i]); }
    c.finalize(); f->outIdx = c.node("VO");
    f->apply(kn);
    if (r1Override > 0) { f->r1->R = r1Override; c.invalidate(); }
    return f;
}
inline void destroy(FuzzFace *f) { if (!f) return; for (auto *e : f->c.parts) delete e; delete f; }
inline void powerUp(FuzzFace *f, double dt) {      // battery in, let the caps charge, then run at dt
    mna::Circuit &c = f->c; c.be = true; c.dt = 1e-4; c.settle(1.5); c.dt = 1e-5; c.settle(0.05);
    c.be = false; c.dt = dt; c.settle(0.05);
}

// The guitar alone into a plain resistance, on the solver: the reference for guitar.hpp's closed form.
struct GuitarAlone { mna::Circuit c; mna::VSrc *in = nullptr; int out = -1; };
inline GuitarAlone *buildGuitar(double vol01, double tone01, double loadR) {
    using namespace mna; const guitar::Parts &g = guitar::kStrat;
    auto *q = new GuitarAlone; Circuit &c = q->c;
    auto add = [&](Element *e) { c.parts.push_back(e); };
    q->in = new VSrc(c, "EMF", "0", 0.0); add(q->in);
    add(new Ind(c, "EMF", "P", g.L, g.Rcoil)); add(new Cap(c, "P", "0", g.Cp));
    add(new Res(c, "P", "tn", std::max(g.tonePot * audioTaper(tone01), 10.0))); add(new Cap(c, "tn", "0", g.toneC));
    double f = std::clamp(audioTaper(vol01), 1e-4, 1 - 1e-4);
    add(new Res(c, "P", "IN", g.volPot * (1 - f))); add(new Res(c, "IN", "0", g.volPot * f));
    add(new Cap(c, "IN", "0", g.cable)); add(new Res(c, "IN", "0", loadR));
    c.finalize(); q->out = c.node("IN");
    return q;
}
inline void destroy(GuitarAlone *q) { for (auto *e : q->c.parts) delete e; delete q; }

}  // namespace fuzzref
