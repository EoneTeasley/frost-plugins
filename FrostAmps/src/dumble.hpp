#pragma once
// FROST: Dumble Steel String Singer #002 head (namespace dumble). Pedal shape: ../../FrostSuite/kit/pedal.hpp.
//
// Built FROM the documented circuit of serial #002 (schematics/dumble-sss-002/: Colgan & The Amp Garage's LTspice
// drawing of the traced amp), used as a guide per his rule of 2026-11-22: real part values and tube curves, but no
// circuit solved per sample, so many can run at once. It is NOT Stevie Ray Vaughan's own SSS (150 W, 4 x 6550): that
// circuit has never been published. #002 is the 100 W, 4 x 6L6 one.
//
// Signal path (part names from the drawing):
//   in (1 V per 1.0) -> 34k grid stoppers + Miller -> V1A 5751 (100k, 1.5k||5u + 100R) -> tone stack (TREBLE 250k
//   + 360p, BASS 250k + 0.1u + 1.8k, MIDDLE 100k + 0.047u, 100k slope; GUITAR/MIC, BRIGHT 250p, DEEP) -> VOLUME 1M
//   -> 68k -> V1B 5751 -> HIGH / LOW filters (0.01u, 300 mH, 7-way caps and resistor ladder) -> V2A 7025 (100k,
//   1k||1u) -> 7025 cathode follower -> 220k/220k mix -> 1M -> phase inverter 7025 long-tail -> 7025 cathode-follower
//   drivers -> 4 x 6L6GC push-pull -> output transformer, 2.7k/270R negative feedback -> speaker volts.
//   Local loops of the drawing kept: V1B plate -> 100k + 0.1u -> V1A cathode; follower -> 470k + 0.22u -> V1B cathode.
// Output: the 8-ohm speaker-terminal voltage / 40, so 0 dBFS peak = 40 V = 100 W of sine into 8 ohms.
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../PedalCircuits/src/audio.hpp"   // audio::lowpass designs the oversampling filter (never copied)
#include "tubes_dumble.hpp"
#include <cmath>
#include <iterator>
#include <vector>

namespace dumble {

inline const char *const kFilterPos[] = {"1", "2", "3", "4", "5", "6", "7"};
inline const char *const kInputs[] = {"Guitar", "Mic"};

inline constexpr frost::Param kParams[] = {
    {"Volume", 0, 10, 5, frost::Unit::Generic},
    {"Treble", 0, 10, 5, frost::Unit::Generic},
    {"Middle", 0, 10, 5, frost::Unit::Generic},
    {"Bass", 0, 10, 5, frost::Unit::Generic},
    {"Bright", 0, 1, 0, frost::Unit::Switch},
    {"Deep", 0, 1, 0, frost::Unit::Switch},
    {"Input", 0, 1, 0, frost::Unit::Indexed, kInputs},
    {"High filter", 0, 6, 0, frost::Unit::Indexed, kFilterPos},
    {"Low filter", 0, 6, 0, frost::Unit::Indexed, kFilterPos},
};
enum { pVolume, pTreble, pMiddle, pBass, pBright, pDeep, pInput, pHigh, pLow, pCount };

inline constexpr frost::PedalInfo kInfo = {
    "Dumble SSS #002", "DmSS", "DumbleSSS", kParams, std::size(kParams), frost::Io::MonoIn};

inline constexpr double kVoltsPerFS = 1.0;    // input: 1.0 = 1 V at the guitar jack
inline constexpr double kSpeakerFS = 40.0;    // output: 40 V at the 8-ohm tap = 0 dBFS

// ------------------------------------------------------------------ the parts that never change (computed once)
struct Amp {
    // supplies (V), solved from the stage currents (drawing: 440 V source, 10R, 4H/100R choke, 1.8k, 4.7k, 1k)
    double ht1 = 0, ht2 = 0, ht3 = 0, ht4 = 0, hta = 0;
    parts::Stage v1a, v1b, v2a, rev20, rev28, rev39;
    double cfGainDrv = 0.99, vbias = 0, idleMa = 35;
    // phase inverter + drivers + power tubes + NFB, as one static curve: PI grid volts -> speaker volts
    double raa = kRaa, nTurns = 0, beta = 270.0 / (2700.0 + 270.0);
    parts::Curve openLoop, closedLoop;
    double piRa1 = 108.75e3, piRa2 = 116.25e3;   // 100k + the 25k balance pot at 0.65 (drawing U11)
    double piVp0[2] = {0, 0};

