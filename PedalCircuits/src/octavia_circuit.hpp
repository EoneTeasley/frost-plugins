// THE OCTAVIA, PART BY PART: both real circuits (Tycobrahe and Roger Mayer) on the PedalCircuits solver (src/mna.hpp),
// every part at its schematic value. This is the OFFLINE REFERENCE (FrostSuite/SUITE.md, "Circuits are guides, not
// the engine", his ruling 2026-11-22): tools/octaviatest.cpp checks THIS against hand math and grades the light
// engine (src/octavia.hpp, the one the plugin runs) against it. Never included by the plugin.
// Sources, device models and what is left out: the header of src/octavia.hpp.
#pragma once
#include "octavia.hpp"
#include "mna.hpp"
#include "parts_mna.hpp"                             // parts::diode (test-only, as this file is)
#include <string>
#include <vector>

namespace octavia {
using namespace mna;

struct Octavia {
    Circuit c; VSrc *in = nullptr; int outIdx = -1; Voicing voicing = Tycobrahe;
    Res *boost = nullptr, *volTop = nullptr, *volBot = nullptr; double boostTotal = 0, volTotal = 0; bool volLog = true;
    std::vector<std::string> notes;
    void R(std::string a, std::string b, double v) { c.parts.push_back(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { c.parts.push_back(new Cap(c, a, b, v)); }
    Res *Rp(std::string a, std::string b, double v) { auto *r = new Res(c, a, b, v); c.parts.push_back(r); return r; }
    void add(Element *e) { c.parts.push_back(e); }
    void darlington(std::string C_, std::string B, std::string E, std::string id) {   // MPSA13
        add(parts::bjt(c, C_, B, id + "m", parts::kMPSA13)); add(parts::bjt(c, C_, id + "m", E, parts::kMPSA13));
    }
    void ge(std::string A, std::string K, std::string id) {                            // 1N34A with its series R
        (void)id; add(parts::diode(c, A, K, parts::k1N34A));                         // parts.hpp adds its 50 ohm
    }
    double vout() const { return c.x[outIdx]; }
    // knobs 0..1: boost (clockwise = more gain: less resistance in the emitter bypass), volume (clockwise = louder)
    void knobs(double b, double v) {
        b = std::clamp(b, 0.0, 1.0); v = std::clamp(v, 0.0, 1.0);
        if (voicing == Tycobrahe) boost->R = std::max(1.0, boostTotal * (1 - b));                    // 1kB linear
        else boost->R = mayerDriveOhms(b);                                                          // 10k reverse log, stopping at octavia::kMayerDriveMin (the engine's own)
        double frac = volLog ? audioTaper(v) : v;
        volBot->R = std::max(1.0, volTotal * frac); volTop->R = std::max(1.0, volTotal * (1 - frac));
        c.invalidate();
    }
};

// octaveOff: Fuzz Central's octave on/off mod, "a SPST ... that disconnects one of the diodes following the
// transformer" (the same cut works on the Mayer's D2). Not a knob; the test uses it as its control.

// Tycobrahe Octavia, positive ground as drawn: "VN" is the battery's negative terminal at -9 V
inline Octavia *buildTycobrahe(double b, double v, bool octaveOff = false) {
    auto *p = new Octavia; Circuit &c = p->c; p->voicing = Tycobrahe;
    p->add(new VSrc(c, "VN", "0", -9.0));
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // input: 0.1 uF, 150 pF and 680k base to ground, 820k to the 180k / 33 uF filtered supply
    p->C("IN", "B1", 0.1e-6); p->C("B1", "0", 150e-12); p->R("B1", "0", 680e3);
    p->R("B1", "m", 820e3); p->R("m", "VN", 180e3); p->C("m", "0", 33e-6);
    // Q1 MPSA18 (NPN): emitter -> 1k -> X; collector 220k to ground, 220 + 1 nF to ground, drives Q2's base
    p->add(parts::bjt(c, "C1", "B1", "E1", parts::kMPSA18));
    p->R("E1", "X", 1e3); p->R("C1", "0", 220e3); p->R("C1", "a7", 220); p->C("a7", "0", 1e-9);
    // Boost: 100 uF from X to the 1kB pot used as a rheostat to ground; 47k feedback from Q3's collector to X
    p->C("X", "BS", 100e-6); p->boost = p->Rp("BS", "0", 500); p->boostTotal = 1e3;
    p->R("X", "Y", 47e3);
    // Q2 2N6519 (PNP) emitter follower: collector to the rail, emitter 22k to ground
    p->add(parts::bjt(c, "VN", "C1", "E2", parts::k2N6519)); p->R("E2", "0", 22e3);
    // Q3 2N6519 (PNP): collector 1k2 to the rail, emitter 470 || 220 uF to ground
    p->add(parts::bjt(c, "Y", "E2", "E3", parts::k2N6519)); p->R("Y", "VN", 1.2e3);
    p->R("E3", "0", 470); p->C("E3", "0", 220e-6);
    // T1 42TM022: 33 uF from Q3's collector into the 1.5k primary (other end to ground), centre tap to ground
    p->C("Y", "T1", 33e-6);
    p->add(new Ind(c, "T1", "P", kXfmrLeak * kXfmrLm, kXfmrRp));      // leakage + primary winding resistance
    p->add(new Ind(c, "P", "0", kXfmrLm));                            // magnetising inductance
    p->add(Xfmr::turns(c, "P", "0", "SAi", "0", "0", "SBi", kXfmrNp, kXfmrNs));   // mna::Xfmr, centre tap at ground
    p->R("SAi", "SA", kXfmrRs / 2); p->R("SBi", "SB", kXfmrRs / 2);
    // D1 / D2 1N34A, anodes on the two ends, cathodes joined: the full-wave rectifier
    p->ge("SA", "OD", "d1"); if (!octaveOff) p->ge("SB", "OD", "d2");
    // Volume 500kA from the rectifier to ground, wiper to the jack; the next input's 1M load
    p->volTop = p->Rp("OD", "OUT", 250e3); p->volBot = p->Rp("OUT", "0", 250e3); p->volTotal = 500e3; p->volLog = true;
    p->R("OUT", "0", 1e6);
    c.finalize(); p->outIdx = c.node("OUT"); p->knobs(b, v);
    return p;
}

// Roger Mayer Octavia (Divos 2007 drawing), 9 V negative ground
inline Octavia *buildMayer(double b, double v, bool octaveOff = false) {
    auto *p = new Octavia; Circuit &c = p->c; p->voicing = Mayer;
    p->add(new VSrc(c, "V9", "0", 9.0));
    p->in = new VSrc(c, "IN", "0", 0.0); p->add(p->in);
    // R1 2M2 at the jack, C2 10n, C3 470p base to ground, R2 180k / C1 22u filtered supply, R3 820k, R4 680k
    p->R("IN", "0", 2.2e6); p->C("IN", "B1", 10e-9); p->C("B1", "0", 470e-12);
    p->R("V9", "m", 180e3); p->C("m", "0", 22e-6); p->R("m", "B1", 820e3); p->R("B1", "0", 680e3);
    // Q1 2N3906 (PNP): emitter R5 220 -> X; collector R6 100k to ground, R7 220 + C4 1n to ground
    p->add(parts::bjt(c, "C1", "B1", "E1", parts::k2N3906));
    p->R("E1", "X", 220); p->R("C1", "0", 100e3); p->R("C1", "a7", 220); p->C("a7", "0", 1e-9);
    // Drive: C5 22u from X to P1 10k reverse-log as a rheostat to ground; R8 47k X -> Y
    p->C("X", "DR", 22e-6); p->boost = p->Rp("DR", "0", 5e3); p->boostTotal = 10e3;
    p->R("X", "Y", 47e3);
    // Q2 MPSA13: collector Y (R9 39k to V+), emitter R10 39k || C7 100n to ground
    p->darlington("Y", "C1", "E2", "q2"); p->R("V9", "Y", 39e3); p->R("E2", "0", 39e3); p->C("E2", "0", 100e-9);
    // C6 10n into the phase splitter Q3 MPSA13: R11 470k / R12 330k bias, R13 10k collector, R14 10k emitter
    p->C("Y", "B3", 10e-9); p->R("V9", "B3", 470e3); p->R("B3", "0", 330e3);
    p->darlington("C3", "B3", "E3", "q3"); p->R("V9", "C3", 10e3); p->R("E3", "0", 10e3);
    // the rectifier: C8 22u || R15 2M2 from the collector, C9 22u || R16 820k from the emitter, D1 / D2 1N4148
    p->C("C3", "P", 22e-6); p->R("C3", "P", 2.2e6); p->add(parts::diode(c, "P", "Q", parts::k1N4148));
    p->C("E3", "P2", 22e-6); p->R("E3", "P2", 820e3); if (!octaveOff) p->add(parts::diode(c, "P2", "Q", parts::k1N4148));
    p->R("Q", "0", 100e3);
    // C10 10n into P2 1M log volume, wiper C11 10n into the Q4 follower (R18 / R19 2M2), R20 10k, C12 100n, R21 150k
    p->C("Q", "W", 10e-9);
    p->volTop = p->Rp("W", "LW", 500e3); p->volBot = p->Rp("LW", "0", 500e3); p->volTotal = 1e6; p->volLog = true;
    p->C("LW", "B4", 10e-9); p->R("V9", "B4", 2.2e6); p->R("B4", "0", 2.2e6);
    p->darlington("V9", "B4", "E4", "q4"); p->R("E4", "0", 10e3);
    p->C("E4", "OUT", 100e-9); p->R("OUT", "0", 150e3);
    p->R("OUT", "0", 1e6);                                          // the next input's load
    c.finalize(); p->outIdx = c.node("OUT"); p->knobs(b, v);
    return p;
}

inline Octavia *build(Voicing v, double boost, double volume, bool octaveOff = false) {
    return v == Mayer ? buildMayer(boost, volume, octaveOff) : buildTycobrahe(boost, volume, octaveOff);
}
inline void destroy(Octavia *p) { if (!p) return; for (auto *e : p->c.parts) delete e; delete p; }

// Power-up: some time constants are long (the Mayer's 22 uF through 2M2 that biases its rectifier: 48 s; the 33 uF
// supply filter on ~160k: 5 s), so the DC point is found with backward-Euler steps far longer than any of them first
// (caps open, inductors shorts), then shorter ones, then the real step.
inline void powerUp(Circuit &c, double fineDt) {
    c.be = true; c.dt = 2.0; c.settle(400.0);
    c.dt = 0.05; c.settle(5.0);
    c.dt = 1e-3; c.settle(0.5);
    c.dt = 2e-5; c.settle(0.2);
    c.be = false; c.dt = fineDt; c.settle(0.05);
}

// The whole state a circuit carries between steps, so reset() can put it back to its powered-up rest point without
// allocating or re-settling on the audio thread.
struct Snapshot {
    std::vector<double> x, xprev, xprev2, caps, inds; double dtPrev = 0;
    std::vector<Cap *> cp; std::vector<Ind *> ip;
    void bind(Circuit &c) { for (auto *e : c.parts) { if (auto *k = dynamic_cast<Cap *>(e)) cp.push_back(k); if (auto *l = dynamic_cast<Ind *>(e)) ip.push_back(l); } }
    void save(const Circuit &c) {
        x = c.x; xprev = c.xprev; xprev2 = c.xprev2; dtPrev = c.dtPrev;
        caps.resize(cp.size()); for (size_t i = 0; i < cp.size(); i++) caps[i] = cp[i]->ihist;
        inds.resize(2 * ip.size()); for (size_t i = 0; i < ip.size(); i++) { inds[2 * i] = ip[i]->iprev; inds[2 * i + 1] = ip[i]->vprev; }
    }
    void load(Circuit &c) const {
        std::copy(x.begin(), x.end(), c.x.begin()); std::copy(xprev.begin(), xprev.end(), c.xprev.begin());
        if (c.xprev2.size() == xprev2.size()) std::copy(xprev2.begin(), xprev2.end(), c.xprev2.begin());
        c.dtPrev = dtPrev;
        for (size_t i = 0; i < cp.size(); i++) cp[i]->ihist = caps[i];
        for (size_t i = 0; i < ip.size(); i++) { ip[i]->iprev = inds[2 * i]; ip[i]->vprev = inds[2 * i + 1]; }
    }
};

// The reference engine (the plugin's path before the ruling, kept for the test): both circuits are built and powered up in prepare(); VOICING picks which one runs. Each runs
// at about kCircuitRate (an integer multiple of the host rate) through the same Kaiser polyphase up/down filters as
// the DS-1 (audio::lowpass), Newton to kNewtonTol (scaled: 1 uV/uA floor + 10 ppm at 1e-6; the test shows the output
// moves under -90 dB between the two). Guitar volts in: 1.0 at 0 dBFS; out: 1 V = 0 dBFS.
inline constexpr double kCircuitRate = 88200.0, kNewtonTol = 1e-4;
class RefEngine {
public:
    double voltsPerFS = 1.0, fsPerVolt = 1.0;
    bool octaveOffMod = false;                          // the test's control (set before prepare); never a knob
    double circuitRate = kCircuitRate, newtonTol = kNewtonTol;   // the test compares other rates (set before prepare)
    ~RefEngine() { for (auto *p : ckt) destroy(p); }
    void prepare(double sampleRate, int) {
        for (auto *&p : ckt) { destroy(p); p = nullptr; }
        fs = sampleRate; R = std::max(1, (int)std::lround(circuitRate / fs));
        os.prepare(R, 64);                                // the suite's one streaming oversampler (audio.hpp)
        for (int v = 0; v < kVoicings; v++) {
            ckt[v] = build((Voicing)v, boostK, volK, octaveOffMod);
            powerUp(ckt[v]->c, 1.0 / (fs * R));
            ckt[v]->c.tol = newtonTol;
            snap[v] = Snapshot(); snap[v].bind(ckt[v]->c); snap[v].save(ckt[v]->c);
        }
        applied[0] = applied[1] = -1;
        hpA = std::exp(-2 * M_PI * kAmpInputHz / fs);
        reset();
    }
    void reset() {
        for (int v = 0; v < kVoicings; v++) if (ckt[v]) snap[v].load(ckt[v]->c);
        os.reset();
        hpX = hpY = 0; hpPrimed = false;
    }
    void set(int id, float v) {
        switch (id) {
            case kBoost: boostK = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kVolume: volK = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kVoicing: {
                int m = std::clamp((int)std::lround(v), 0, kVoicings - 1);
                if (m != voicing) { voicing = m; if (ckt[m]) snap[m].load(ckt[m]->c); hpPrimed = false; applied[0] = -1; }
                break;
            }
        }
    }
    void process(float *Lb, float *Rb, int n) {
        Octavia *p = ckt[voicing];
        if (!p) { for (int i = 0; i < n; i++) Rb[i] = Lb[i]; return; }
        if (boostK != applied[0] || volK != applied[1]) { p->knobs(boostK, volK); applied[0] = boostK; applied[1] = volK; }
        for (int i = 0; i < n; i++) {
            double y = os.process(Lb[i] * voltsPerFS, [&](double u) { p->in->Vv = u; p->c.step(); return p->vout(); });
            if (!hpPrimed) { hpX = y; hpY = 0; hpPrimed = true; }      // start the amp's coupling cap charged
            double o = y - hpX + hpA * hpY; hpX = y; hpY = o;
            if (!std::isfinite(o)) { o = 0; hpX = hpY = 0; }
            Lb[i] = (float)(o * fsPerVolt);
            if (Rb != Lb) Rb[i] = Lb[i];
        }
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.1; }
    // test access
    Octavia *circuit(int v) { return ckt[v]; }
    int oversample() const { return R; }

private:
    Octavia *ckt[kVoicings] = {nullptr, nullptr}; Snapshot snap[kVoicings];
    double fs = 44100; int R = 4; audio::StreamOversampler os;
    double boostK = kParams[kBoost].def / 100.0, volK = kParams[kVolume].def / 100.0; int voicing = (int)kParams[kVoicing].def;
    double applied[2] = {-1, -1};
    double hpA = 0.999, hpX = 0, hpY = 0; bool hpPrimed = false;
};

} // namespace octavia
