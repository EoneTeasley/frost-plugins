// FROST TRAP's drum kit: every drum made in code (no sample files needed), and a slot per drum for your own sample.
// Header-only, no plugin SDK: the AU (au/TrapAU.cpp), the offline tools and later the main Frost synth all include it.
// Lanes are in the order of tools/kit.mjs (KICK .. SHAKER, then the 808 lane). The 808 lane is played by the Frost 808
// engine (~/RiderProjects/LookAtMe/src/frost808.hpp, included by path, never copied), so there is one 808 in the suite.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>
#include <algorithm>
#include "../../LookAtMe/src/frost808.hpp"
#include "../../FrostSuite/kit/saw.hpp"           // frost::sawJump: the suite's one rounded jump (polyBLEP)

namespace trap {

enum Lane { kKick, kSnare, kClap, kRim, kHat, kOpenHat, kCowbell, kCrash, kRide, kTomLo, kTomHi, kSnap, kShaker, k808, kNumLanes };
constexpr int kNumDrums = k808;              // lanes this kit sounds
constexpr double kPi = 3.14159265358979323846;

struct LaneKnobs { double tune = 0, decay = 1, level = 0.8, pan = 0.5, drive = 0; int type = 0; };   // tune in semitones, decay a multiplier, pan 0..1, type: kDrumTypes

// The made-in-code sounds each drum can be (the SOUND box in the window steps through these, then FL's samples).
// Type 0 is each drum's first sound; new types only ever go on the END of a list (a saved project keeps its number).
struct DrumTypes { int n; const char *names[4]; };
constexpr DrumTypes kDrumTypes[13] = {
    {4, {"BOOM", "PUNCH", "HARD", "SUB"}},        // kick
    {4, {"TRAP", "TIGHT", "FAT", "LO-FI"}},       // snare
    {3, {"CLASSIC", "TIGHT", "BIG"}},             // clap
    {2, {"KNOCK", "WOOD"}},                       // rim
    {4, {"808", "BRIGHT", "DARK", "NOISE"}},      // closed hat
    {4, {"808", "BRIGHT", "DARK", "NOISE"}},      // open hat
    {1, {"808"}},                                 // cowbell
    {4, {"808", "BRIGHT", "DARK", "NOISE"}},      // crash
    {1, {"808"}},                                 // ride
    {1, {"808"}}, {1, {"808"}},                   // toms
    {1, {"808"}},                                 // snap
    {1, {"808"}},                                 // shaker
};

// ---------------------------------------------------------------- small parts
struct Noise { uint32_t s = 0x9E3779B9u; double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (int32_t)s * (1.0 / 2147483648.0); } };

struct SVF {                                 // Simper's trapezoidal state-variable filter
    double a1 = 0, a2 = 0, a3 = 0, k = 1, ic1 = 0, ic2 = 0, lo = 0, bp = 0, hi = 0;
    void set(double fc, double q, double sr) {
        fc = std::min(fc, sr * 0.45); double g = std::tan(kPi * fc / sr); k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    double run(double v0) {
        double v3 = v0 - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; lo = v2; bp = v1; hi = v0 - k * v1 - v2; return lo;
    }
    void reset() { ic1 = ic2 = 0; }
};

// A square's two jumps are rounded by frost::sawJump (FrostSuite/kit/saw.hpp), which removes their aliasing. Until
// 2026-11-25 this file kept its own copy, blep(); with sawJump, all 166 patterns and the kit reel render byte for byte the same.
struct Square {
    double ph = 0;
    double run(double hz, double sr) {
        double dt = std::min(0.49, hz / sr), v = ph < 0.5 ? 1.0 : -1.0;
        v += frost::sawJump(ph, dt); double t2 = ph + 0.5; if (t2 >= 1) t2 -= 1; v -= frost::sawJump(t2, dt);
        ph += dt; if (ph >= 1) ph -= 1; return v;
    }
};

// The six detuned squares of a 1980s drum machine's cymbals, which is where the classic trap hat comes from.
constexpr double kMetal[6] = {205.3, 304.4, 369.6, 522.7, 540.0, 800.0};
constexpr double kRideMetal[6] = {311.0, 457.0, 588.0, 711.0, 868.0, 1034.0};

// A sample you dropped on a drum: mono floats at their own rate.
struct Sample { std::vector<float> data; double rate = 44100; };

// ---------------------------------------------------------------- one sounding drum hit
struct Voice {
    int lane = -1, type = 0; double t = 0, amp = 0, pitch = 1, decay = 1, fade = 1, fadeStep = 0; bool on = false;
    double ph = 0, ph2 = 0, pos = 0; Square sq[6]; SVF f1, f2, f3; Noise nz;
    const Sample *smp = nullptr;
    double hold = 0; int holdN = 0;            // LO-FI: the noise held between its slow samples

