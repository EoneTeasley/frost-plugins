// The Shin-ei Uni-Vibe as a CIRCUIT -- every part at its schematic value on the circuit solver (src/mna.hpp).
// OFFLINE REFERENCE ONLY (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22):
// tools/univibetest.cpp checks THIS against the published voltages, notches and speeds, bakes the light engine's
// lamp-drive table from it (`univibetest bake`), and grades the plugin's light engine (src/univibe.hpp) against it.
// The plugin never includes this file. Sources, the part values both share, the lamp and the LDRs: src/univibe.hpp.
//   SIGNAL  the preamp, the four phase stages, the last-stage buffer and the output mixer with the CHORUS/VIBRATO
//           switch and the Volume pot, every resistor, capacitor and transistor at its schematic value;
//   SWEEP   the LFO (a phase-shift oscillator built round a darlington), the Intensity pot, the lamp driver and the
//           lamp, also part by part.
// Device numbers come from the suite's one parts list (src/parts.hpp): parts::k2SC539 (Q1; Bf 180, the middle of its
// 100-320 hFE), parts::k2SC828 (the rest; Bf 250, the middle of its 130-520 grades), parts::k1N4148 (D1/D2).
#pragma once
#include "univibe.hpp"
#include "mna.hpp"
#include "parts_mna.hpp"
#include <memory>

