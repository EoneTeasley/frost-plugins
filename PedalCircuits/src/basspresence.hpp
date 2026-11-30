// BASS PRESENCE: makes a bass louder and easier to hear in a mix without just turning it up. 2026-11-24, his ask,
// after the list of ways to do it ("whats the best way to make a bass louder in the mix and give it more prescence
// besides just turning it up?"): "add all this into a stack in frost cab make any new plugins that you need for it i
// should be able to just click a preset or a plugin and it does all this".
//
// Not a copy of any real unit: OUR design, a mix engineer's bass chain in one box, every stage on by default so
// loading it IS the recipe. In signal order:
//   1. MUD CUT        a wide dip at 250 Hz (the boxy, muddy part that hides a bass under guitars and keys)
//   2. the SPLIT      a Linkwitz-Riley crossover (CROSSOVER, 60-250 Hz): below it the SUB band, above it the TOP band;
//                     the two add back to the same level, so with every other knob at zero the bass passes unchanged
//                     except for the crossover's phase
//   3. SUB            the band under the crossover, kept CLEAN and, with MONO LOWS on, the same in both speakers (a
//                     stereo sub loses level and wanders); its own level so the weight can be pulled up or down
//   4. GROWL          THE PARALLEL BUS, inside the plugin: a copy of the whole bass, its low end cut away AFTER the
//                     clip (4-pole, at twice the crossover, 200 Hz at least, so the sub stays the clean one), band-
//                     limited to 2.5 kHz going in, driven into a lopsided soft clip (DRIVE, measured from the bass's own
//                     slow level so a quiet bass is driven as hard as a loud one), cleaned of fizz above 6 kHz,
//                     then laid UNDER the clean bass at GROWL's level. The harmonics it makes sit at 700 Hz - 3 kHz,
//                     where a phone, a laptop or earbuds CAN play, so the ear hears the bass line where the speaker
//                     cannot play its low notes. Its level follows the clean bass (a slow match, not a gate), so
//                     GROWL means the same amount on a quiet bass and a loud one.
//   5. OCTAVE UP      a second parallel copy: the bass under 1.2 kHz full-wave rectified (the classic octave-up trick), the same
//                     level match; 0 by default
//   6. DEFINITION     a bell at 900 Hz: the note's growl and pitch, 0..+9 dB
//   7. ATTACK         a bell at 2.8 kHz: the pick / finger / pluck, 0..+9 dB
//   8. SQUASH         a compressor on the whole bass (4:1, 3 ms attack, 120 ms release, the makeup added back), so
//                     every note comes through at the same level and the quiet ones stop disappearing
//   9. SOFT CLIP      a safety ceiling: nothing changes under -6 dBFS, above it the peaks bend smoothly toward 0 dBFS
//                     instead of jumping past it (clipping a bass's peaks is itself a loudness trick); on by default
//  10. OUTPUT         level, after the ceiling
// Not here, and why: ducking under the kick needs the KICK's signal, which a pedal in a chain does not have (Frost
// Cab takes one input); use Frost Compressor's sidechain on the mixer for that.
//
// "Circuits are guides" (FrostSuite/SUITE.md): this is plain light DSP, biquads and a waveshaper, no circuit solve.
// Stereo: a stereo bass keeps its width above the crossover; MonoIn chains (Frost Cab's board, R == L) run once.
// No latency. Levels in full scale (1 = 0 dBFS), as the board carries them.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace basspresence {

using frost::Unit;
using Biquad = frost::Biquad;

// The knob table. Saved projects keep values by INDEX: only ever append (FrostSuite/SUITE.md rule 4).
inline constexpr frost::Param kParams[] = {
    {"Sub", -12, 6, 0, Unit::Decibels},                 // the clean band under the crossover
    {"Crossover", 60, 250, 120, Unit::Hertz},           // where SUB ends and the TOP band (growl, octave) starts
    {"Growl", 0, 100, 50, Unit::Percent},               // the parallel distorted copy, laid under the clean bass
    {"Drive", 0, 100, 55, Unit::Percent},               // how hard that copy is driven (more = more upper harmonics)
    {"Mud cut", 0, 100, 50, Unit::Percent},             // 0 .. -8 dB at 250 Hz
    {"Definition", 0, 9, 4, Unit::Decibels},            // bell at 900 Hz
    {"Attack", 0, 9, 2, Unit::Decibels},                // bell at 2.8 kHz
    {"Octave up", 0, 100, 0, Unit::Percent},            // a second parallel copy an octave above
    {"Squash", 0, 100, 40, Unit::Percent},              // compressor amount (threshold 0 .. -30 dBFS, makeup added back)
    {"Output", -18, 18, 0, Unit::Decibels},
    {"Mono lows", 0, 1, 1, Unit::Switch},               // the SUB band the same in both speakers
    {"Soft clip", 0, 1, 1, Unit::Switch},               // the safety ceiling: peaks bend toward 0 dBFS, nothing under -6 dBFS changes
};
enum { kSub = 0, kXover, kGrowl, kDrive, kMud, kDef, kAttack, kOctUp, kSquash, kOut, kMonoLows, kSoftClip, kNumParams };
static_assert(kNumParams == std::size(kParams), "one knob table");
inline constexpr frost::PedalInfo kInfo = {"Bass Presence", "BsPr", "BassPresence", kParams, std::size(kParams), frost::Io::Stereo};