    void start(int l, double vel, double semis, double dec, const Sample *s, uint32_t seed, int ty = 0) {
        lane = l; type = std::max(0, std::min(kDrumTypes[l].n - 1, ty)); hold = 0; holdN = 0; t = 0; ph = ph2 = 0; pos = 0; on = true; fade = 1; fadeStep = 0;
        amp = 0.12 + 0.88 * std::pow(vel, 1.4); pitch = std::pow(2.0, semis / 12.0); decay = std::max(0.05, dec); smp = s;
        f1.reset(); f2.reset(); f3.reset(); nz.s = seed | 1;
        for (int i = 0; i < 6; i++) sq[i].ph = (seed >> (i * 5) & 31) / 32.0;   // the squares start apart, as free-running ones are
    }
    void choke(double sr) { fadeStep = 1.0 / (0.004 * sr); }                   // gone in 4 ms (an open hat when the closed one hits)

    double run(double sr) {
        if (!on) return 0;
        double dt = 1.0 / sr, v = smp && !smp->data.empty() ? sampled(sr) : synth(sr);
        t += dt;
        if (fadeStep > 0) { fade -= fadeStep; if (fade <= 0) { on = false; return 0; } }
        if (t > 0.05 && t > maxLen()) on = false;
        return v * amp * fade;
    }
    double maxLen() const {
        static const double len[kNumDrums] = {1.4, 0.8, 0.9, 0.3, 0.4, 1.6, 1.2, 4.5, 3.5, 1.5, 1.4, 0.4, 0.5};
        return smp && !smp->data.empty() ? 1e9 : len[lane] * decay;
    }
    double sampled(double sr) {
        const auto &d = smp->data; double step = smp->rate / sr * pitch;
        size_t i = (size_t)pos; if (i + 1 >= d.size()) { on = false; return 0; }
        double f = pos - i, v = d[i] + (d[i + 1] - d[i]) * f; pos += step;
        if (decay < 0.999) v *= std::exp(-t / (decay * 0.5 * d.size() / smp->rate));   // DECAY shortens a sample; it never lengthens it
        return v;
    }
    double env(double tau) const { return std::exp(-t / (tau * decay)); }