namespace univibe {
using namespace mna;


// A resistor whose value changes every sample or so (an LDR): stamped with the nonlinear parts so changing it does
// not rebuild the circuit's linear matrix.
struct VarRes : Element {
    int a, k; double R;
    VarRes(Circuit &c, std::string A_, std::string K, double r) : a(c.node(A_)), k(c.node(K)), R(r) {}
    bool nonlinear() const override { return true; }
    void stamp(Circuit &c) override { c.G(a, k, 1.0 / R); }
};

struct Lamp : Element {                              // between a and k; resistance = the filament's, T moves in accept()
    int a, k; const LampModel *m; double T; bool lag = true;
    Lamp(Circuit &c, std::string A_, std::string K, const LampModel *lm) : a(c.node(A_)), k(c.node(K)), m(lm), T(lm->T0) {}
    bool nonlinear() const override { return true; }
    void stamp(Circuit &c) override { c.G(a, k, 1.0 / m->R(T)); }
    double power(const Circuit &c) const { double v = c.v(a) - c.v(k); return v * v / m->R(T); }
    void accept(Circuit &c) override { T = m->step(T, power(c), c.dt, lag); }
};

// ---------------- the boards ----------------
struct Board {
    Circuit c;
    struct Pot { Res *a, *b; double total; };
    void add(Element *e) { c.parts.push_back(e); }
    void R(std::string a, std::string b, double v) { add(new Res(c, a, b, v)); }
    void C(std::string a, std::string b, double v) { add(new Cap(c, a, b, v)); }
    Pot pot(std::string a, std::string w, std::string b, double total, double fromA) {   // fromA: share of total a..w
        auto *ra = new Res(c, a, w, 1), *rb = new Res(c, w, b, 1); add(ra); add(rb);
        Pot p{ra, rb, total}; setPot(p, fromA); return p;
    }
    static void setPot(Pot &p, double fromA) {
        fromA = std::min(1.0, std::max(0.0, fromA));
        p.a->R = std::max(1.0, p.total * fromA); p.b->R = std::max(1.0, p.total * (1 - fromA));
    }
    ~Board() { for (auto *e : c.parts) delete e; }
};

// SIGNAL: preamp Q1-Q3, phase stages Q4/Q5, Q6/Q7, Q8/Q9, last stage Q10, output mixer.
struct Signal : Board {
    VSrc *in = nullptr; std::array<VarRes *, 4> ldr{}; Pot vol{}; Res *swChorus = nullptr, *swVibrato = nullptr; int outIdx = -1;
    explicit Signal(double vsupply = kVsig) {
        add(new VSrc(c, "V", "0", vsupply));
        in = new VSrc(c, "IN", "0", 0.0); add(in);
        // input: R1 22K from jack 1, R3 47K to ground (jack 2 and its R2 22K unplugged), C1 1u to Q1's base
        R("IN", "J", 22e3); R("J", "0", 47e3); C("J", "B1", 1e-6);
        // preamp (Keen's "discrete opamp"): R5 100K + C3 1u filter, R7 1.2M Q1 collector load, R4 1.2M Q2 emitter ->
        // Q1 base, R6 6.8K || C2 1u on Q2's emitter, R10 47K Q2 collector, C4 330p Q2 collector to ground, Q3 with
        // R11 4.7K collector and the split emitter R9 3.3K + R8 1.2K whose tap is Q1's emitter.
        R("V", "F", 100e3); C("F", "0", 1e-6); R("F", "C1", 1.2e6);
        add(parts::bjt(c, "C1", "B1", "S3", parts::k2SC539));
        add(parts::bjt(c, "C2", "C1", "E2", parts::k2SC828)); R("E2", "B1", 1.2e6); R("E2", "0", 6.8e3); C("E2", "0", 1e-6);
        R("V", "C2", 47e3); C("C2", "0", 330e-12);
        add(parts::bjt(c, "C3", "C2", "E3", parts::k2SC828)); R("V", "C3", 4.7e3); R("E3", "S3", 3.3e3); R("S3", "0", 1.2e3);
        // phase stages 1-3: Cp from the previous collector, 1u (C6/C8/C11) + LDR + 4.7K (R15/R16/R27) from the previous
        // emitter, 100K (R13/R19/R25) to the bias node 100K/47K (R14,R12 / R20,R21 / R26,R24) bootstrapped by 1u
        // (C7/C10/C13) from the stage's emitter; darlington follower into a phase splitter, 4.7K collector, 4.7K emitter.
        std::string col = "C3", em = "E3";
        for (int k = 0; k < 3; k++) {
            std::string s = std::to_string(k + 1), in_ = "In" + s, bias = "Bs" + s, l = "L" + s, m = "M" + s,
                        mid = "D" + s, cn = "Co" + s, en = "Eo" + s;
            C(col, in_, kCp[k]);
            C(em, l, 1e-6); ldr[k] = new VarRes(c, l, m, 1e6); add(ldr[k]); R(m, in_, 4.7e3);
            R(in_, bias, 100e3); R("V", bias, 100e3); R(bias, "0", 47e3); C(bias, en, 1e-6);
            add(parts::bjt(c, "V", in_, mid, parts::k2SC828)); add(parts::bjt(c, cn, mid, en, parts::k2SC828));
            R("V", cn, 4.7e3); R(en, "0", 4.7e3);
            col = cn; em = en;
        }
        // last stage Q10: C15 4n7 / C14 1u + LDR4 + 4.7K, R32 100K to R30 68K / R33 47K, C16 bootstrap, emitter R34 22K
        C(col, "In4", kCp[3]);
        C(em, "L4", 1e-6); ldr[3] = new VarRes(c, "L4", "M4", 1e6); add(ldr[3]); R("M4", "In4", 4.7e3);
        R("In4", "Bs4", 100e3); R("V", "Bs4", 68e3); R("Bs4", "0", 47e3); C("Bs4", "E10", 1e-6);
        add(parts::bjt(c, "V", "In4", "E10", parts::k2SC828)); R("E10", "0", 22e3);
        // output mixer: dry from Q3's emitter via C18 1u + R35 100K, wet from Q10 via C17 1u; R36 100K wet -> chorus
        // junction; R37 47K + R38 220K the vibrato divider; the switch's throw to the Volume pot (100K log), amp 1M.
        C("E3", "Dr", 1e-6); R("Dr", "N", 100e3);
        C("E10", "W", 1e-6); R("W", "N", 100e3); R("W", "Mv", 47e3); R("Mv", "0", 220e3);
        swChorus = new Res(c, "N", "SW", 1); add(swChorus); swVibrato = new Res(c, "Mv", "SW", 1e10); add(swVibrato);
        vol = pot("SW", "OUT", "0", 100e3, 0.5); R("OUT", "0", 1e6);
        c.finalize(); outIdx = c.node("OUT");
    }
    void setVolume(double v) { setPot(vol, 1 - taper(v)); c.invalidate(); }
    void setMode(bool vibrato) { swChorus->R = vibrato ? 1e10 : 1; swVibrato->R = vibrato ? 1 : 1e10; c.invalidate(); }
};

// SWEEP: LFO Q11/Q12, Intensity pot, lamp driver Q13, lamp.
struct Sweep : Board {
    Res *speedA = nullptr, *speedB = nullptr; Pot depth{}; Lamp *lamp = nullptr; ISrc *kick = nullptr; LampModel lm;
    explicit Sweep(double vsupply = kVlamp) {
        lm.init();
        add(new VSrc(c, "V", "0", vsupply));
        // bias: R39 3.3K / R41 4.7K, R40 2.2M to Q11's base; darlington Q11/Q12, R46 4.7K emitter load
        R("V", "Bb", 3.3e3); R("Bb", "0", 4.7e3); R("Bb", "B11", 2.2e6);
        add(parts::bjt(c, "V", "B11", "E11", parts::k2SC828)); add(parts::bjt(c, "V", "E11", "EO", parts::k2SC828)); R("EO", "0", 4.7e3);
        // phase-shift network: C19, C20, C21 1u in a stack from Q11's base to ground; D1/D2 1N4148 across C20; from
        // each inner node a leg back to the emitter: R44 / R45 220K, in parallel with R42 / R43 4.7K + the speed pot
        C("B11", "Na", 1e-6); C("Na", "Nb", 1e-6); C("Nb", "0", 1e-6);
        add(parts::diode(c, "Na", "Nb", parts::k1N4148)); add(parts::diode(c, "Nb", "Na", parts::k1N4148));
        R("Na", "EO", 220e3); R("Na", "Pa", 4.7e3); speedA = new Res(c, "Pa", "EO", 100e3); add(speedA);
        R("Nb", "EO", 220e3); R("Nb", "Pb", 4.7e3); speedB = new Res(c, "Pb", "EO", 100e3); add(speedB);
        kick = new ISrc(c, "Na"); add(kick);
        // C22 10u to the Intensity pot (50K lin, G top, F ground), wiper H, C23 10u, R49 4.7K to Q13's base;
        // R50 47K base to ground, R47 100K collector to base, 150 ohm emitter (the originals' fixed resistor)
        C("EO", "G", 10e-6); depth = pot("G", "H", "0", 50e3, 0.3); C("H", "Hb", 10e-6); R("Hb", "BD", 4.7e3);
        R("BD", "0", 47e3); R("CD", "BD", 100e3);
        add(parts::bjt(c, "CD", "BD", "ED", parts::k2SC828)); R("ED", "0", 150);
        lamp = new Lamp(c, "V", "CD", &lm); add(lamp);
        c.finalize();
    }
    // the speed pedal: both gangs of a 100K log pot, mechanically reversed (toe = fastest = least resistance)
    void setSpeed(double s) { double r = std::max(1.0, 100e3 * taper(1 - s)); speedA->R = r; speedB->R = r; c.invalidate(); }
    void setIntensity(double x) { setPot(depth, 1 - x); c.invalidate(); }
    double lfo() const { return c.x[c.idx.at("EO")]; }
};

// ---------------- the circuit run as a pedal (offline: ~11 % of a core, which is why it does not ship) ----------------
class CircuitEngine {
public:
    // instrument switches for tests (not knobs): the lamp's thermal lag and the LDRs' fast-on / slow-off
    bool lampLag = true, ldrAsym = true;
    double voltsPerFS = 1.0;
    std::array<double, 4> sens{}, gScale{};
    CircuitEngine() { for (int i = 0; i < 4; i++) { sens[i] = kLdr[i].sens; gScale[i] = kLdr[i].gScale; } }