// tuning (ours)
inline constexpr double kMudHz = 250, kMudQ = 0.9, kMudMaxDb = -8;
inline constexpr double kDefHz = 900, kDefQ = 1.0, kAtkHz = 2800, kAtkQ = 1.1;
inline constexpr double kGrowlInLP = 2500, kGrowlOutLP = 6000;
inline constexpr double kDriveRef = 0.18, kMaxNorm = 100;   // the clip is driven as if the bass sat at -15 dBFS rms (at most +40 dB)
inline double gHpHz(double xo) { return std::max(2 * xo, 200.0); }   // the growl copy keeps nothing under this (4-pole)
inline constexpr double kRatio = 4, kAtkMs = 3, kRelMs = 120, kMaxThreshDb = -30;
inline constexpr double kKnee = 0.5;               // the soft clip starts here (-6 dBFS) and never passes 2 x kKnee (0 dBFS)
inline double softClip(double x) { double a = std::fabs(x); return a <= kKnee ? x : std::copysign(kKnee + kKnee * std::tanh((a - kKnee) / kKnee), x); }
inline constexpr double kMaxMatch = 4;              // the match never lifts a copy more than 12 dB (a note's first cycles)
inline constexpr double kMatchMs = 300;            // the parallel copies' level match: slow, so it follows the bass's level, not each cycle

class Engine {
public:
    Engine() { for (int k = 0; k < kNumParams; k++) val[k] = kParams[k].def; }
    void prepare(double sampleRate, int /*maxBlock*/) { fs = sampleRate; dirty = true; design(); reset(); }
    void reset() {
        for (auto &c : ch) c = Chan{};
        design();
        env = 0; gr = 1;
    }
    void set(int id, float v) { if (id >= 0 && id < kNumParams && val[id] != v) { val[id] = v; dirty = true; } }
    int latency() const { return 0; }
    double tail() const { return 0.3; }   // the compressor lets go, the level match settles

    void process(float *L, float *R, int n) {
        if (dirty) design();
        const bool stereo = R != L;
        for (int i = 0; i < n; i++) {
            double xl = L[i], xr = stereo ? R[i] : xl;
            double sl, tl, fl, sr_, tr, fr;
            ch[0].split(xl, sl, tl, fl);
            if (stereo) ch[1].split(xr, sr_, tr, fr); else { sr_ = sl; tr = tl; fr = fl; }
            if (monoLows && stereo) { double m = 0.5 * (sl + sr_); sl = sr_ = m; }
            double yl = ch[0].rest(sl, tl, fl, *this);
            double yr = stereo ? ch[1].rest(sr_, tr, fr, *this) : yl;
            // the compressor, linked: one gain for both sides
            double lvl = std::max(std::fabs(yl), std::fabs(yr));
            double e2 = lvl * lvl;
            env += (e2 > env ? aAtk : aRel) * (e2 - env);
            double db = 10 * std::log10(env + 1e-12);
            double over = db - threshDb;
            double target = over > 0 ? std::pow(10.0, -(over * (1 - 1 / kRatio)) / 20) : 1.0;
            gr = target;
            double g = gr * makeup;
            yl *= g; yr *= g;
            if (clip) { yl = softClip(yl); yr = softClip(yr); }
            L[i] = (float)(yl * outGain);
            if (stereo) R[i] = (float)(yr * outGain);
        }
    }