    double synth(double sr) {
        const double dt = 1.0 / sr;
        switch (lane) {
        case kKick: {                        // a sine diving from a click to a low thump, pushed into a little tape-like round-off
            //                         BOOM   PUNCH  HARD   SUB
            static const double base[] = {46,    52,    48,    41},  sweep[] = {190, 260, 220, 90}, sweepT[] = {0.028, 0.016, 0.022, 0.04},
                                bodyT[] = {0.42,  0.16,  0.35,  0.9}, clickA[] = {0.5, 0.9, 0.6, 0.0}, drive[] = {1.8, 2.4, 5.0, 1.2}, out[] = {0.95, 0.95, 0.85, 0.95},
                                attack[] = {0.0006, 0.0004, 0.0005, 0.002};
            const int y = type;
            double f = base[y] * pitch + sweep[y] * pitch * std::exp(-t / sweepT[y]);
            ph += f * dt; if (ph >= 1) ph -= 1;
            double body = std::sin(2 * kPi * ph) * env(bodyT[y]) * (1 - std::exp(-t / attack[y]));
            if (t < 0.0001) f1.set(2500, 0.7, sr);
            f1.run(nz.next()); double click = f1.hi * std::exp(-t / 0.0025) * clickA[y];
            return std::tanh(drive[y] * (body + click)) * out[y];
        }
        case kSnare: {                       // two drum-skin tones that drop a little, under a crack of bright noise
            //                          TRAP   TIGHT  FAT    LO-FI
            static const double fr[] = {185,   240,   160,   185},  toneT[] = {0.10, 0.06, 0.16, 0.10}, noiseT[] = {0.16, 0.08, 0.24, 0.14},
                                hp[] = {1400,  2000,  1100,  1400}, lp[] = {7000, 9000, 5000, 4500};
            const int y = type;
            double f = fr[y] * pitch * (1 + 0.45 * std::exp(-t / 0.012));
            ph += f * dt; ph2 += 1.78 * f * dt; ph -= std::floor(ph); ph2 -= std::floor(ph2);
            double tone = 0.55 * std::sin(2 * kPi * ph) * env(toneT[y]) + 0.3 * std::sin(2 * kPi * ph2) * env(toneT[y] * 0.6);
            if (t < 0.0001) { f1.set(hp[y] * pitch, 0.6, sr); f2.set(lp[y] * pitch, 0.7, sr); }
            double n = nz.next();
            if (y == 3) { if (holdN-- <= 0) { hold = n; holdN = (int)(sr / 9000); } n = hold; }      // LO-FI: noise at 9 kHz, held
            f1.run(n); f2.run(f1.hi);
            double noise = f2.lo * env(noiseT[y]) * 1.3;
            double v = std::tanh(1.4 * (tone + noise));
            if (y == 3) v = std::round(v * 12) / 12;                                                  // and only 25 steps of loudness
            return v;
        }
        case kClap: {                        // four quick slaps of hands, then the room ringing after them
            //                            CLASSIC TIGHT  BIG
            static const int slaps[] = {4, 3, 5}; static const double gap[] = {0.0095, 0.007, 0.012}, room[] = {0.20, 0.07, 0.45}, band[] = {1150, 1400, 900};
            const int y = type;
            if (t < 0.0001) { f1.set(band[y] * pitch, 1.8, sr); f2.set(650 * pitch, 0.7, sr); }
            double n = nz.next(); f1.run(n); f2.run(f1.bp);
            double e = 0, last = (slaps[y] - 1) * gap[y];
            for (int i = 0; i < slaps[y]; i++) { double s = t - i * gap[y]; if (s >= 0) e = std::max(e, std::exp(-s / 0.0065)); }
            if (t > last) e = std::max(e, 0.75 * std::exp(-(t - last) / (room[y] * decay)));
            return std::tanh(2.4 * f2.hi * e);
        }
        case kRim: {                         // a stick on the rim: a hard knock with a high ring
            const bool wood = type == 1;     // WOOD: a block of wood, lower and drier
            double f = (wood ? 900 : 1720) * pitch; ph += f * dt; ph -= std::floor(ph); ph2 += (wood ? 0.45 : 0.29) * f * dt; ph2 -= std::floor(ph2);
            if (t < 0.0001) f1.set((wood ? 1500 : 3200) * pitch, 2, sr);
            f1.run(nz.next());
            return std::tanh(1.5 * ((0.6 * std::sin(2 * kPi * ph) + 0.5 * std::sin(2 * kPi * ph2)) * env(wood ? 0.04 : 0.022) + f1.bp * env(0.008)));
        }
        case kHat: case kOpenHat: case kCrash: {   // six squares beating against each other, the top kept, the bottom cut
            // 808, BRIGHT (higher, shorter), DARK (lower), NOISE (hiss instead of the squares)
            static const double colour[] = {1.0, 1.3, 0.68, 1.0}, length[] = {1.0, 0.8, 1.1, 0.9};
            const int y = type;
            const double *fr = kMetal; double m = 0;
            for (int i = 0; i < 6; i++) m += sq[i].run(fr[i] * pitch * (lane == kCrash ? 1.47 : 1.0), sr);
            if (y == 3) m = 6 * 0.9 * nz.next();
            if (t < 0.0001) {
                double c = (lane == kCrash ? 5200 : 9500) * colour[y];
                double bend = std::pow(pitch, 0.85);           // a hat slid down a long way goes darker, not just lower
                f1.set(c * bend, lane == kCrash ? 0.8 : 1.2, sr); f2.set((lane == kCrash ? 3800 : 6800) * colour[y] * bend, 0.7, sr);
            }
            f1.run(m / 6 + (lane == kCrash ? 0.45 * nz.next() : 0.08 * nz.next())); f2.run(f1.bp);
            double tau = (lane == kHat ? 0.045 : lane == kOpenHat ? 0.34 : 1.3) * length[y];
            double e = lane == kCrash ? env(tau) * (1 - std::exp(-t / 0.002)) : env(tau);
            return f2.hi * e * (lane == kCrash ? 2.2 : 2.6);
        }
        case kRide: {
            double m = 0; for (int i = 0; i < 6; i++) m += sq[i].run(kRideMetal[i] * pitch, sr);
            ph += 3150 * pitch * dt; ph -= std::floor(ph);
            if (t < 0.0001) { f1.set(6200 * pitch, 0.9, sr); f2.set(3000 * pitch, 0.7, sr); }
            f1.run(m / 6); f2.run(f1.bp);
            return (f2.hi * env(0.9) * 1.8 + 0.25 * std::sin(2 * kPi * ph) * env(0.5));
        }
        case kCowbell: {                     // two squares a fifth-ish apart through a narrow band: the Memphis bell
            double m = sq[0].run(540 * pitch, sr) + sq[1].run(800 * pitch, sr);
            if (t < 0.0001) { f1.set(1650 * pitch, 1.6, sr); f2.set(500 * pitch, 0.7, sr); }
            f1.run(m * 0.5); f2.run(f1.bp);
            double e = 0.55 * std::exp(-t / 0.012) + 0.45 * env(0.22);
            return std::tanh(1.6 * f2.hi * e);
        }
        case kTomLo: case kTomHi: {
            double base = (lane == kTomLo ? 98 : 158) * pitch, f = base * (1 + 0.6 * std::exp(-t / 0.035));
            ph += f * dt; ph -= std::floor(ph);
            if (t < 0.0001) f1.set(1800, 0.7, sr);
            f1.run(nz.next());
            return std::tanh(1.3 * (std::sin(2 * kPi * ph) * env(0.30) + 0.25 * f1.lo * env(0.02)));
        }
        case kSnap: {                        // a finger snap: two clicks close together in a bright band
            if (t < 0.0001) { f1.set(2300 * pitch, 3.2, sr); }
            f1.run(nz.next());
            double e = std::exp(-t / 0.035) + (t > 0.004 ? 0.8 * std::exp(-(t - 0.004) / (0.05 * decay)) : 0);
            return std::tanh(3.0 * f1.bp * e * (t < 0.0012 ? t / 0.0012 : 1));
        }
        case kShaker: {
            if (t < 0.0001) { f1.set(5200 * pitch, 0.7, sr); f2.set(9000 * pitch, 1.2, sr); }
            f1.run(nz.next()); f2.run(f1.hi);
            double a = t < 0.009 ? t / 0.009 : std::exp(-(t - 0.009) / (0.065 * decay));
            return f2.bp * a * 2.4;
        }
        default: return 0;
        }
    }
};

// ---------------------------------------------------------------- the kit: hits in, stereo out
struct Kit {
    static constexpr int kPerLane = 3;
    double sr = 48000;
    LaneKnobs knobs[kNumLanes];
    double master = 0.65, drive = 0;         // drive 0..1: the whole kit pushed into a soft clip
    Voice voices[kNumDrums][kPerLane]; int nextVoice[kNumDrums] = {};
    const Sample *samples[kNumDrums] = {};  // owned by whoever loaded them; they must outlive the kit's use
    uint32_t seed = 12345;
    double meter[kNumLanes] = {};            // per-drum level for the window (peak, falls away)

