// FROST PIANO's ORGAN: a tonewheel organ (Hammond B-3 / M-3 style), played by a row of src/pianos.hpp that names a
// Registration. Header-only, no SDK, no Objective-C; src/piano.hpp's Engine owns one and hands it the row's keys.
// Added 2026-11-24 for "Green Onions" (his words: "make a organ kit in another session as a plugin into our piano plugin").
//
// How a Hammond makes its sound, and how each part is done here:
//   - THE WHEELS: one motor turns 91 tone wheels, each a near-sine at a fixed pitch, ALL THE TIME. A key does not start
//     a note: it closes nine contacts onto nine busbars that are always singing. So two keys that share a wheel share its
//     phase (an octave doubled on two keys is one wheel, louder), and a key pressed in the middle of a wave starts in the
//     middle of it. Here the 91 wheels each keep one phase that runs on whether or not a key is down; a contact reads it.
//     Their pitches are the real organ's gear ratios (12 pairs of gears, one per note name; each octave up has twice the
//     teeth), so it is out of equal temperament by the same fractions of a cent as a real one (wheelHz below).
//   - THE DRAWBARS: nine per key, at 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' (the sub-octave, the fifth, the note,
//     and the harmonics above), each 0..8, every step about 3 dB. Wheels past either end of the generator fold back an
//     octave, as the organ's wiring does.
//   - THE CLICK: the nine contacts of a key do not close at the same instant (a few ms apart, different every press) and
//     each wheel starts mid-wave: that is the Hammond's key click. Added to it, a short burst of bright noise on every
//     key down and up, by the row's `click` (Hammer turns it up and down).
//   - PERCUSSION: the second or third harmonic struck and dying on a key down, single-trigger: it strikes only when no
//     other key is held, so legato lines do not re-strike it. With it on, the 1' drawbar is cut (its busbar is borrowed),
//     and at normal volume the drawbars drop 3 dB, as on a B-3.
//   - THE LESLIE: the suite's own Rotary Speaker, Leslie 122 cabinet (PedalCircuits/src/rotary.hpp, SUITE.md rule 1:
//     included, never copied). The mod wheel (CC 1) switches it slow/fast with the rotors' own spin-up and coast-down.
// Not built: the vibrato/chorus scanner (V1-3/C1-3), leakage between wheels, the drawbars as knobs in the window.
// Velocity changes nothing: a Hammond has none. process() and the key calls never allocate or lock.
#pragma once
#include "pianos.hpp"
#include "../../PedalCircuits/src/rotary.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace organ {

constexpr int kWheels = 91, kBars = 9;
// each drawbar's place, in semitones from the key: 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1'
constexpr int kFoot[kBars] = {-12, 7, 0, 12, 19, 24, 28, 31, 36};
constexpr double kTwoPi = 6.28318530717958647692;

// Wheel w (1..91: C1 = 32.7 Hz up to F#8): the motor turns 20 times a second, a gear pair per note name, 2 teeth on the
// lowest octave's wheels doubling each octave. The ratios are the organ's own (driving/driven teeth), C to B.
inline double wheelHz(int w) {
    static const double ratio[12] = {85.0 / 104, 71.0 / 82, 67.0 / 73, 105.0 / 108, 103.0 / 100, 84.0 / 77,
                                     74.0 / 64, 98.0 / 80, 96.0 / 74, 88.0 / 64, 67.0 / 46, 108.0 / 70};
    const int i = w - 1;
    return 20.0 * ratio[i % 12] * (double)(2 << (i / 12));
}
// the wheel a key's drawbar reads (MIDI 24 = C1 = wheel 1 at 8'), folded back an octave past either end
inline int wheelOf(int key, int bar) {
    int w = key - 23 + kFoot[bar];
    while (w < 1) w += 12;
    while (w > kWheels) w -= 12;
    return w;
}
// a drawbar at `level` (0..8): every step 3 dB, 8 = 1
inline float barGain(int level) { return level <= 0 ? 0.0f : (float)std::pow(10.0, -3.0 * (8 - level) / 20.0); }