    void prepare(double sampleRate, int /*maxBlock*/) {                       // not real-time
        fs = sampleRate;
        sig = std::make_unique<Signal>(); swp = std::make_unique<Sweep>();
        D = std::max(1, (int)std::lround(fs / 8000.0)); dtS = D / fs; cnt = 0;
        swp->lamp->lag = lampLag;
        for (int i = 0; i < 4; i++) { ldr[i] = Ldr(); ldr[i].sens = sens[i]; ldr[i].gScale = gScale[i]; ldr[i].asym = ldrAsym; }
        applyKnobs(true);
        // power up the sweep and start the oscillator: settle the DC, a small kick, then run until it is steady
        Circuit &s = swp->c;
        s.be = true; s.dt = 1e-3; s.settle(5.0);
        s.be = false; s.dt = dtS;
        swp->kick->I = 20e-6; for (int i = 0; i < 16; i++) stepSweep(); swp->kick->I = 0;
        for (long i = 0, n = (long)(3.0 / dtS); i < n; i++) stepSweep();
        pushLdrs();
        // power up the signal path with the LDRs where the sweep has them
        Circuit &c = sig->c;
        c.be = true; c.dt = 1e-3; c.settle(10.0);
        c.be = false; c.dt = 1.0 / fs; c.settle(0.05);
    }
    void reset() {}                                                         // a real 'vibe keeps running: nothing to clear
    void set(int id, float value) { if (id >= 0 && id < 4) knob[id] = value; }
    void process(float *L, float *R, int n) {
        applyKnobs(false);
        Circuit &c = sig->c; const int o = sig->outIdx; const double inv = 1.0 / voltsPerFS;
        for (int i = 0; i < n; i++) {
            if (++cnt >= D) { cnt = 0; stepSweep(); if (!frozen) pushLdrs(); }
            double x = L[i];
            sig->in->Vv = std::isfinite(x) ? x * voltsPerFS : 0.0;
            c.step();
            double y = c.x[o] * inv;
            L[i] = std::isfinite(y) ? (float)y : 0.0f;
        }
        if (R && R != L) for (int i = 0; i < n; i++) R[i] = L[i];
    }
    int latency() const { return 0; }
    double tail() const { return 0.3; }                                      // 1 uF coupling caps into 100K..1M