    // the 808: one Frost 808 engine, a library sound from f808::kPresets, mono in the middle of both ears
    f808::Engine bass; int bassPreset = -1; double bassLevel = 0.6;
    // A record's own 808 (a rhythm taken from a record, 2026-11-23): one note cut from the record, repitched from the pitch it
    // was cut at (MIDI, fractional). While one is set it plays the 808 lane instead of the engine: one voice, a new note
    // fades the last out in 4 ms, a let-go fades in 30 ms.
    const Sample *bassSmp = nullptr; double bassSmpRoot = 0;
    double loopEnd = 0, loopLen = 0;   // a held note longer than the cut loops whole cycles of its steady end, as a sampler's sustain loop
    struct SampledBass { double pos = 0, step = 0, amp = 0, g = 1, gStep = 0; int note = -1; bool on = false; } sbv[2];   // [0] sounding, [1] fading
    void setBassSample(const Sample *s, double root) {
        if (s && s->data.empty()) s = nullptr;
        if (s != bassSmp) { sbv[0].on = sbv[1].on = false; if (!s) bass.allOff(); }
        bassSmp = s; bassSmpRoot = root; loopEnd = loopLen = 0;
        if (s) {
            double period = s->rate / (440.0 * std::pow(2.0, (root - 69) / 12.0)), end = s->data.size() - 0.06 * s->rate;   // before the cut's 30 ms fade
            double len = period * std::max(1.0, std::round(0.2 * s->rate / period));
            if (end - len > 0.3 * s->rate) { loopEnd = end; loopLen = len; }
        }
    }
    double sampledBass() {
        double out = 0;
        for (auto &v : sbv) {
            if (!v.on) continue;
            const auto &d = bassSmp->data;
            if (loopLen > 0 && v.pos >= loopEnd && v.gStep == 0) v.pos -= loopLen;     // still held: stay on the steady part
            size_t i = (size_t)v.pos;
            if (i + 1 >= d.size()) { v.on = false; continue; }
            double f = v.pos - i; out += (d[i] + (d[i + 1] - d[i]) * f) * v.amp * v.g; v.pos += v.step;
            if (v.gStep > 0) { v.g -= v.gStep; if (v.g <= 0) v.on = false; }
        }
        return out;
    }

