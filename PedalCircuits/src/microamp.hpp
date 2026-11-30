// MICRO AMP -- the MXR M-133 Micro Amp, the clean boost: one op-amp, one knob, up to +26 dB with a flat response.
// His ask 2026-11-25 ("i need a clean boost pedal"); he picked the Micro Amp over the EP Booster and the LPB-1.
//
// Light engine (FrostSuite/SUITE.md, "Circuits are guides, not the engine", his ruling 2026-11-22): no circuit solver
// in the audio path. The whole circuit is linear until the op-amp runs out of supply, so it runs as the exact transfer
// function of its parts (the kit's frost::Biquad::analog, bilinear) plus the op-amp's gain-bandwidth pole and its
// output swing, 4x oversampled around the swing limit (audio::StreamOversampler) so a boost driven into its rails does
// not alias. tools/microamptest.cpp grades it against the same parts solved exactly (a one-pole op-amp, A0 and GBW from
// the datasheet) and against the analysis' own numbers.
//
// Sources (saved under schematics/, quoted in schematics/microamp-SOURCES.txt):
//   ElectroSmash, "MXR MicroAmp Analysis" (electrosmash.com/mxr-microamp; the site no longer resolves, read from the
//   Wayback Machine's copy of 2026-05-18): the parts list, the schematic (schematics/microamp-electrosmash.png), the
//   gain formula, every corner frequency, the input and output impedance, and the pot ("500K pot (Reverse Log) ...
//   everything occurs between 0 and 50K"). Every part value below with a part name is from it.
//   Texas Instruments TL061 datasheet (SLOS078) and product page: unity-gain bandwidth 1 MHz, slew rate 3.5 V/us,
//   large-signal gain 6 V/mV (A0 6000), output swing +-13.5 V on +-15 V into 10k (1.5 V inside each rail), common-mode
//   input range -12 V to +15 V on +-15 V (it reaches the top rail, stops 3 V above the bottom one).
//
// What is part by part:
//   - IN -> C1 0.1u -> R2 10M to the 4.5 V bias (R7 / R8 100k from 9 V, C4 1u): a 0.16 Hz high-pass, R3 1k into +.
//     R1 22M from the input jack to ground only loads the guitar (the pull-down); nothing of it reaches the sound.
//   - the non-inverting stage: R4 56k with C2 47p from OUT to -, R5 (the GAIN pot, 500k reverse log, a rheostat) +
//     R6 2.7k + C3 4.7u from - to ground. H(s) = 1 + Zf / Zg, Zf = R4 || C2, Zg = R5 + R6 + 1/(s C3): 1 + R4/(R5 + R6)
//     in the band, 1 below C3's corner (12.5 Hz at full gain) and above C2's (60 kHz).
//   - the op-amp: A(s) = A0 / (1 + s A0 / (2 pi GBW)), and the loop closed exactly, H / (1 + H / A): a third-order
//     function, run as a one-pole and a biquad (its real root found once per knob setting). At full gain that is
//     -0.6 dB at 10 kHz and -1.9 dB at 20 kHz. (The analysis' simulated plot shows about -0.6 dB at 20 kHz: its op-amp
//     model is faster than the datasheet's 1 MHz; this follows the datasheet.) Its output stops 1.5 V inside each rail,
//     3.0 V either side of the 4.5 V bias; its + input cannot go below 3.0 V (1.5 V under the bias).
//   - OUT -> C5 15u -> R9 470 -> the jack, R10 10k to ground, the amp's 1M input beside it: -0.40 dB and a 1.0 Hz
//     high-pass. The op-amp's own ~100 ohm (ElectroSmash) is inside the feedback loop, which takes it out; the test's
//     exact solve keeps it and agrees.
//   Gain: 0.5 dB with the knob all the way down, 5.9 dB at noon, 26.3 dB all the way up (ElectroSmash: 0 / 26.2 dB).
// What is a DESIGN value (no published number; each named so nobody mistakes it for a measurement):
//   - the swing limits on a 9 V supply: the datasheet measures them on +-15 V; the same 1.5 V headroom is assumed here.
//   - the shape of the limit: y = x / (1 + |x / Vmax|^6)^(1/6), smooth (identity within 0.3 % up to half the swing).
//     A real TL061 pushed past its common-mode floor can flip its output's sign; this one only stops there.
//   - the pot: guitar.hpp's audio taper run backwards (10 % of the track at half rotation from the high end): a real
//     reverse-log pot is two straight segments; this is the smooth curve through the same middle.
//   - the knob glides over 20 ms (a jump would click); the 3.5 V/us slew rate never binds in this circuit (a full 6 V
//     swing at 20 kHz needs 0.4 V/us), so it is not modelled.
// Not modelled: the footswitch and LED (Frost's On switch does that), D1, the battery switch, hiss, hum.
//
// Suite shape (../../FrostSuite/kit/pedal.hpp): kParams / kInfo / Engine. The FL plugin is au/MicroAmpAU.cpp, one line.
// Saved projects keep their values by parameter INDEX: only append to kParams.
#pragma once
#include "audio.hpp"
#include "guitar.hpp"                               // guitar::audioTaper: the suite's one audio-taper curve
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"         // frost::Biquad: the suite's one biquad (its analog() design)
#include <algorithm>
#include <cmath>
#include <iterator>