    static constexpr double kRaa = 4120;   // plate-to-plate load: fitted so the head makes the documented 100 W at 5% THD
                                           // (the drawing's generic 5k transformer gives 82 W; the fit also stands in for sag
                                           // and OT losses, which are not modelled). The drawing's 5k OT is the simulator's
                                           // generic model, not #002's part; tools/dumbletest.cpp "power" prints the scan.
    static const Amp &get() { static Amp a; return a; }

    Amp() { solveSupplies(); buildPowerAmp(); }

    void solveSupplies() {
        using parts::k5751; using parts::k7025;
        ht1 = 438; ht2 = 436; ht3 = 430; ht4 = 420; hta = 418;
        for (int it = 0; it < 30; it++) {
            v1a = {k5751, hta, 100e3, 1600}; v1a.solveDC();
            v1b = {k5751, hta, 100e3, 1600}; v1b.solveDC();
            v2a = {k7025, ht4, 100e3, 1000}; v2a.solveDC();
            rev20 = {k7025, ht4, 100e3, 1600}; rev20.solveDC();
            rev28 = {k7025, ht4, 100e3, 1600}; rev28.solveDC();
            rev39 = {k7025, ht4, 100e3, 1000}; rev39.solveDC();
            double iCF38 = (v2a.vp - 1.5) / 100e3, iCF40 = (rev39.vp - 1.5) / 100e3;
            double iA = v1a.ip + v1b.ip;
            double i4 = v2a.ip + rev20.ip + rev28.ip + rev39.ip + iCF38 + iCF40 + iA;
            double iPI = piCurrent();
            double i3 = iPI + i4;
            double iScreens = 4 * 0.0025, iDrv = 2 * 0.00134, iRevDrv = 0.004;
            double iPlates = 4 * idleMa * 1e-3;
            ht1 = 440 - 10 * (iPlates + iScreens + iDrv + iRevDrv + i3);
            ht2 = ht1 - 100 * (iScreens + iDrv + iRevDrv + i3);
            ht3 = ht2 - 1800 * i3;
            ht4 = ht3 - 4700 * i4;
            hta = ht4 - 1000 * iA;
        }
        // the 7025 driver follower (plate on HT2, cathode 220k to the bias supply, ~1.3 mA): its voltage gain
        double gm, rp;
        {
            double vpk = ht2 + 45, vgk = parts::rootInc([&](double v) { return parts::triodeIp(parts::k7025, vpk, v) - 0.00134; }, -10, 2);
            double h = 1e-3;
            gm = (parts::triodeIp(parts::k7025, vpk, vgk + h) - parts::triodeIp(parts::k7025, vpk, vgk - h)) / (2 * h);
            rp = 2 * h / (parts::triodeIp(parts::k7025, vpk + h, vgk) - parts::triodeIp(parts::k7025, vpk - h, vgk));
            double mu = gm * rp, rk = 220e3;
            cfGainDrv = mu * rk / (rp + (mu + 1) * rk);
        }
        // power-tube grid bias for the idle current (the drawing's BIAS trim has no stated current)
        vbias = parts::rootInc([&](double v) { return parts::pentodeIp(parts::k6L6GC, ht1, ht2, v) - idleMa * 1e-3; }, -120, 0);
    }

