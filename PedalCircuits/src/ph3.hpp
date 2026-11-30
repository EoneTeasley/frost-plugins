// The BOSS PH-3 Phase Shifter (2000-), as a Frost suite pedal (FrostSuite/kit/pedal.hpp shape).
//
// WHAT IS MEASURED (published by Boss) AND WHAT IS MODELLED -- read this before trusting a number below.
//  The PH-3 is a DIGITAL pedal: analog input/output buffers, an AD/DA converter, and a Roland-branded DSP with a
//  4.233 MHz CPU (board photos, mirosol.kapsi.fi/?p=2550). The phasing happens in DSP code Boss never published,
//  and no PH-3 service notes or schematic of it are public (searched 2026-11-22: boss.info, manualmachine,
//  music-electronics-forum, manualslib -- PH-2 and PH-1r schematics exist, they are analog OTA pedals and a
//  different design). So nothing here is a part-by-part circuit; it is the published BEHAVIOUR:
//   published (boss.info/us/products/ph-3, Specifications + product text):
//    - the modes: "4-, 8-, 10-, and 12-stage phasers, plus a Step effect", and Rise / Fall, "entirely upward or
//      downward moving sounds" (a barber-pole phaser);
//    - the controls: "STAGE switch", "RES(Resonance) knob", "DEPTH knob", "RATE knob", "Pedal switch" -- and
//      nothing else: the PH-3 has NO effect-level knob, so this pedal has none either;
//    - buffered bypass, 1 Mohm in, 1 kohm out, -20 dBu nominal in and out (unity gain: modelled as such).
//   theory, not a Boss number: an N-stage first-order all-pass chain mixed equally with the dry signal makes N/2
//    notches (each stage turns 0..180 degrees; a notch sits wherever the chain reaches an odd multiple of 180).
//   MODELLED (no published number exists -- pick, state, test against the pick):
//    - RATE: 0.1 Hz .. 10 Hz, exponential on the knob (0.1 * 100^k);
//    - the sweep: each stage's 90-degree frequency moves between 80 Hz and 3.2 kHz (5.3 octaves) at full DEPTH,
//      log-sine LFO about the geometric centre 506 Hz; DEPTH narrows it toward the centre;
//    - RES: feedback from the chain's output to its input, 0 .. 0.8 (one-sample loop delay, as a DSP has);
//    - Rise / Fall: three 8-stage chains whose sweeps are a third of a cycle apart, each faded in and out by
//      sin^2 so a chain is silent at the moment it jumps back (weights always sum to 1). One trip across the
//      DEPTH range takes 1 / RATE seconds;
//    - Step: one 8-stage chain jumping to a random place in the DEPTH range 4 x RATE times a second (Boss: the
//      filter changes "in a non-consecutive pattern"), each jump slewed over 3 ms so it does not click;
//    - the stage count of Rise, Fall and Step (8), the LFO shape (sine) and the AD/DA (not modelled: unknown rate).
//    - tap tempo and the EXP pedal jack are footswitch/hardware features; FL automates RATE instead.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace ph3 {

enum Mode { Stage4 = 0, Stage8, Stage10, Stage12, Fall, Rise, Step, kModes };
inline constexpr const char *kModeNames[] = {"4 Stage", "8 Stage", "10 Stage", "12 Stage", "Fall", "Rise", "Step"};
inline constexpr int kStages[kModes] = {4, 8, 10, 12, 8, 8, 8};    // 4/8/10/12 published; Fall/Rise/Step modelled

enum { kRate = 0, kDepth, kRes, kMode };                            // only ever APPEND (saved projects keep index)
inline constexpr frost::Param kParams[] = {
    {"Rate", 0, 100, 30, frost::Unit::Percent},
    {"Depth", 0, 100, 100, frost::Unit::Percent},
    {"Res", 0, 100, 30, frost::Unit::Percent},
    {"Mode", 0, kModes - 1, Stage4, frost::Unit::Indexed, kModeNames},
};
inline constexpr frost::PedalInfo kInfo = {"PH-3 Phase Shifter", "PH3s", "PH3", kParams, std::size(kParams), frost::Io::MonoIn};

// the modelled numbers, in one place (the test reads these, so a change here is a change the test sees)
inline constexpr double kSweepLoHz = 80.0, kSweepHiHz = 3200.0;
inline constexpr double kRateLoHz = 0.1, kRateHiHz = 10.0;
inline constexpr double kResMax = 0.8;
inline constexpr double kStepsPerCycle = 4.0, kStepSlewSec = 0.003;
inline constexpr int kMaxStages = 12, kVoices = 3;

inline double rateHz(double knobPct) { return kRateLoHz * std::pow(kRateHiHz / kRateLoHz, std::clamp(knobPct, 0.0, 100.0) / 100.0); }
// a log position 0..1 across the sweep range -> the stage's 90-degree frequency
inline double posToHz(double p) { return kSweepLoHz * std::pow(kSweepHiHz / kSweepLoHz, p); }