    // readouts for the test tool
    Signal *signal() { return sig.get(); }
    Sweep *sweep() { return swp.get(); }
    const Ldr &ldrState(int i) const { return ldr[i]; }
    double lampT() const { return swp->lamp->T; }
    double lampI() const { return (swp->c.V("V") - swp->c.V("CD")) / swp->lm.R(swp->lamp->T); }   // through the filament
    double lfo() const { return swp->lfo(); }
    double light() const { return swp->lm.light(swp->lamp->T); }
    double sweepDt() const { return dtS; }
    void stepSweep() {
        swp->c.step();
        double li = swp->lm.light(swp->lamp->T);
        for (auto &l : ldr) l.step(li, dtS);
    }
    void pushLdrs() { for (int i = 0; i < 4; i++) sig->ldr[i]->R = ldr[i].R(); }
    void freezeLdrs(const std::array<double, 4> &ohms) { frozen = true; for (int i = 0; i < 4; i++) sig->ldr[i]->R = ohms[i]; }
    bool frozen = false;

private:
    void applyKnobs(bool force) {
        if (force || knob[kSpeed] != applied[kSpeed]) swp->setSpeed(knob[kSpeed] / 100.0);
        if (force || knob[kIntensity] != applied[kIntensity]) swp->setIntensity(knob[kIntensity] / 100.0);
        if (force || knob[kVolume] != applied[kVolume]) sig->setVolume(knob[kVolume] / 100.0);
        if (force || knob[kMode] != applied[kMode]) sig->setMode(knob[kMode] >= 0.5f);
        for (int i = 0; i < 4; i++) applied[i] = knob[i];
    }
    std::unique_ptr<Signal> sig; std::unique_ptr<Sweep> swp;
    std::array<Ldr, 4> ldr{};
    double fs = 48000, dtS = 1.0 / 8000; int D = 6, cnt = 0;
    float knob[4] = {kParams[0].def, kParams[1].def, kParams[2].def, kParams[3].def};
    float applied[4] = {-1, -1, -1, -1};
};

} // namespace univibe