    // phase inverter: long-tail pair, 820R shared cathode, 18k + 270R tail, grids referenced to the 820R/18k joint
    void piSolve(double e, double &vp1, double &vp2, double &itot) const {
        auto ipOf = [&](double ra, double vk, double vgk, double &vp) {
            auto f = [&](double i) { return i - parts::triodeIp(parts::k7025, ht3 - i * ra - vk, vgk); };
            double i = parts::rootInc(f, 0, ht3 / ra); vp = ht3 - i * ra; return i;
        };
        auto res = [&](double it) {
            double v18 = 18270 * it, vk = v18 + 820 * it, a, b;
            return it - (ipOf(piRa1, vk, v18 + e / 2 - vk, a) + ipOf(piRa2, vk, v18 - e / 2 - vk, b));
        };
        itot = parts::rootInc(res, 0, 0.02);
        double v18 = 18270 * itot, vk = v18 + 820 * itot;
        ipOf(piRa1, vk, v18 + e / 2 - vk, vp1); ipOf(piRa2, vk, v18 - e / 2 - vk, vp2);
    }
    double piCurrent() const { double a, b, it; piSolve(0, a, b, it); return it; }

    // the PI grid as the mix network sees it (small signal, other grid at AC ground): R10's far end rides on the tail
    // (bootstrap share b of the grid swing), and the grid's capacitance is Ccg (1 - k) + Cgp (1 + |plate gain|)
    void piGridLoad(double &boot, double &cin) const {
        double vp1, vp2, it; piSolve(0, vp1, vp2, it);
        double vk = 19090 * it, ia = it / 2, h = 1e-3;
        auto ip = [&](double vpk, double vgk) { return parts::triodeIp(parts::k7025, vpk, vgk); };
        double vgk = parts::rootInc([&](double v) { return ip(vp1 - vk, v) - ia; }, -10, 2);
        double gm = (ip(vp1 - vk, vgk + h) - ip(vp1 - vk, vgk - h)) / (2 * h);
        double rp = 2 * h / (ip(vp1 - vk + h, vgk) - ip(vp1 - vk - h, vgk)), mu = gm * rp;
        double g1 = 1 / (rp + piRa1), g2 = 1 / (rp + piRa2);
        double kk = g1 * mu / (1 / 19090.0 + (mu + 1) * (g1 + g2));          // cathode / grid
        boot = kk * 18270 / 19090;                                          // R10's joint / grid
        double a1 = piRa1 * g1 * (mu * (1 - kk) - kk);                      // plate / grid (inverted)
        cin = parts::k7025.ccg * (1 - kk) + parts::k7025.cgp * (1 + a1);
    }

    // push-pull pair (2 x 6L6GC a side) into raa plate-to-plate; returns speaker volts (8 ohms)
    double paSolve(double gA, double gB) const {
        using parts::pentodeIp; using parts::k6L6GC;
        auto f = [&](double id) {
            double vaA = ht1 - raa / 4 * id, vaB = ht1 + raa / 4 * id;
            return id - (2 * pentodeIp(k6L6GC, vaA, ht2, gA) - 2 * pentodeIp(k6L6GC, vaB, ht2, gB));
        };
        double id = parts::rootInc(f, -2.0, 2.0);
        return -4 * nTurns * id;
    }

    void buildPowerAmp() {
        nTurns = std::sqrt(raa / 8.0);
        double it; piSolve(0, piVp0[0], piVp0[1], it);
        double y0 = paSolve(vbias, vbias);
        openLoop.fill(-60, 60, [&](double e) {
            double vp1, vp2, t; piSolve(e, vp1, vp2, t);
            return paSolve(vbias + cfGainDrv * (vp1 - piVp0[0]), vbias + cfGainDrv * (vp2 - piVp0[1])) - y0;
        });
        double ymax = openLoop(1e9) , ymin = openLoop(-1e9);
        closedLoop.fill(-60, 60, [&](double x) {
            return parts::rootInc([&](double y) { return y - openLoop(x - beta * y); }, ymin - 1, ymax + 1, 100);
        });
    }
};

class Engine {
public:
    double fs = 48000, fs2 = 96000;
    // test probes (high-rate, 4 doubles a sample: V1A grid, V1B grid, V2A grid, PI grid); null in the plugin
    double *probe = nullptr; int probeCap = 0, probeN = 0;
    double loop1 = 1, loop2 = 1;   // the two local feedback loops (1 = as drawn; the test tool varies them)