    // for the test: what the knobs work out to
    double threshold() const { return threshDb; }

private:
    struct Chan {
        Biquad mud, lp1, lp2, hp1, hp2, gIn, gHp, gHp2, gOut, oBp, oHp, def, atk;
        double eClean = 0, eGrowl = 0, eOct = 0, eFull = 0;
        void split(double x, double &sub, double &top, double &full) {
            x = full = mud.run(x);
            sub = lp2.run(lp1.run(x));
            top = hp2.run(hp1.run(x));
        }
        double rest(double sub, double top, double full, const Engine &e) {
            double clean = e.subGain * sub + top;
            // GROWL: the whole bass, band-limited, driven into a lopsided soft clip, its OWN low end cut away after the
            // clip (so the sub stays the clean one), cleaned up, level-matched
            double g = 0, o = 0;
            if (e.growl > 0) {
                eFull += e.aMatch * (full * full - eFull);
                double norm = std::min(kMaxNorm, kDriveRef / (std::sqrt(eFull) + 1e-9));   // DRIVE means the same at any level
                double d = gIn.run(full) * e.preGain * norm;
                double s = std::tanh(d + 0.25) - std::tanh(0.25);          // the bias makes even harmonics too
                g = gOut.run(gHp2.run(gHp.run(s)));
            }
            if (e.octUp > 0) o = oHp.run(std::fabs(oBp.run(full)));          // full-wave: twice the frequency
            const double a = e.aMatch;
            eClean += a * (clean * clean - eClean);
            eGrowl += a * (g * g - eGrowl);
            eOct += a * (o * o - eOct);
            double ref = std::sqrt(eClean);
            double y = clean;
            if (e.growl > 0) y += e.growl * g * std::min(kMaxMatch, ref / (std::sqrt(eGrowl) + 1e-9));
            if (e.octUp > 0) y += e.octUp * o * std::min(kMaxMatch, ref / (std::sqrt(eOct) + 1e-9));
            return atk.run(def.run(y));
        }
    };

    void design() {
        dirty = false;
        double xo = std::clamp((double)val[kXover], 60.0, 250.0);
        for (auto &c : ch) {
            c.mud.peak(kMudHz, kMudQ, kMudMaxDb * val[kMud] / 100.0, fs);
            c.lp1.lowpass(xo, M_SQRT1_2, fs); c.lp2.lowpass(xo, M_SQRT1_2, fs);      // Linkwitz-Riley: two Butterworths
            c.hp1.highpass(xo, M_SQRT1_2, fs); c.hp2.highpass(xo, M_SQRT1_2, fs);
            c.gIn.lowpass(kGrowlInLP, M_SQRT1_2, fs);
            c.gHp.highpass(gHpHz(xo), M_SQRT1_2, fs); c.gHp2.highpass(gHpHz(xo), M_SQRT1_2, fs);   // after the clip: its low end and DC out
            c.gOut.lowpass(kGrowlOutLP, M_SQRT1_2, fs);
            c.oBp.lowpass(1200, M_SQRT1_2, fs);
            c.oHp.highpass(std::max(2 * xo, 150.0), M_SQRT1_2, fs);                     // the rectifier's DC and rumble out
            c.def.peak(kDefHz, kDefQ, val[kDef], fs);
            c.atk.peak(kAtkHz, kAtkQ, val[kAttack], fs);
        }
        subGain = std::pow(10.0, val[kSub] / 20.0);
        growl = val[kGrowl] / 100.0;
        preGain = std::pow(10.0, (36 * val[kDrive] / 100.0) / 20.0);                  // 0 .. +36 dB into the clip
        octUp = val[kOctUp] / 100.0;
        threshDb = kMaxThreshDb * val[kSquash] / 100.0;
        makeup = std::pow(10.0, (-threshDb * (1 - 1 / kRatio) * 0.5) / 20.0);         // half the most it can take off
        outGain = std::pow(10.0, val[kOut] / 20.0);
        monoLows = val[kMonoLows] >= 0.5f;
        clip = val[kSoftClip] >= 0.5f;
        aAtk = 1 - std::exp(-1.0 / (kAtkMs * 1e-3 * fs));
        aRel = 1 - std::exp(-1.0 / (kRelMs * 1e-3 * fs));
        aMatch = 1 - std::exp(-1.0 / (kMatchMs * 1e-3 * fs));
    }

    double fs = 48000;
    float val[kNumParams] = {};
    bool dirty = true, monoLows = true, clip = true;
    Chan ch[2];
    double subGain = 1, growl = 0, preGain = 1, octUp = 0, threshDb = 0, makeup = 1, outGain = 1;
    double aAtk = 0, aRel = 0, aMatch = 0, env = 0, gr = 1;
};

}  // namespace basspresence