class Engine {
public:
    void prepare(double sampleRate, int) { fs = sampleRate; reset(); }
    void reset() {
        for (auto &v : vc) { std::fill(std::begin(v.s), std::end(v.s), 0.0); v.fb = 0; v.hz = posToHz(0.5); v.w = 0; }
        phase = 0; stepPos = stepTarget = 0.5; stepClock = 0; rng = 0x9E3779B97F4A7C15ull;
        depthS = depthK; resS = resK; fresh = true;   // knobs set after reset() still start un-glided
    }
    void set(int id, float v) {
        switch (id) {
            case kRate: rate = rateHz(v); break;
            case kDepth: depthK = std::clamp(v / 100.0, 0.0, 1.0); break;
            case kRes: resK = std::clamp(v / 100.0, 0.0, 1.0) * kResMax; break;
            case kMode: {
                int m = std::clamp((int)std::lround(v), 0, kModes - 1);
                if (m != mode) {   // a chain that was not running starts from silence, not from stale state
                    bool wasMulti = mode == Fall || mode == Rise, isMulti = m == Fall || m == Rise;
                    if (wasMulti != isMulti) for (int k = 1; k < kVoices; k++) { std::fill(std::begin(vc[k].s), std::end(vc[k].s), 0.0); vc[k].fb = 0; }
                    mode = m;
                }
                break;
            }
        }
    }
    void process(float *L, float *R, int n) {
        if (fresh) { depthS = depthK; resS = resK; fresh = false; }
        const double sm = 1.0 - std::exp(-1.0 / (0.02 * fs));            // 20 ms knob smoothing
        const double slew = 1.0 - std::exp(-1.0 / (kStepSlewSec * fs));
        const int N = kStages[mode];
        const bool multi = mode == Fall || mode == Rise;
        const int nv = multi ? kVoices : 1;
        for (int i = 0; i < n; i++) {
            depthS += sm * (depthK - depthS); resS += sm * (resK - resS);
            phase += rate / fs; if (phase >= 1.0) phase -= 1.0;
            const double lo = 0.5 - 0.5 * depthS, span = depthS;
            if (multi) {
                for (int k = 0; k < kVoices; k++) {
                    double ph = phase + (double)k / kVoices; if (ph >= 1.0) ph -= 1.0;
                    double p = mode == Rise ? lo + span * ph : lo + span * (1.0 - ph);
                    double s = std::sin(M_PI * ph);
                    vc[k].hz = posToHz(p); vc[k].w = (2.0 / kVoices) * s * s;   // sum over k of sin^2 = 3/2
                }
            } else if (mode == Step) {
                stepClock += rate * kStepsPerCycle / fs;
                if (stepClock >= 1.0) { stepClock -= std::floor(stepClock); stepTarget = lo + span * rand01(); }
                stepTarget = std::clamp(stepTarget, lo, lo + span);         // DEPTH turned down mid-step
                stepPos += slew * (stepTarget - stepPos);
                vc[0].hz = posToHz(stepPos); vc[0].w = 1.0;
            } else {
                vc[0].hz = posToHz(0.5 + 0.5 * depthS * std::sin(2.0 * M_PI * phase)); vc[0].w = 1.0;
            }
            const double x = L[i];
            double wet = 0;
            for (int k = 0; k < nv; k++) {
                Voice &v = vc[k];
                const double t = std::tan(M_PI * std::min(v.hz, 0.45 * fs) / fs), a = (t - 1.0) / (t + 1.0);
                double u = x + resS * v.fb + 1e-20;                          // 1e-20: no denormals in the tail
                for (int s = 0; s < N; s++) { double y = a * u + v.s[s]; v.s[s] = u - a * y; u = y; }
                v.fb = u; wet += v.w * u;
            }
            L[i] = (float)(0.5 * (x + wet));
        }
        if (R != L) std::copy(L, L + n, R);
    }
    int latency() const { return 0; }
    double tail() const { return 0.5; }   // 12 Stage at Res 100 rings longest: under -60 dB by 0.5 s (ph3test)

    // read-only, for tools/ph3test.cpp: where each chain's 90-degree point is now, and its share of the wet sum
    double stageHz(int v) const { return vc[v].hz; }
    double weight(int v) const { return vc[v].w; }
    int stages() const { return kStages[mode]; }

private:
    struct Voice { double s[kMaxStages]; double fb, hz, w; };
    double rand01() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (rng >> 11) * (1.0 / 9007199254740992.0); }
    Voice vc[kVoices]{};
    double fs = 48000, rate = rateHz(30), phase = 0;
    double depthK = 1.0, resK = 0.3 * kResMax, depthS = 1.0, resS = 0.3 * kResMax;
    double stepPos = 0.5, stepTarget = 0.5, stepClock = 0;
    uint64_t rng = 0x9E3779B97F4A7C15ull;
    int mode = Stage4;
    bool fresh = true;
};

}  // namespace ph3