    void prepare(double sampleRate, int /*maxBlock*/) {
        const Amp &a = Amp::get();
        fs = sampleRate; fs2 = 2 * fs;
        os.design([](int L, double fc, double beta) { return audio::lowpass(L, fc, beta); });
        // curves: grid swing -> plate swing
        c1.fillStage(a.v1a, 12); c2.fillStage(a.v1b, 12); c3.fillStage(a.v2a, 12);
        hp1.design(1 / (2 * M_PI * 100e3 * 0.1e-6), fs2);
        hp2.design(1 / (2 * M_PI * 470e3 * 0.22e-6), fs2);
        dc.design(5, fs2);
        // CF U38 (7025, 100k cathode resistor, grid = V2A plate): gain and output resistance
        {
            double vk = a.v2a.vp + 1.5, i = vk / 100e3, vpk = a.ht4 - vk, h = 1e-3;
            double vgk = parts::rootInc([&](double v) { return parts::triodeIp(parts::k7025, vpk, v) - i; }, -10, 2);
            double gm = (parts::triodeIp(parts::k7025, vpk, vgk + h) - parts::triodeIp(parts::k7025, vpk, vgk - h)) / (2 * h);
            double rp = 2 * h / (parts::triodeIp(parts::k7025, vpk + h, vgk) - parts::triodeIp(parts::k7025, vpk - h, vgk));
            double mu = gm * rp, rk = 100e3;
            cfGain = mu * rk / (rp + (mu + 1) * rk);
            cfRout = 1.0 / (1.0 / rk + (mu + 1) / rp);
        }
        u1 = (a.v1a.ra + a.v1a.rp) / a.v1a.ra; u2 = (a.v1b.ra + a.v1b.rp) / a.v1b.ra; u3 = (a.v2a.ra + a.v2a.rp) / a.v2a.ra;
        buildNets(a);
        applyAll();
        reset();
    }
    void reset() {
        os.reset(); hp1.reset(); hp2.reset(); dc.reset();
        inNet.reset(); v2aNet.reset(); stack.reset(); filt.reset(); mix.reset(); fb1 = fb2 = 0;
    }
    void set(int id, float v) {
        if (id < 0 || id >= pCount || knob[id] == v) return;
        knob[id] = v; changed = true;
    }
    void process(float *L, float *R, int n) {
        if (changed) { applyAll(); changed = false; }
        const Amp &a = Amp::get();
        for (int i = 0; i < n; i++) {
            double h[2]; os.up(L[i] * kVoltsPerFS, h[0], h[1]);
            for (int k = 0; k < 2; k++) {
                double g1 = inNet.step(h[k]);
                double p1 = c1(g1 - fb1) * u1;
                double g2 = stack.step(p1);
                double p2 = c2(g2 - fb2) * u2;
                double v12, g3 = filt.step(p2, &v12);
                fb1 = hp1(v12) * (100.0 / 100.1e3) * loop1;
                double c = v2aNet.step(c3(g3) * u3) * cfGain;
                fb2 = hp2(c) * (100.0 / 470.1e3) * loop2;
                double pi = mix.step(c);
                h[k] = dc(a.closedLoop(pi));
                if (probe && probeN + 4 <= probeCap) { probe[probeN++] = g1; probe[probeN++] = g2; probe[probeN++] = g3; probe[probeN++] = pi; }
            }
            L[i] = (float)(os.down(h[0], h[1]) / kSpeakerFS);
        }
        if (R != L) for (int i = 0; i < n; i++) R[i] = L[i];
    }
    int latency() const { return (parts::Os2::L - 1) / 2; }
    double tail() const { return 0.05; }

