// The wah pedal in the Frost suite's pedal shape (../../FrostSuite/kit/pedal.hpp): the same Engine is the FL plugin
// "Frost: Wah circuit" (au/WahAU.cpp) and the wah in any chain that #includes this file.
//
// Two models of one circuit (the Vox / Thomas Organ two-transistor inductor wah), each with its own part values:
//   0  Vox V846 (1967)  -- Hendrix and Stevie Ray Vaughan. No input buffer, BC109B transistors, R4 470R, R8 82k,
//                          100k pot with a linear track, 510 mH pot-core inductor (Halo / Film Can) of 15 R.
//   1  Cry Baby GCB-95  -- Mark Speer (Khruangbin). MPSA13 input buffer, MPSA18 transistors, R4 390R, R8 82k,
//                          100k Hot Potz pot (extreme S taper), red Fasel toroid inductor.
//
// LIGHT ENGINE (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22): nothing is
// solved per sample. The whole circuit, part by part, is src/wah_circuit.hpp, run only by tools/wahtest.cpp. Its
// small-signal response factors into poles and zeros, and only ONE pair of them moves with the rocker (the tank's
// resonance, whose capacitance C2 Q2 multiplies by (1 + A * wiper)); every other pole and zero is fixed by part
// values (234 Hz = R1 68k with C1 10n into Q1's base; ~8 Hz = C5 0.22u into the pot; the rest from the bias network
// and the GCB-95's buffer). So the audio path is:
//   one fixed biquad   (two real zeros over two real poles, per model)
//   one resonant state-variable filter (TPT, safe to sweep), its f0, Q and gain read from a 17-point table over
//                      the wiper, mixed as  g * (band + f0/fzh * high)  for the DC zero and the fixed ~10 kHz zero
//   the circuit's hot-signal behaviour: the loop's gain compressing (a peak-follower gain, limit Va) and Q1's lopsided
//                      clip (Vp / Vn tanh after a b*v^2 term), both fitted at the heel and the toe and blended by wiper
//   a 5 Hz DC blocker (the b*v^2 term makes a little DC the real C5 would block)
// "wahtest fit" makes every number in kModels below from the circuit; "wahtest test" grades the engine against the
// circuit and both against the published measurements.
//
// Sources (the drawings are saved in ../schematics/):
//  - Electrosmash, "Vox V847 Wah Analysis": wah-vox-v847-electrosmash.png, part list (R1 68k, C1 10n, R2 1k5, R3 22k,
//    R4 510, R5 470k, R6 470k, R7 33k, R8 100k, C2 10n, C3 4.7u, C4/C5 0.22u, R9 1k, R10 10k, VR1 100k, L1 500 mH).
//    https://www.electrosmash.com/vox-v847-analysis
//  - Electrosmash, "Dunlop Cry Baby GCB-95 Circuit Analysis": wah-gcb95-electrosmash.jpg (adds the MPSA13 buffer
//    Cin1 10n, Rin1 2M2, Rin2 1M8, Cin2 22p, Rin3 1k, Rin4 10k; R4 390, R8 82k). https://www.electrosmash.com/crybaby-gcb-95
//  - R.G. Keen, "The Technology of Wah Pedals" (geofex, v1.7 1999): the classic Vox values (R4 470, R8 82k, Q1 collector
//    3.0-5.0 V on real pedals). http://www.geofex.com/Article_Folders/wahpedl/wahped.htm
//  - "Helmholtz", Music Electronics Forum thread "A Vox-Wah project, some circuit analysis and measuring results"
//    (2021), measurements of two original 1967-70 V846s: toe peak 2.22 kHz on both (510 mH with C2 10n), Film Can
//    inductor 15 R, heel peaks Q ~10 and toe peaks Q ~2.5, BC109B hFE ~240 at the wah's 0.2-0.3 mA, ICAR pots
//    stamped 100k lin, Dunlop Hot Potz an extreme S taper with ~60 degrees of active travel, red Fasel 650 mH at 1 kHz,
//    and the GCB-95 / V847 black inductors "behave almost identical to the red Fasel".
//  - Nichicon UVR aluminium electrolytic datasheet: tan d max 0.16 at 120 Hz for the 25 V row (C3's loss: 45 ohm).
//  - Dunlop GCB95 manual, specifications: heel down 350-450 Hz, toe down 1.5-2.5 kHz, max gain +19.5 dB heel /
//    +19.0 dB toe. Dunlop's wah chart (as published by Sweetwater): GCB95 350 Hz - 2.2 kHz, Red Fasel, 100k Hot Potz.
// What the circuit (and so this engine) leaves out: the footswitch, the GCB-95's supply zener and caps (an ideal 9 V);
// the inductor's core (fixed inductance at 1 kHz, no saturation).
// THE GUITAR IN FRONT is src/guitar.hpp (its owner; never a second guitar here): the input is the pickup's emf
// (0 dBFS = 1 V), through the Strat coil, its tone and volume pots and the cable, LOADED by this pedal's input --
// measured on the circuit (wahtest): the V846 is R1 68k in series with C1 10 nF at every rocker position (it damps the
// pickup's ~5 kHz peak: the unbuffered vintage wah's darker top); the GCB-95's MPSA13 buffer is Cin1 10 nF in series
// with ~930k || Cin2 22 pF (Dunlop's spec: 800k), so the guitar barely notices it.
#pragma once
#include "audio.hpp"
#include "guitar.hpp"
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace wah {

// ---------------------------------------------------------------- the knobs (append only: FL keeps them by index)
inline constexpr const char *kModelNames[] = {"Vox V846 (1967)", "Cry Baby GCB-95"};
enum ParamId { kPedal = 0, kModel, kAuto, kSpeed, kGuitarVolume, kGuitarTone };
inline constexpr frost::Param kParams[] = {
    {"Pedal", 0, 100, 50, frost::Unit::Percent},              // 0 = heel down (bass) .. 100 = toe down (treble)
    {"Model", 0, 1, 0, frost::Unit::Indexed, kModelNames},
    {"Auto", 0, 100, 0, frost::Unit::Percent},                // how far your picking pushes the pedal toward the toe
    {"Auto speed", 0, 100, 50, frost::Unit::Percent},         // 0 slow swell .. 100 fast quack
    guitar::kParams[guitar::kVolume],                           // the guitar's own knobs, by reference (src/guitar.hpp)
    guitar::kParams[guitar::kTone],
};
inline constexpr frost::PedalInfo kInfo = {"Wah circuit", "FWah", "Wah", kParams, std::size(kParams), frost::Io::MonoIn};

// ---------------------------------------------------------------- the rocker -> the pot's wiper
// measured from the grounded end (1 = heel: all of Q1's signal reaches Q2, the most Miller capacitance, the lowest
// note; 0 = toe: none of it, C2 alone, the highest note)
enum class Taper { Linear, S };
inline double wiperFor(Taper t, double pedal) {
    pedal = std::min(1.0, std::max(0.0, pedal));
    if (t == Taper::Linear) return 1 - pedal;                 // ICAR 100k lin (Helmholtz)
    // Hot Potz: a symmetric S, 84% of the track in the middle 40% of the rocker's travel (Helmholtz: "extreme S
    // taper, which essentially restricts the active sector to around 60 degrees"). The exact curve is ours.
    const double k = 6.0;
    double s = 0.5 + 0.5 * std::tanh(k * (pedal - 0.5)) / std::tanh(k * 0.5);
    return 1 - s;
}

// ---------------------------------------------------------------- the numbers, fitted to the circuit ("wahtest fit")
inline constexpr int kN = 17;                                  // wiper 0 (toe) .. 1 (heel) in 16 steps
struct Reso { double f0, q, g; };                              // the moving pair: Hz, Q, gain (band output scale)
struct Drive { double va, vp, vn, b; };                        // loop compression limit, clip + / -, h2 term (volts)
struct ModelData {
    Taper taper;
    double zl, zm, p1, p2, zh;                                 // fixed real zeros / poles, Hz (zh: in the SVF mix)
    Reso res[kN];
    Drive toe, heel;
};
// @@TABLE@@ ("wahtest fit", 2026-11-22: the 4/4 fit's free poles/zeros at 17 wipers -> medians held fixed; the moving
// pair refit with them held: worst 0.31 dB (V846) / 0.32 dB (GCB-95) from the circuit, 20 Hz .. 16 kHz. g < 0: Q1
// inverts. Drive: toe then heel, {va, vp, vn, b} in volts, fitted to the circuit's 0.02-1.5 V sines at the peak.)
inline constexpr ModelData kModels[2] = {
    {Taper::Linear, 23.475, 468.14, 7.4553, 233.71, 9622.7,   // Vox V846 (1967)
     {{2202.62, 2.5518, -2.68027}, {1304.05, 4.1782, -1.58869}, {1024.66, 5.1582, -1.24997},
      {876.556, 5.8665, -1.07031}, {781.486, 6.421, -0.954688}, {713.88, 6.876, -0.872129},
      {662.59, 7.2643, -0.809136}, {621.888, 7.6044, -0.758775}, {588.485, 7.9112, -0.717075},
      {560.342, 8.1959, -0.681571}, {536.123, 8.4616, -0.650652}, {514.915, 8.7227, -0.623203},
      {496.058, 8.9735, -0.59843}, {479.07, 9.2271, -0.575747}, {463.583, 9.4866, -0.554698},
      {449.335, 9.745, -0.534941}, {436.089, 10.031, -0.516231}},
     {6, 7.75, 6.75, -0.095}, {3.25, 12, 7.5, 0.015}},
    {Taper::S, 36.743, 356.06, 33.554, 232.12, 10009,   // Cry Baby GCB-95
     {{1943.53, 2.4153, -3.56497}, {1087.5, 4.2499, -1.9936}, {845.15, 5.3755, -1.54903},
      {719.581, 6.2112, -1.31843}, {639.875, 6.8761, -1.17168}, {583.576, 7.4313, -1.06767},
      {541.075, 7.9099, -0.988765}, {507.457, 8.3402, -0.926025}, {479.991, 8.7148, -0.874393},
      {456.951, 9.0602, -0.830616}, {437.137, 9.3943, -0.79278}, {419.905, 9.694, -0.759337},
      {404.587, 9.9901, -0.729438}, {390.849, 10.299, -0.70217}, {378.422, 10.547, -0.677133},
      {366.931, 10.872, -0.653829}, {356.381, 11.166, -0.631875}},
     {6, 12, 6.75, -0.1}, {3.5, 12, 7.5, 0.015}}
};
// @@END@@

// what the guitar sees when it plugs into each model (measured on the circuit: wahtest "guitar" section)
inline guitar::Load inputLoad(int model) {
    guitar::Load l;
    if (model == 0) { l.R = 68e3; l.C = 10e-9; return l; }                 // V846: R1 + C1 (Q1's base sits low)
    const double C1 = 10e-9, R = 930e3, C2 = 22e-12;                        // GCB-95: Cin1 + (buffer input || Cin2)
    l.yn = {0, C1, R * C1 * C2}; l.yd = {1, R * (C1 + C2), 0};             // Y = s C1 (1 + s R C2) / (1 + s R (C1 + C2))
    return l;
}

// ---------------------------------------------------------------- the pedal (kit/pedal.hpp shape)
class Engine {
public:
    double voltsPerFS = 1.0, fsPerVolt = 1.0;                  // 0 dBFS in = 1 V from the guitar; 1 V out = 0 dBFS
    static constexpr int kSub = 8;                             // the rocker and the coefficients move every 8 samples
    const ModelData *models = kModels;                         // the tests swap in a broken table (their control)
    bool noGuitar = false;                                     // tests: the wah alone, as a signal generator drives it
    bool ignoreLoad = false;                                   // tests: the guitar into 1 Mohm (their control)

    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        for (int m = 0; m < 2; m++) {
            path[m].init(&models[m], fs);
            path[m].gtr.prepare(fs); path[m].gtr.setLoad(ignoreLoad ? guitar::Load{} : inputLoad(m)); path[m].gtr.set(gVol, gTone);
            path[m].useGuitar = !noGuitar;
        }
        fadeLen = std::max(1, (int)(0.02 * fs));
        setSpeed(speed);
        prepared = true;
        reset();
    }
    void reset() {                                             // transport stop: clear the filters and the follower
        for (auto &p : path) p.clear();
        env = 0; posSmooth = pos = pedal; sub = 0; active = model; fading = -1;
        for (auto &p : path) p.update(pos);
    }
    void set(int id, float value) {
        switch (id) {
            case kPedal: pedal = std::min(1.0, std::max(0.0, value / 100.0)); break;
            case kModel: model = value >= 0.5f ? 1 : 0; break;
            case kAuto: autoAmt = std::min(1.0, std::max(0.0, value / 100.0)); break;
            case kSpeed: speed = std::min(1.0, std::max(0.0, value / 100.0)); setSpeed(speed); break;
            case kGuitarVolume: case kGuitarTone:                 // a knob turn re-solves the guitar's few biquads
                (id == kGuitarVolume ? gVol : gTone) = std::min(1.0, std::max(0.0, value / 100.0));
                for (auto &p : path) p.gtr.set(gVol, gTone);
                break;
        }
    }
    int latency() const { return 0; }                          // a wah you rock with your foot wants none
    double tail() const { return 0.1; }                        // the heel-down peak (Q ~10 at ~400 Hz) rings ~10 ms

    void process(float *L, float *Rr, int n) {
        if (!prepared) return;
        for (int i = 0; i < n; i++) {
            double x = L[i];
            if (!std::isfinite(x)) x = 0;
            double a = std::fabs(x); env += (a > env ? atk : rel) * (a - env);   // AUTO's follower on what you play
            if (sub == 0) {
                double db = 20 * std::log10(env + 1e-9), norm = std::min(1.0, std::max(0.0, (db + 48.0) / 36.0));
                double target = std::min(1.0, pedal + autoAmt * norm);              // -48..-12 dBFS -> 0..1
                posSmooth += smooth * (target - posSmooth); pos = posSmooth;
                if (model != active && fading < 0) {           // model switch: fade the other pedal in over 20 ms
                    fading = active; active = model; fadeN = 0; path[active].clear();
                }
                path[active].update(pos);
                if (fading >= 0) path[fading].update(pos);
            }
            sub = (sub + 1) % kSub;
            double v = x * voltsPerFS, y = path[active].tick(v);
            if (fading >= 0) {
                double g = (double)++fadeN / fadeLen, yo = path[fading].tick(v);
                y = g * y + (1 - g) * yo;
                if (fadeN >= fadeLen) fading = -1;
            }
            L[i] = (float)(y * fsPerVolt);
            if (Rr != L) Rr[i] = L[i];
        }
    }

    double position() const { return pos; }                   // for the tests

private:
    struct Path {
        const ModelData *d = nullptr; double fs = 48000;
        guitar::Pickup gtr; bool useGuitar = true;                                     // the guitar, loaded by this model
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;                 // the fixed biquad (TDF-II)
        double c1 = 0, c2 = 0, k = 1, A1 = 0, A2 = 0, A3 = 0, gBand = 0, gHigh = 0;   // the SVF and its mix
        double genv = 0, gAtk = 0, gRel = 0, va = 1, vp = 1, vn = 1, bq = 0;          // hot-signal stage
        double dcx = 0, dcy = 0, dcR = 0;
        void init(const ModelData *md, double rate) {
            d = md; fs = rate;
            // (s + zl)(s + zm) / ((s + p1)(s + p2)), bilinear (all four sit below 500 Hz: no warping worth a prewarp)
            const double K = 2 * fs, wl = 2 * M_PI * d->zl, wm = 2 * M_PI * d->zm, w1 = 2 * M_PI * d->p1, w2 = 2 * M_PI * d->p2;
            double n0 = K * K + K * (wl + wm) + wl * wm, n1 = 2 * (wl * wm - K * K), n2 = K * K - K * (wl + wm) + wl * wm;
            double e0 = K * K + K * (w1 + w2) + w1 * w2, e1 = 2 * (w1 * w2 - K * K), e2 = K * K - K * (w1 + w2) + w1 * w2;
            b0 = n0 / e0; b1 = n1 / e0; b2 = n2 / e0; a1 = e1 / e0; a2 = e2 / e0;
            gAtk = 1 - std::exp(-1 / (0.001 * fs)); gRel = 1 - std::exp(-1 / (0.050 * fs));
            dcR = std::exp(-2 * M_PI * 5.0 / fs);
        }
        void clear() { s1 = s2 = c1 = c2 = genv = dcx = dcy = 0; gtr.reset(); }
        void update(double pedal) {
            double w = wiperFor(d->taper, pedal) * (kN - 1);
            int i = std::min(kN - 2, std::max(0, (int)w)); double t = w - i;
            const Reso &r0 = d->res[i], &r1 = d->res[i + 1];
            // interpolated in the quantities the circuit makes straight in the wiper: 1/f0^2 (Miller: L C2 (1 + A w)),
            // Q * f0 and g / f0 (the bandwidth and the band gain per hertz); between rows f0 itself is far from straight
            double u = (1 - t) / (r0.f0 * r0.f0) + t / (r1.f0 * r1.f0), f0 = 1 / std::sqrt(u);
            double q = ((1 - t) * r0.q * r0.f0 + t * r1.q * r1.f0) / f0;
            double g = ((1 - t) * r0.g / r0.f0 + t * r1.g / r1.f0) * f0;                // g < 0: Q1 inverts
            f0 = std::min(f0, 0.45 * fs);
            double G = std::tan(M_PI * f0 / fs); k = 1 / q;
            A1 = 1 / (1 + G * (G + k)); A2 = G * A1; A3 = G * A2;
            gBand = g; gHigh = g * f0 / d->zh;
            double h = wiperFor(d->taper, pedal);                // the hot-signal numbers: toe (0) .. heel (1)
            va = d->toe.va + (d->heel.va - d->toe.va) * h; vp = d->toe.vp + (d->heel.vp - d->toe.vp) * h;
            vn = d->toe.vn + (d->heel.vn - d->toe.vn) * h; bq = d->toe.b + (d->heel.b - d->toe.b) * h;
        }
        double tick(double x) {
            if (useGuitar) x = gtr.process(x);
            double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y;
            double v3 = y - c2, v1 = A1 * c1 + A2 * v3, v2 = c2 + A2 * c1 + A3 * v3;
            c1 = 2 * v1 - c1; c2 = 2 * v2 - c2;
            double hp = y - k * v1 - v2, o = gBand * v1 + gHigh * hp;
            double a = std::fabs(o); genv += (a > genv ? gAtk : gRel) * (a - genv);   // the loop compressing
            double r = genv / va, r2 = r * r; o /= std::sqrt(std::sqrt(1 + r2 * r2));
            double u = o + bq * o * o;                                                 // Q1's lopsided clip
            u = u > 0 ? vp * std::tanh(u / vp) : vn * std::tanh(u / vn);
            double out = u - dcx + dcR * dcy; dcx = u; dcy = out;
            return out;
        }
    };
    void setSpeed(double s) {                                  // 0 slow: 30 ms attack, 1.2 s release; 1 fast: 2 ms / 60 ms
        if (fs <= 0) return;
        double ta = 0.030 * std::pow(2e-3 / 30e-3, s), tr = 1.2 * std::pow(0.06 / 1.2, s);
        atk = 1 - std::exp(-1 / (ta * fs)); rel = 1 - std::exp(-1 / (tr * fs));
        smooth = 1 - std::exp(-kSub / (0.004 * fs));           // the rocker can't teleport: 4 ms
    }

    Path path[2];
    double fs = 0;
    double gVol = 1, gTone = 1;
    double pedal = 0.5, autoAmt = 0, speed = 0.5, pos = 0.5, posSmooth = 0.5, env = 0, atk = 0, rel = 0, smooth = 1;
    int model = 0, active = 0, fading = -1, fadeN = 0, fadeLen = 1, sub = 0;
    bool prepared = false;
};

}  // namespace wah
