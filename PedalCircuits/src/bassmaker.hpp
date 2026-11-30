// BASS MAKER: makes a guitar sound like a bass guitar. 2026-11-19, his ask: "the main thing i want out of the poly
// blue octave it to make my guitar sound like a bass so make a new pedal with what you learned from the poly blue but
// more for making a guitar sound like a bass".
//
// Not a copy of any real pedal: OUR design, built on the Poly Blue's digital octave engine (src/octaver.hpp), measured
// by tools/basstest.cpp. What a bass has that a guitar an octave down does not, and how each is made here:
//   1. the notes an octave lower      the octaver's -1 voice. ALL NOTES: every note played. ROOT: only the lowest
//                                     note that is being played and its own harmonics, so a strummed chord gives its
//                                     root, the note a bass player would play (see root() below; the octaver's own
//                                     MONO keeps ONE band, a bare sine that took 50-110 ms to move to a new note)
//   2. the hit of the note at once    the octaver's narrow bands take 20-60 ms to swell in on a low string, so the
//                                     ATTACK knob adds the guitar itself, low-passed at 320 Hz (no twang, just the
//                                     thump), which is there from the first millisecond and sits where a bass's strong
//                                     second harmonic sits
//   3. no string twang or pick zing   TONE: a 4-pole low-pass, 250 Hz - 4 kHz, after everything else
//   4. notes that hold their level    SUSTAIN: a compressor (a guitar string dies away faster than a bass string)
//   5. the growl of a driven bass amp GROWL: a soft, slightly lopsided clip before the tone filter
// GUITAR mixes the untouched guitar back in beside the bass (0 by default: bass only).
// No latency: nothing looks ahead. Works in volts like the other pedals (5.5 V at full scale in and out).
#pragma once
#include "octaver.hpp"
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace bassmaker {

// the suite's one Biquad (FrostSuite/kit/biquad.hpp): RBJ designs, transposed direct form II, the same arithmetic the
// Bass Maker's own copy had (its low-pass held the corner under 0.45 fs: hiFrac 0.45), bit for bit (basstest)
using Biquad = frost::Biquad;

// the sound, one sample at a time (full scale = 1); Engine below is the suite's pedal shape around it
struct Core {
    pedals::Octaver oct;
    double fs = 48000, volts = 5.5;                  // guitar volts at 0 dBFS (in and out), as the other pedals
    // the knobs, 0..1
    double bass = 1, guitar = 0, tone = 0.5, attack = 0.5, sustain = 0.5, growl = 0.2, level = 0.8;
    bool root = false;                               // false = ALL NOTES, true = ROOT (a chord gives its lowest note)
    // tuning (ours, measured by tools/basstest.cpp)
    static constexpr double kLo = 60, kHi = 3000;    // octaver bands: a guitar's notes and the harmonics a bass keeps
    static constexpr double kBodyHz = 320;           // the ATTACK path's low-pass
    static constexpr double kRef = 0.10, kThresh = 0.012;   // compressor: unity level, threshold (full scale = 1)
    double octGain = 1.057;                           // level trim of the -1 voice for this band range (basstest sines)

    Biquad body[2], toneLP[2], hp, dcBlock;
    double env = 0, gSm = 1, toneNow = -1;
    // ROOT: per band, last look's loudness, is the band being driven (not just ringing out), and its share 0..1
    std::vector<double> prevEnv, mask, freeDecay; std::vector<char> driven; std::vector<double> target;
    int tick = 0, rootBand = -1, cand = -1, candN = 0;
    static constexpr int kEvery = 16;
    double atk = 0, rel = 0, gA = 0;

    void prepare(double rate) {
        fs = rate;
        oct.lo = kLo; oct.hi = kHi; oct.mono = false; oct.prepare(fs);
        size_t nb = (size_t)oct.n(); prevEnv.assign(nb, 0); mask.assign(nb, 1); target.assign(nb, 1); driven.assign(nb, 0); freeDecay.assign(nb, 1);
        for (size_t k = 0; k < nb; k++) freeDecay[k] = std::pow(oct.rr[k], kEvery);   // a band left alone falls by this every look
        body[0].lowpass(kBodyHz, 0.541, fs, 1, 0.45); body[1].lowpass(kBodyHz, 1.307, fs, 1, 0.45);   // 4-pole Butterworth
        hp.highpass(28, 0.707, fs); dcBlock.highpass(12, 0.707, fs);
        atk = 1 - std::exp(-1.0 / (0.003 * fs)); rel = 1 - std::exp(-1.0 / (0.180 * fs)); gA = 1 - std::exp(-1.0 / (0.004 * fs));
        toneNow = -1; setTone();
        clear();
    }
    void clear() {
        oct.clear(); for (auto &b : body) b.reset(); for (auto &b : toneLP) b.reset(); hp.reset(); dcBlock.reset();
        env = 0; gSm = 1; tick = 0; rootBand = cand = -1; candN = 0;
        std::fill(prevEnv.begin(), prevEnv.end(), 0.0); std::fill(mask.begin(), mask.end(), 1.0); std::fill(target.begin(), target.end(), 1.0);
    }
    // ROOT, every kEvery samples: find the lowest note that is being PLAYED and keep only its bands.
    //  - A band whose loudness falls as fast as its own filter rings out is not being played any more (the string
    //    was stopped or re-fretted; a sounding string dies 5-50 times slower): it cannot be the root. Without this the
    //    last note's ring held the root for 50-110 ms after every move up the neck.
    //  - The root is the lowest driven band that is a local peak and at least a quarter of the loudest driven band; a
    //    quieter driven peak an octave under it is the note itself (a low string's fundamental is often weaker).
    //  - The bands kept are those at the root's harmonics (its measured pitch x 1, 2, 3 ...). With no root found
    //    (silence, the first milliseconds of a note) every band is kept, so the sound never drops out.
    void findRoot() {
        const int n = oct.n(); double mx = 0;
        for (int k = 0; k < n; k++) {
            double e = oct.env[k], was = prevEnv[k]; prevEnv[k] = e;
            driven[k] = e > pedals::Octaver::kGateV && (was <= 0 || e / was > std::sqrt(freeDecay[k]));
            if (driven[k]) mx = std::max(mx, e);
        }
        int c = -1;
        if (mx > pedals::Octaver::kGateV)
            for (int k = 0; k < n; k++) if (driven[k] && oct.own[k] == k && oct.env[k] > 0.25 * mx) { c = k; break; }
        if (c >= 0) {
            int o = (int)std::lround(oct.perOct);
            for (int j = std::max(0, c - o - 1); j <= c - o + 1 && j < n; j++)
                if (j >= 0 && driven[j] && oct.own[j] == j && oct.env[j] > 0.05 * mx) { c = j; break; }
        }
        if (c < 0) { rootBand = -1; cand = -1; candN = 0; }
        else if (rootBand < 0 || std::abs(c - rootBand) <= 1) { rootBand = c; cand = -1; candN = 0; }
        else if (c == cand) { if (++candN >= 3) { rootBand = c; cand = -1; candN = 0; } }
        else { cand = c; candN = 1; }
        if (rootBand < 0) std::fill(target.begin(), target.end(), 1.0);
        else {
            const double fb = oct.f[rootBand];
            double w = std::atan2(oct.psi[rootBand], oct.psr[rootBand]), f0 = w > 0 ? w * fs / (2 * M_PI) : fb;
            if (f0 < 0.9 * fb || f0 > 1.1 * fb) f0 = fb;
            std::fill(target.begin(), target.end(), 0.0);
            for (int h = 1; h < 200; h++) {
                double pos = oct.perOct * std::log2(h * f0 / oct.f[0]); int a = (int)std::floor(pos);
                if (a >= n) break;
                if (a >= 0) target[a] = 1;
                if (a + 1 >= 0 && a + 1 < n) target[a + 1] = 1;
            }
        }
        for (int k = 0; k < n; k++) mask[k] += 0.10 * (target[k] - mask[k]);     // ~3 ms: no click when the root moves
    }
    double rootVoice() const {                        // the -1 voice from the kept bands only (as Octaver::process sums it)
        double s = 0; const double g2 = oct.gate2;
        for (int k = 0; k < oct.n(); k++) {
            if (mask[k] < 1e-4) continue;
            double e2 = oct.env[k] * oct.env[k]; s += mask[k] * oct.m[k] * e2 / (e2 + g2) * oct.hre[k];
        }
        return pedals::Octaver::kNorm[1] * s;
    }
    double toneHz() const { return 250.0 * std::pow(16.0, std::min(1.0, std::max(0.0, tone))); }   // 250 Hz .. 4 kHz
    void setTone() {
        if (tone == toneNow) return;
        toneNow = tone; double fc = toneHz();
        toneLP[0].lowpass(fc, 0.541, fs, 1, 0.45); toneLP[1].lowpass(fc, 1.307, fs, 1, 0.45);
    }
    static double taper(double k) { k = std::min(1.0, std::max(0.0, k)); return (std::pow(10.0, 2 * k) - 1) / 99.0; }   // audio pot

    // one sample, full scale = 1 in and out
    float process(float in) {
        setTone();
        double x = in, v = x * volts, s2, s1, u1, u2;
        oct.process(v, &s2, &s1, &u1, &u2);
        if (root) { if (++tick >= kEvery) { tick = 0; findRoot(); } s1 = rootVoice(); }
        double sub = octGain * s1 / volts;
        double thump = body[1].run(body[0].run(x));
        double b = 2.0 * taper(bass) * sub + 1.5 * taper(attack) * thump;        // bass at 100% ~ the guitar's loudness x2
        // SUSTAIN: feed-forward compressor, ratio 1:1 .. 8:1, with make-up so a note at kRef stays where it is;
        // under the threshold it turns into a 2:1 expander so hum and string noise are not lifted
        double a = std::fabs(b); env += (a > env ? atk : rel) * (a - env);
        double ratio = 1 + 7 * std::min(1.0, std::max(0.0, sustain)), slope = 1 / ratio - 1, g = 1;
        if (ratio > 1.001) {
            double mk = std::pow(kRef / kThresh, -slope);                        // gain at the threshold
            if (env > kThresh) g = mk * std::pow(env / kThresh, slope);
            else g = 1 + (mk - 1) * (env / kThresh);                             // fades back to 1 as it goes quiet
        }
        gSm += gA * (g - gSm); b *= gSm;
        // GROWL: soft clip with a little bias (even harmonics, like a tube stage), small-signal gain kept at 1
        double d = 1 + 9 * std::min(1.0, std::max(0.0, growl)); const double bias = 0.25, tb = std::tanh(bias);
        b = 0.30 * (std::tanh(d * b / 0.30 + bias) - tb) / (d * (1 - tb * tb));
        b = dcBlock.run(b);
        b = toneLP[1].run(toneLP[0].run(b));
        b = hp.run(b);
        double out = 2.0 * taper(level) * (b + taper(guitar) * 2.0 * x);
        return (float)out;
    }
    int latency() const { return 0; }
};

// ===================================================================================================== the suite pedal
// The knob table (FrostSuite/kit/pedal.hpp): the order au/bass_params.h had, so his saved projects keep their values.
using frost::Unit;
inline constexpr frost::Param kParams[] = {
    {"On", 0, 1, 1, Unit::Switch},                  // the footswitch: off = the guitar passes through untouched
    {"Bass", 0, 100, 100, Unit::Percent},           // level of the octave-down voice
    {"Guitar", 0, 100, 0, Unit::Percent},           // the untouched guitar mixed back in beside the bass (0 = bass only)
    {"Attack", 0, 100, 50, Unit::Percent},          // the low thump of the guitar itself at the start of each note
    {"Tone", 0, 100, 50, Unit::Percent},            // low-pass, 250 Hz .. 4 kHz
    {"Sustain", 0, 100, 50, Unit::Percent},         // compressor: holds a note's level up as the string dies
    {"Growl", 0, 100, 20, Unit::Percent},           // soft drive
    {"Level", 0, 100, 80, Unit::Percent},           // output level
    {"Chords play root", 0, 1, 0, Unit::Switch},    // 0 = ALL NOTES (every note played), 1 = ROOT (a chord gives its lowest note)
};
enum { kbOn = 0, kbBass, kbGuitar, kbAttack, kbTone, kbSustain, kbGrowl, kbLevel, kbRoot, kbNumParams };
static_assert(kbNumParams == std::size(kParams), "one knob table");
inline constexpr frost::PedalInfo kInfo = {"Bass Maker", "BsMk", "BassMaker", kParams, std::size(kParams), frost::Io::MonoIn};

class Engine {
public:
    // the knobs start at their defaults when the engine is made, NOT in prepare(): set() works any time (the pedal
    // contract), so a knob handed in before prepare() survives it (FrostCab/tools/cabtest.cpp 3c, 2026-11-24)
    Engine() { for (int k = 0; k < kbNumParams; k++) val[k] = kParams[k].def; }
    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate; core.prepare(fs);
        step = 1.0 / (0.010 * fs); reset();
    }
    void reset() { core.clear(); apply(); g = on ? 1 : 0; live = g > 0; }   // as fresh: the switch where it is, no fade
    void set(int id, float v) { if (id >= 0 && id < kbNumParams) val[id] = v; }
    int latency() const { return 0; }
    double tail() const { return 0.5; }               // the octave bands ring out, the compressor lets go
    void process(float *L, float *R, int n) {
        apply();
        for (int i = 0; i < n; i++) {
            // the footswitch: a 10 ms crossfade between the guitar and the pedal; while fully off the pedal is not
            // worked out at all, and it starts clean when it comes back
            const float s = L[i];
            g = on ? std::min(1.0, g + step) : std::max(0.0, g - step);
            if (g > 0) { if (!live) { core.clear(); live = true; } L[i] = (float)(s + g * (core.process(s) - s)); }
            else { live = false; L[i] = s; }
        }
        if (R != L) std::copy(L, L + n, R);
    }
    Core core;                                        // public for the test

private:
    double fs = 48000, val[kbNumParams] = {}, g = 1, step = 0; bool on = true, live = true;
    void apply() {
        on = val[kbOn] >= 0.5f;
        core.bass = val[kbBass] / 100.0; core.guitar = val[kbGuitar] / 100.0; core.attack = val[kbAttack] / 100.0;
        core.tone = val[kbTone] / 100.0; core.sustain = val[kbSustain] / 100.0; core.growl = val[kbGrowl] / 100.0;
        core.level = val[kbLevel] / 100.0; core.root = val[kbRoot] >= 0.5f;
    }
};

} // namespace bassmaker