namespace microamp {

enum ParamId { kGain = 0, kInput = 1 };
inline constexpr frost::Param kParams[] = {
    {"Gain", 0, 100, 50, frost::Unit::Percent},
    {"Input volts at 0 dBFS", 0.25f, 10.0f, 2.0f, frost::Unit::Generic},   // the Tube Screamer's: one meaning on the board
};
inline constexpr frost::PedalInfo kInfo = {
    "Micro Amp circuit", "MAmp", "MicroAmp", kParams, std::size(kParams), frost::Io::MonoIn};

// The schematic's parts (ElectroSmash's names), shared by this engine, the test and the window.
namespace part {
inline constexpr double C1 = 0.1e-6, R2 = 10e6;                    // input coupling, bias feed
inline constexpr double R4 = 56e3, C2 = 47e-12;                    // feedback
inline constexpr double R5 = 500e3, R6 = 2.7e3, C3 = 4.7e-6;       // the gain leg: GAIN pot (reverse log), R6, C3
inline constexpr double C5 = 15e-6, R9 = 470, R10 = 10e3;          // output
inline constexpr double kRout = 100;                               // the TL061's own output resistance (ElectroSmash): the test's
                                                                   // exact solve only (the feedback loop takes it out)
inline constexpr double kRamp = 1e6;                               // what the jack drives: an amp's 1M input
inline constexpr double kA0 = 6000, kGBW = 1e6;                    // TL061: 6 V/mV, 1 MHz (TI)
inline constexpr double kSwing = 3.0;                              // output: 1.5 V inside each 9 V rail, about 4.5 V
inline constexpr double kInFloor = -1.5;                           // + input: no lower than 3 V, 1.5 V under the bias
inline double rLoad() { return 1 / (1 / R10 + 1 / kRamp); }
inline double outGain() { return rLoad() / (R9 + rLoad()); }   // the output divider
// the GAIN pot as a rheostat: the knob turned up takes resistance OUT of the gain leg, the reverse-log track putting
// the first half of the rotation into the top 450k and the second half into the last 50k
inline double r5(double knob01) { return std::max(0.0, R5 * guitar::audioTaper(1 - std::clamp(knob01, 0.0, 1.0))); }
inline double bandGain(double knob01) { return 1 + R4 / (r5(knob01) + R6); }            // the stage, in the band
inline double gainDb(double knob01) { return 20 * std::log10(bandGain(knob01) * outGain()); }   // the pedal, in the band
}

// the op-amp's output swing, smooth (see the header: a DESIGN shape)
inline double swing(double x) {
    double r = x * (1 / part::kSwing), r2 = r * r, r6 = r2 * r2 * r2;
    return x / std::cbrt(std::sqrt(1 + r6));
}

class Engine {
public:
    static constexpr double kOversampledRate = 176400.0;   // 4x at 44.1 / 48 kHz, 2x at 88.2 / 96, none at 192

    void prepare(double fs, int /*maxBlock*/) {
        fsHost = fs; R = forceR > 0 ? forceR : std::max(1, (int)std::lround(kOversampledRate / fs)); fsHi = fs * R;
        os.prepare(R, 64);                                  // the suite's one streaming oversampler (audio.hpp); 64 taps a phase
                                                            // keep a CLEAN boost flat to 18 kHz at 44.1 (32 taps: -1.6 dB)
        glide = 1 - std::exp(-1.0 / (0.020 * fs));
        // the fixed parts: input coupling (host rate), output coupling (host rate)
        using namespace part;
        inHp.analog(0, C1 * R2, 0, 1, C1 * R2, 0, 2 * fs);
        double tOut = C5 * (R9 + rLoad());
        outHp.analog(0, tOut, 0, 1, tOut, 0, 2 * fs);
        design(knob); reset();
    }
    void reset() {                                          // ALL state: a reset engine renders as a fresh one
        os.reset(); inHp.reset(); stage.reset(); pole.reset(); outHp.reset();
        knobNow = knob; design(knob);
    }
    void set(int id, float value) {
        switch (id) {
            case kGain: knob = std::clamp((double)value / 100.0, 0.0, 1.0); break;
            case kInput: voltsPerFS = std::clamp((double)value, 0.25, 10.0); break;
            default: break;
        }
    }
    void process(float *Lb, float *Rb, int n) {
        const double inV = voltsPerFS, outV = 1 / voltsPerFS;
        for (int i = 0; i < n; i++) {
            if ((i & 15) == 0 && knobNow != knob) {          // the knob glides; redesign every 16 samples while it moves
                knobNow += (knob - knobNow) * (1 - std::pow(1 - glide, 16));
                if (std::fabs(knob - knobNow) < 1e-5) knobNow = knob;
                design(knobNow);
            }
            Lb[i] = (float)(processV(Lb[i] * inV) * outV);
        }
        if (Rb && Rb != Lb) std::copy(Lb, Lb + n, Rb);
    }
    int latency() const { return os.latency(); }
    double tail() const { return 0.05; }