class Organ {
public:
    enum { kChunk = 128, kTable = 4096, kContacts = kBars + 1 };   // the tenth contact of a key is its percussion
    static constexpr float kGain = 0.05f;        // a key with one drawbar at 8: about -26 dBFS before the case and trim
    static constexpr float kClick = 0.35f;       // the noise burst's size at click 1
    static constexpr double kBounceMs = 3.0, kWipeMs = 0.4, kClickMs = 2.0;

    // Off the audio thread.
    void prepare(double sampleRate) {
        sr = sampleRate;
        for (int w = 0; w < kWheels; w++) inc[w] = wheelHz(w + 1) / sr;
        // a tone wheel is near a sine: a little of the 2nd and 3rd from its teeth's shape
        for (int i = 0; i <= kTable; i++) { const double a = kTwoPi * i / kTable; table[i] = (float)(std::sin(a) + 0.02 * std::sin(2 * a) + 0.012 * std::sin(3 * a)); }
        bounce = std::max(1, (int)(kBounceMs * 0.001 * sr));
        wipe = (float)(1.0 / std::max(1.0, kWipeMs * 0.001 * sr));
        clickFall = (float)std::exp(-1.0 / (kClickMs * 0.001 * sr));
        hpK = (float)std::exp(-kTwoPi * 300 / sr); lpK = (float)std::exp(-kTwoPi * 5000 / sr);
        les.prepare(sr, kChunk);
        les.set(rotary::kCabinet, 1);   // Leslie 122/147
        reset();
    }
    // Everything cleared, wheel phases and the click's noise included: after it the organ renders as a fresh one.
    void reset() {
        for (auto &k : keys) k = Key{};
        for (int w = 0; w < kWheels; w++) phase[w] = std::fmod(w * 0.6180339887, 1.0);   // the wheels were never set in line
        held = 0; percEnv = 0; clickEnv = 0; hpZ = 0; lpZ = 0; rng = 0x6D2B79F5u;
        les.reset(); lesSpeed = -1; lesDrive = -1; fastWanted = -1;
    }
    void allOff() { for (auto &k : keys) k = Key{}; held = 0; percEnv = 0; }
    // the mod wheel: a Leslie on fast (true) or slow
    void fast(bool on) { fastWanted = on ? 1 : 0; }

    void noteOn(int key, const piano::Registration &r, float hammer) {
        if (key < 0 || key > 127) return;
        Key &k = keys[key];
        if (k.down) return;   // already held: its contacts are closed
        if (held == 0 && r.perc) percEnv = 1;   // single-trigger: struck only when no other key was down
        held++; k.down = true; k.active = true;
        for (auto &c : k.c) { c.target = 1; c.wait = (int)(next() % (unsigned)bounce); }
        clickEnv += clickOf(r, hammer);
    }
    void noteOff(int key, const piano::Registration &r, float hammer) {
        if (key < 0 || key > 127) return;
        Key &k = keys[key];
        if (!k.down) return;
        held = std::max(0, held - 1); k.down = false;
        for (auto &c : k.c) { c.target = 0; c.wait = (int)(next() % (unsigned)bounce); }
        clickEnv += 0.5f * clickOf(r, hammer);
    }
    int sounding() const { int n = 0; for (auto &k : keys) n += k.active; return n; }