    // ---- networks (public for the test tool, which compares them with the drawing's own netlist)
    parts::LinNet inNet, stack, filt, v2aNet, mix;
    struct StackIds { int trebAW, trebWB, bassAW, bassWB, mid, volAW, volWB, swG1, swG2, swM1, swM2, c35, r63, bright, deep1, deep2; } S{};
    struct FiltIds { int high[7], low[7]; } F{};
    float knob[pCount] = {5, 5, 5, 5, 0, 0, 0, 0, 0};

private:
    parts::Os2 os; parts::Curve c1, c2, c3;
    parts::OnePoleHP hp1, hp2, dc;
    double u1 = 1, u2 = 1, u3 = 1;          // curve (plate swing with Ra) -> the tube's own source voltage, -mu vg
    double cfGain = 1, cfRout = 600, fb1 = 0, fb2 = 0;
    bool changed = true;

    static double taper(double w, bool audio) {   // drawing: pot_pow with 10% at half travel, or linear
        w = std::min(1.0, std::max(0.0, w));
        return audio ? std::pow(w, std::log(0.1) / std::log(0.5)) : w;
    }
    void pot(parts::LinNet &n, int aw, int wb, double rtot, double knobv, bool audio) {
        double r = rtot * taper(knobv / 10.0, audio);
        n.set(aw, std::max(1.0, rtot - r)); n.set(wb, std::max(1.0, r));
    }