    // volts in, volts out (tools/microamptest.cpp)
    double processV(double v) {
        double p = std::max(part::kInFloor, inHp.run(v));   // + input: the coupling, then the common-mode floor
        double o = os.process(p, [&](double u) { return swing(stage.run(pole.run(u))); });
        return outHp.run(o) * part::outGain();
    }
    int oversample() const { return R; }
    int forceR = 0;                                         // test control only: set before prepare() (1 = no oversampling)

private:
    // the stage at this knob, the loop closed exactly. Ideal: H = N / D, N = 1 + s (tf + tg + R4 C3) + s^2 tf tg,
    // D = 1 + s (tf + tg) + s^2 tf tg (tf = R4 C2, tg = (R5 + R6) C3). With A = A0 / (1 + s ta), ta = A0 / (2 pi GBW):
    // H / (1 + H / A) = A0 N / (A0 D + N (1 + s ta)) = A0 N / (c3 s^3 + c2 s^2 + c1 s + c0). Factored, each piece
    // near unity so the filters' state stays small and a knob move cannot kick it: N = (1 + s/w1)(1 + s/w2), always
    // real (n1^2 - 4 n2 >= (tf - tg)^2), and the cubic = c0 (1 + s/x)(1 + s p/q + s^2/q), -x its smallest real root.
    //   pole  = (1 + s/w1) / (1 + s/x)          the C3 corner: 1 at DC rising to the band's gain (x / w1)
    //   stage = (A0/c0) (1 + s/w2) / (1 + s p/q + s^2/q)   C2's zero and the op-amp's two high poles, ~1 in the band
    // (Pairing the low pole alone with the rest -- a 0.1 Hz low-pass and a biquad holding all the gain -- made a knob
    // move step the output by 0.057 V: test 7.)
    void design(double k) {
        using namespace part;
        const long double rg = r5(k) + R6, tf = R4 * C2, tg = rg * C3, ta = kA0 / (2 * M_PI * kGBW), A0 = kA0;
        const long double n1 = tf + tg + R4 * C3, n2 = tf * tg, d1 = tf + tg, d2 = n2;
        const long double c0 = A0 + 1, c1 = A0 * d1 + n1 + ta, c2 = A0 * d2 + n2 + n1 * ta, c3 = n2 * ta;
        auto P = [&](long double s) { return ((c3 * s + c2) * s + c1) * s + c0; };
        // P(0) = c0 > 0 and P(-inf) < 0. ALWAYS the smallest real root (the C3 corner's): walk x up from 1e-4 rad/s to the
        // first sign change, then bisect. Taking whichever root a bisection lands on swapped the sections' poles as the
        // knob moved, and the filters' state then jumped (test 7 read a 0.057 V step).
        long double lo = 1e-4L, hi = lo;
        while (hi < 1e12L && P(-hi * 1.05L) > 0) hi *= 1.05L;
        lo = hi; hi *= 1.05L;
        for (int i = 0; i < 100; i++) { long double m = std::sqrt(lo * hi); (P(-m) > 0 ? lo : hi) = m; }
        long double x = std::sqrt(lo * hi);
        for (int i = 0; i < 3; i++) { long double d = (3 * c3 * x - 2 * c2) * x + c1; if (d != 0) x += P(-x) / d; }   // Newton on P(-x)
        // deflate: c3 s^3 + c2 s^2 + c1 s + c0 = c3 (s + x)(s^2 + p s + q)
        const long double p = c2 / c3 - x, q = c0 / (c3 * x);
        const double c = 2 * fsHi;
        const long double r = std::sqrt(n1 * n1 - 4 * n2), w1 = 2 / (n1 + r), w2 = (n1 + r) / (2 * n2);
        pole.analog(1, (double)(1 / w1), 0, 1, (double)(1 / x), 0, c);
        stage.analog((double)(A0 / c0), (double)(A0 / c0 / w2), 0, 1, (double)(p / q), (double)(1 / q), c);
    }

    double fsHost = 48000, fsHi = 192000, glide = 0.001;
    int R = 4;
    double knob = 0.5, knobNow = 0.5, voltsPerFS = 2.0;
    frost::Biquad inHp, pole, stage, outHp;
    audio::StreamOversampler os;
};

}  // namespace microamp