    // m frames (m <= kChunk) ADDED to L and R; keyLevel[key] is raised to how open each key's contacts are
    void process(const piano::Registration &r, float *L, float *R, int m, float *keyLevel) {
        float x[kChunk]; std::fill(x, x + m, 0.0f);
        float level[kContacts];
        const bool loud = r.perc && !r.percSoft;
        for (int b = 0; b < kBars; b++) level[b] = barGain(r.bars[b]) * (loud ? 0.708f : 1.0f);
        if (r.perc) level[kBars - 1] = 0;   // percussion borrows the 1' busbar
        level[kBars] = r.perc ? (r.percSoft ? 0.5f : 1.0f) : 0.0f;
        const int percBar = r.perc == 2 ? 3 : 4;
        float penv[kChunk];
        const float pfall = (float)std::pow(10.0, -3.0 / ((r.percFast ? 1.0 : 4.0) * sr));
        for (int i = 0; i < m; i++) { penv[i] = percEnv; percEnv *= pfall; }
        if (percEnv < 1e-6f) percEnv = 0;
        for (int key = 0; key < 128; key++) {
            Key &k = keys[key]; if (!k.active) continue;
            float open = 0; bool busy = false;
            for (int b = 0; b < kContacts; b++) {
                Contact &c = k.c[b];
                const int w = wheelOf(key, b < kBars ? b : percBar) - 1;
                const float lvl = level[b] * kGain;
                double p = phase[w]; const double in = inc[w];
                float amp = c.amp; const float to = c.target; int wait = c.wait;
                for (int i = 0; i < m; i++) {
                    if (wait > 0) wait--;
                    else if (amp != to) amp = to > amp ? std::min(to, amp + wipe) : std::max(to, amp - wipe);
                    if (amp > 0 && lvl > 0) {
                        const double at = p * kTable; const int j = (int)at; const float t = (float)(at - j);
                        x[i] += amp * lvl * (b < kBars ? 1.0f : penv[i]) * (table[j] + t * (table[j + 1] - table[j]));
                    }
                    p += in; if (p >= 1) p -= 1;
                }
                c.amp = amp; c.wait = wait;
                open = std::max(open, amp);
                busy = busy || amp > 0 || to > 0 || wait > 0;
            }
            keyLevel[key] = std::max(keyLevel[key], 0.8f * open);
            if (!busy) k.active = false;
        }
        for (int w = 0; w < kWheels; w++) { phase[w] += inc[w] * m; phase[w] -= std::floor(phase[w]); }
        // the click's noise burst: white noise, 300 Hz to 5 kHz
        if (clickEnv > 1e-5f) {
            for (int i = 0; i < m; i++) {
                const float white = (float)(int32_t)next() * (1.0f / 2147483648.0f);
                lpZ = (1 - lpK) * white + lpK * lpZ;
                hpZ = (1 - hpK) * lpZ + hpK * hpZ;
                x[i] += kClick * kGain * clickEnv * (lpZ - hpZ);
                clickEnv *= clickFall;
            }
        } else clickEnv = 0;
        if (r.leslie > 0) {
            const int want = fastWanted >= 0 ? fastWanted : r.leslie == 2;
            if (want != lesSpeed) { les.set(rotary::kSpeed, (float)want); lesSpeed = want; }
            if (r.leslieDrive != lesDrive) { les.set(rotary::kDrive, r.leslieDrive); lesDrive = r.leslieDrive; }
            float l[kChunk], rr[kChunk];
            std::copy(x, x + m, l); std::copy(x, x + m, rr);
            les.process(l, rr, m);
            for (int i = 0; i < m; i++) { L[i] += l[i]; R[i] += rr[i]; }
        } else {
            for (int i = 0; i < m; i++) { L[i] += x[i]; R[i] += x[i]; }
        }
    }

private:
    struct Contact { float amp = 0, target = 0; int wait = 0; };
    struct Key { bool down = false, active = false; Contact c[kContacts]; };
    float clickOf(const piano::Registration &r, float hammer) const { return r.click * std::min(2.0f, std::max(0.0f, 1 + hammer)); }
    uint32_t next() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

    double sr = 48000;
    double inc[kWheels] = {}, phase[kWheels] = {};
    float table[kTable + 1] = {};
    Key keys[128];
    int held = 0, bounce = 1;
    float wipe = 1, percEnv = 0;
    float clickEnv = 0, clickFall = 0, hpK = 0, lpK = 0, hpZ = 0, lpZ = 0;
    uint32_t rng = 0x6D2B79F5u;
    rotary::Engine les;
    int lesSpeed = -1, fastWanted = -1; float lesDrive = -1;
};

}  // namespace organ