    // A stage as the tube's own Thevenin source (-mu vg, the curve scaled by (Ra+rp)/Ra) behind rp + (mu+1) Zk,
    // where the cathode network Zk = Rb + Rk || Ck appears scaled: (mu+1)Rk in parallel with Ck/(mu+1). Ra from the
    // plate to B+ (AC ground). So the stage's gain AND output impedance follow its cathode bypass, as in the drawing.
    // A grid's input load from the tube's own capacitances (Miller): Ccg + Cgp to ground, plus Cgp times the stage's
    // gain. With the plate loaded by rl in parallel with c1 the gain falls above 1/(2 pi R c1), and Cgp * gain is exactly
    // a series R2-C2 to ground: C2 = Cgp gm' R, R2 = c1 / (Cgp gm'), gm' = mu / (rp + (mu+1) rb), R = Ra || rl || rp'.
    static void miller(parts::LinNet &n, int grid, const parts::Stage &s, double rb, double rl, double c1) {
        double mu = s.mu(), rpe = s.rp + (mu + 1) * rb, gmp = mu / rpe;
        double R = 1 / (1 / s.ra + 1 / rpe + (rl > 0 ? 1 / rl : 0));
        n.add(parts::LinNet::C, grid, 0, s.t.ccg + s.t.cgp);
        if (c1 <= 0) { n.add(parts::LinNet::C, grid, 0, s.t.cgp * gmp * R); return; }
        int m = n.node();
        n.add(parts::LinNet::R, grid, m, c1 / (s.t.cgp * gmp)); n.add(parts::LinNet::C, m, 0, s.t.cgp * gmp * R);
    }
    static void plateOf(parts::LinNet &n, const parts::Stage &s, double rk, double ck, double rb, int plate) {
        double mu = s.mu(); int kc = n.node();
        n.in = kc; n.rs = s.rp + (mu + 1) * rb;
        n.add(parts::LinNet::R, kc, plate, (mu + 1) * rk); n.add(parts::LinNet::C, kc, plate, ck / (mu + 1));
        n.add(parts::LinNet::R, plate, 0, s.ra);
    }
    void buildNets(const Amp &a) {
        using K = parts::LinNet;
        const double SW = 1e-3;     // a closed switch (the drawing's 1 milliohm)
        // input: the two 68k grid stoppers in parallel, V1A's Miller capacitance
        inNet = K(); { int in = inNet.node(), g = inNet.node(); inNet.in = in; inNet.rs = 1;
            inNet.add(K::R, in, g, 34e3); miller(inNet, g, a.v1a, 100, 60e3, 0); inNet.out[0] = inNet.out[1] = g; }
        // tone stack, VOLUME, BRIGHT, DEEP, GUITAR/MIC, V1B grid
        stack = K(); {
            K &s = stack; int n1 = s.node(), n2 = s.node(), n7 = s.node(), n6 = s.node(), n8 = s.node(), n9 = s.node(),
                n10 = s.node(), n11 = s.node(), n54 = s.node(), n56 = s.node(), n57 = s.node(), wip = s.node(),
                n58 = s.node(), n59 = s.node(), g2 = s.node();
            plateOf(s, a.v1a, 1500, 5e-6, 100, n1);
            s.add(K::C, n1, n2, 360e-12);                       // C1
            S.trebAW = s.add(K::R, n2, n9, 1); S.trebWB = s.add(K::R, n9, n8, 1);   // TREBLE 250k
            s.add(K::R, n1, n7, 100e3);                         // R3 slope
            s.add(K::C, n7, n6, 0.1e-6);                        // C3
            s.add(K::C, n7, n54, 0.047e-6);                     // C34
            S.mid = s.add(K::R, n54, 0, 1);                     // MIDDLE 100k (wiper to ground part)
            S.bassAW = s.add(K::R, n6, n11, 1); S.bassWB = s.add(K::R, n11, n10, 1);  // BASS 250k
            s.add(K::R, n10, 0, 1.8e3);                         // R7
            S.swG1 = s.add(K::R, n8, n6, SW); S.swG2 = s.add(K::R, n11, n6, SW);      // GUITAR
            S.swM1 = s.add(K::R, n8, n56, SW); S.swM2 = s.add(K::R, n11, n57, SW);    // MIC
            S.c35 = s.add(K::C, n56, 0, 0.0047e-6); S.r63 = s.add(K::R, n57, n9, 100e3);
            S.volAW = s.add(K::R, n9, wip, 1); S.volWB = s.add(K::R, wip, 0, 1);    // VOLUME 1M
            S.bright = s.add(K::C, n9, wip, 250e-12);           // C4 via BRIGHT
            S.deep1 = s.add(K::R, n6, n58, 270e3); S.deep2 = s.add(K::R, wip, n58, 270e3);   // R64, R65 via DEEP
            s.add(K::C, n58, n59, 0.01e-6); s.add(K::R, n58, n59, 1e6); s.add(K::R, n59, 0, 10e3);  // C36, R66, R67
            s.add(K::R, wip, g2, 68e3); miller(s, g2, a.v1b, 100, 100e3, 0);                  // R69, V1B Miller (plate also sees C15 + 100k)
            { int gr = s.node(); s.add(K::R, wip, gr, 68e3); miller(s, gr, a.rev20, 100, 0, 1e-9); }  // R35 + reverb driver U20 (plate 100k, C20 1n to the shorted send)
            s.out[0] = s.out[1] = g2;
        }
        // HIGH / LOW filters, V2A grid; out[1] = V1B plate (for the V1B -> V1A cathode loop)
        filt = K(); {
            K &f = filt; int n12 = f.node(), n102 = f.node(), n13 = f.node(), n66 = f.node(), nl = f.node(), n65 = f.node(),
                n64 = f.node(), n67 = f.node(), n74 = f.node(), t[7];
            t[0] = n65; for (int i = 1; i < 7; i++) t[i] = f.node();
            plateOf(f, a.v1b, 1500, 5e-6, 100, n12);
            f.add(K::C, n12, n102, 0.1e-6); f.add(K::R, n102, 0, 100e3);     // C15, R54 (to V1A's 100R node)
            f.add(K::C, n12, n13, 0.01e-6);                                  // C6
            f.add(K::R, n13, n66, 100e3);                                    // R53
            f.add(K::L, n66, nl, 0.3); f.add(K::R, nl, n65, 59);             // L2 300 mH, 59R
            f.add(K::C, n13, n64, 0.001e-6);                                 // C37
            f.add(K::C, n64, 0, 0.003e-6);                                   // C44
            f.add(K::R, n64, n65, 470e3); f.add(K::R, n64, n67, 820e3);      // R34, R70
            const double hc[7] = {0, 150e-12, 330e-12, 1000e-12, 2400e-12, 5100e-12, 0.01e-6};
            F.high[0] = f.add(K::R, n64, n67, SW);
            for (int i = 1; i < 7; i++) F.high[i] = f.add(K::C, n64, n67, hc[i]);
            f.add(K::R, n67, 0, 100e3);                                      // R71
            const double lad[6] = {39e3, 68e3, 100e3, 180e3, 270e3, 390e3};
            for (int i = 0; i < 6; i++) f.add(K::R, t[i], t[i + 1], lad[i]); // R72..R77
            f.add(K::R, t[6], 0, 12e3);                                      // R78
            f.add(K::C, n65, t[6], 0.01e-6);                                 // C45
            for (int i = 0; i < 7; i++) F.low[i] = f.add(K::R, t[i], n74, SW);
            f.add(K::R, n74, n67, 270e3);                                    // R79
            miller(f, n67, a.v2a, 0, 0, 3e-12);                             // V2A Miller (plate into the follower)
            f.out[0] = n67; f.out[1] = n12;
        }
        // V2A plate (its 1k || 1u cathode) into the follower's grid
        v2aNet = K(); { int p = v2aNet.node(); plateOf(v2aNet, a.v2a, 1000, 1e-6, 0, p); v2aNet.add(K::C, p, 0, 3e-12); v2aNet.out[0] = v2aNet.out[1] = p; }
        // follower -> mix -> PI grid
        mix = K(); {
            K &m = mix; int n83 = m.node(), nf = m.node(), n85 = m.node(), n89 = m.node(), n20 = m.node(), n19 = m.node();
            m.in = n83; m.rs = cfRout;
            m.add(K::R, n83, nf, 470e3); m.add(K::C, nf, 0, 0.22e-6);        // R82, C47 (to V1B's 100R node)
            m.add(K::R, n83, n85, 220e3); m.add(K::R, n85, 0, 220e3);        // R84, R85 (reverb follower ~ ground)
            m.add(K::C, n85, n89, 0.01e-6);                                  // C49
            m.add(K::R, n89, n20, 1e6);                                      // U41 as drawn: 1M in series
            double boot, cin; a.piGridLoad(boot, cin);
            m.add(K::C, n20, n19, 0.02e-6); m.add(K::R, n19, 0, 1e6 / (1 - boot));   // C9, R10 bootstrapped
            m.add(K::C, n19, 0, cin);                                        // PI grid: Miller + Ccg
            m.out[0] = m.out[1] = n19;
        }
    }