    void prepare(double rate) { sr = rate; bass.prepare(rate); if (bassPreset < 0) setBassPreset(0); clear(); }
    void clear() { for (auto &l : voices) for (auto &v : l) v.on = false; seed = 12345; bass.clear(); sbv[0].on = sbv[1].on = false; }   // the same beat from a reset sounds the same every time
    void setBassPreset(int i) { i = std::max(0, std::min(f808::kNumPresets - 1, i)); if (i == bassPreset) return; bassPreset = i; f808::presetValues(i, bass.p); }
    void bassOn(int note, double vel) {
        if (vel <= 0) return;
        if (bassSmp) {
            if (sbv[0].on) { sbv[1] = sbv[0]; sbv[1].gStep = 1.0 / (0.004 * sr); }
            SampledBass &v = sbv[0]; v = SampledBass{}; v.on = true; v.note = note;
            v.step = bassSmp->rate / sr * std::pow(2.0, (note - bassSmpRoot) / 12.0); v.amp = vel * 127.0 / 110.0;   // the rhythms' 808 velocity 110 = as cut
            return;
        }
        bass.noteOn(note, (float)vel);
    }
    void bassOff(int note) { if (bassSmp) { if (sbv[0].on && sbv[0].note == note && sbv[0].gStep == 0) sbv[0].gStep = 1.0 / (0.03 * sr); return; } bass.noteOff(note); }
    void bassAllOff() { bass.allOff(); for (auto &v : sbv) if (v.on && v.gStep == 0) v.gStep = 1.0 / (0.004 * sr); }
    void setSample(int lane, const Sample *s) { if (lane >= 0 && lane < kNumDrums) samples[lane] = s; }

    // a hit: vel 0..1, extraSemis on top of the drum's TUNE (the hat strip's slides)
    void hit(int lane, double vel, double extraSemis = 0) {
        if (lane < 0 || lane >= kNumDrums || vel <= 0) return;
        if (lane == kHat) for (auto &v : voices[kOpenHat]) if (v.on) v.choke(sr);    // a closed hat shuts the open one
        Voice &v = voices[lane][nextVoice[lane]]; nextVoice[lane] = (nextVoice[lane] + 1) % kPerLane;
        seed = seed * 1664525u + 1013904223u;
        v.start(lane, vel, knobs[lane].tune + extraSemis, knobs[lane].decay, samples[lane], seed, knobs[lane].type);
    }

    void process(double &L, double &R) {
        L = R = 0;
        for (int l = 0; l < kNumDrums; l++) {
            double s = 0; for (auto &v : voices[l]) s += v.run(sr);
            const LaneKnobs &k = knobs[l];
            if (k.drive > 0) s = std::tanh(s * (1 + 6 * k.drive)) / std::tanh(1 + 6 * k.drive) * std::min(1.0, 1 + 6 * k.drive);
            s *= k.level;
            double a = std::fabs(s); meter[l] = a > meter[l] ? a : meter[l] * 0.99995;
            double p = std::min(1.0, std::max(0.0, k.pan)) * kPi * 0.5;   // equal power
            L += s * std::cos(p) * 1.4142; R += s * std::sin(p) * 1.4142;
        }
        L *= master * 0.7; R *= master * 0.7;
        if (drive > 0) { double g = 1 + 5 * drive, n = 1.0 / std::tanh(g); L = std::tanh(L * g) * n * 0.9; R = std::tanh(R * g) * n * 0.9; }
        // the 808 after the kit's drive (it has its own DRIVE), under MASTER
        double b = (bassSmp ? sampledBass() : bass.next()) * bassLevel;
        double a = std::fabs(b); meter[k808] = a > meter[k808] ? a : meter[k808] * 0.99995;
        b *= master; L += b; R += b;
    }
};

} // namespace trap