    void applyAll() {
        pot(stack, S.trebAW, S.trebWB, 250e3, knob[pTreble], true);
        pot(stack, S.bassAW, S.bassWB, 250e3, knob[pBass], true);
        stack.set(S.mid, std::max(1.0, 100e3 * taper(knob[pMiddle] / 10.0, false)));
        pot(stack, S.volAW, S.volWB, 1e6, knob[pVolume], true);
        bool mic = knob[pInput] >= 0.5;
        stack.enable(S.swG1, !mic); stack.enable(S.swG2, !mic);
        stack.enable(S.swM1, mic); stack.enable(S.swM2, mic);
        stack.enable(S.bright, knob[pBright] >= 0.5);
        bool deep = knob[pDeep] >= 0.5;
        stack.enable(S.deep1, deep); stack.enable(S.deep2, deep);
        int hi = std::min(6, std::max(0, (int)std::lround(knob[pHigh])));
        int lo = std::min(6, std::max(0, (int)std::lround(knob[pLow])));
        for (int i = 0; i < 7; i++) { filt.enable(F.high[i], i == hi); filt.enable(F.low[i], i == lo); }
        double dt = 1 / fs2;
        if (inNet.dirty) inNet.build(dt);
        if (v2aNet.dirty) v2aNet.build(dt);
        if (stack.dirty) stack.build(dt);
        if (filt.dirty) filt.build(dt);
        if (mix.dirty) mix.build(dt);
    }
};

}  // namespace dumble
