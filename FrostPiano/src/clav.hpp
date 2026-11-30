// FROST PIANO's CLAVINET: a Hohner Clavinet (D6 style), played by a row of src/pianos.hpp that names a Clavinet.
// Header-only, no SDK, no Objective-C; src/piano.hpp's Engine owns one and hands it the row's keys.
// Added 2026-11-25 for Stevie Wonder's "Maybe Your Baby" (his words: "can you model the bass and the piano ... in our
// plugins": the record's "piano" is a Clavinet).
//
// How a Clavinet makes its sound, and how each part is done here:
//   - THE STRING: under every key is a little anvil and over it one string. The key's TANGENT (a rubber-tipped pin)
//     presses the string onto the anvil: that both strikes it and frets it, so the string sounds from the anvil to the
//     bridge for as long as the key is down, and harder playing is a harder, shorter strike. Here a string is the
//     suite's one string loop (FrostSuite/kit/pluck_string.hpp: a delay line, a tuning all-pass, a low-pass that makes
//     it die; the sums that cut it to its note are src/loop.hpp), and the strike is a short push put in at the
//     string's END, where the tangent is (so the push has no echo of itself, as a pluck part-way along has).
//   - THE PICKUPS: two bar pickups, one over and one under the strings, at different places along them. A pickup hears
//     the wave on its way to the bridge and again, upside down, on its way back, so it is deaf to every harmonic that
//     has a still point under it: that comb is the nasal Clavinet tone. Each is two taps on the loop, a share of the
//     string's length apart; the row sets where each sits and how much of each is heard (opposite signs: out of phase).
//   - THE TONE ROCKERS: Soft, Medium, Treble, Brilliant, four bands side by side; the row says how far down each is.
//     Here the sound is cut into four at 500 Hz, 1.8 kHz and 5 kHz by first-order splits that add back to exactly what
//     went in, so all four down is the pickups' own sound and each rocker let up takes its band away. Those three
//     pitches are a GUIDE (no schematic was read): the row's case bands, fitted to a record, set the tone.
//   - LETTING GO: the far end of every string is woven through yarn. When the tangent leaves, the whole string is that
//     yarn's: the note stops in well under a tenth of a second, with a small cluck as the tangent comes away.
//   - THE MUTE SLIDER presses felt on the strings at the bridge: every note becomes a short pluck (the row's `mute`).
//   - A SECOND TAKE: records of the time doubled a part by playing it again; the row can sound every key twice, the
//     second a few cents off, a few milliseconds late and at its own level, each strike its own (seeded) amount.
//   - THE TWO SIDES: the row can lean the body right and the bite left through one first-order crossover (the way
//     "Maybe Your Baby" has it: splitDepth says how far), or leave the Clavinet in the middle.
// Not built: the strings' stiffness (overtones are exact), the pickups' slant across the keyboard (a pickup sits at the
// same share of every string), the pitch sag as a let-go string goes slack, a wah pedal.
// "Circuits are guides" (FrostSuite SUITE.md): nothing is solved per sample. process() and the key calls never
// allocate or lock.
#pragma once
#include "pianos.hpp"
#include "loop.hpp"
#include "../../FrostSuite/kit/pluck_string.hpp"   // frost::PluckString, the suite's one string loop (SUITE.md rule 6)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace clav {

constexpr int kLowKey = 29, kHighKey = 88;   // F1 .. E6: a Clavinet's sixty keys (the keys beyond them still sound)
constexpr int kLowest = 21, kHighest = 108;  // what it will play from a MIDI keyboard

// the knobs it reads (src/piano.hpp fills this from its own): each "x the row's own" sits at 1
struct Play {
    float outOfTune = 1;   // x how far off the second take is
    float ring = 1;        // x how long a held note rings
    float release = 1;     // x how long the yarn takes
    float tip = 0;         // -1 a softer tangent tip ... +1 a harder one
    float touch = 0.6f;    // 0 every strike the same ... 1 soft playing is far quieter
};

inline float within(float v, float lo, float hi) { return std::min(hi, std::max(lo, v)); }

class Clav {
public:
    enum { kVoices = 20, kChunk = 128, kTakes = 2, kLate = 512 };
    static constexpr float kStrike = 0.076f;    // the strike's size: with a row's trimDb at 0, ten keys at full force peak near -6 dBFS
    static constexpr double kTopHz = 3000;     // the pitch the row's topRing speaks of

    // Off the audio thread.
    void prepare(double sampleRate) {
        sr = sampleRate;
        const int need = (int)std::ceil(sr / piano::keyHz(kLowest) * 1.06) + 8;
        size = 1; while (size < need) size <<= 1;
        mask = size - 1;
        lines.assign((size_t)kVoices * kTakes * size, 0.0f);
        // the three pitches the four rockers' bands meet at (a guide: see the top of this file)
        cut[0] = 1 - (float)std::exp(-2 * piano::kPi * 500 / sr); cut[1] = 1 - (float)std::exp(-2 * piano::kPi * 1800 / sr); cut[2] = 1 - (float)std::exp(-2 * piano::kPi * 5000 / sr);
        reset();
    }
    // Everything a note or a filter remembers is cleared, the second take's dice included: after it the Clavinet
    // renders exactly as a fresh one (SUITE.md rule 3).
    void reset() {
        for (auto &v : voice) v = Voice{};
        std::fill(lines.begin(), lines.end(), 0.0f);
        band[0] = band[1] = band[2] = 0;
#ifndef CLAV_STALE_RESET_CONTROL   // (the reset check's failing control leaves the second take's dice where they were)
        rng = 0x1F123BB5u;
#endif
        clock = 0; low = 0; lateW = 0; std::fill(late, late + kLate, 0.0f);
    }
    void allOff() { for (auto &v : voice) v.key = -1; }
    int sounding() const { int n = 0; for (auto &v : voice) n += v.key >= 0; return n; }

    void noteOn(int key, int vel, const piano::Clavinet &c, const Play &k) {
        if (key < kLowest || key > kHighest || vel <= 0) return;
        Voice *v = nullptr;
        for (auto &x : voice) if (x.key == key) { v = &x; break; }
        const bool again = v != nullptr;                    // the same string, struck again while it sounds
        if (!v) for (auto &x : voice) if (x.key < 0) { v = &x; break; }
        if (!v) {   // all busy: the quietest key nobody is holding, else the quietest
            for (auto &x : voice) if (!x.held && (!v || x.level < v->level)) v = &x;
            if (!v) for (auto &x : voice) if (!v || x.level < v->level) v = &x;
        }
        const int slot = (int)(v - voice);
        if (!again) *v = Voice{};
        v->key = key; v->held = true; v->age = ++clock; v->quiet = 0;
        v->takes = c.secondDb > -60 ? 2 : 1;
#ifndef CLAV_FLAT_TOUCH_CONTROL   // (the velocity check's failing control: every strike as hard as the hardest)
        const float vn = std::min(1.0f, vel / 127.0f);
#else
        const float vn = 1;
#endif
        const double far = within(k.outOfTune, 0, 2);
        const double place = within((key - kLowKey) / (double)(kHighKey - kLowKey), 0, 1);
        for (int j = 0; j < v->takes; j++) {
            Take &t = v->t[j];
            frost::PluckString &q = t.s;
            if (!again || !q.line) { q = frost::PluckString{}; q.line = lines.data() + ((size_t)slot * kTakes + j) * size; std::memset(q.line, 0, size * sizeof(float)); t.level = t.light = 0; }
            t.hz = piano::keyHz(key) * (j ? std::pow(2.0, c.secondCents * far / 1200.0) : 1.0);
            const double w1 = 2 * piano::kPi * t.hz / sr, period = sr / t.hz;
            // how long it rings held: the row's two times joined over the keys (in log time), less with the mute on.
            // The loop's low-pass: the note itself falls 60 dB in that time, the sound at 3 kHz in topRing of it.
            const double ring = std::max(0.03, std::exp(std::log(std::max(0.05f, c.ringLow)) * (1 - place) + std::log(std::max(0.05f, c.ringHigh)) * place)
                                                   * within(k.ring, 0.25f, 2) * (1 - 0.92 * within(c.mute, 0, 1)));
            const double keep = std::pow(10.0, -3.0 / (t.hz * ring)), keepTop = std::pow(10.0, -3.0 / (t.hz * ring * within(c.topRing, 0.05f, 1)));
            const double wTop = std::min(std::max(2 * piano::kPi * kTopHz / sr, 2 * w1), 0.8 * piano::kPi);
            double lo = 0, hi = 0.98;
            for (int it = 0; it < 40; it++) { const double mid = 0.5 * (lo + hi); (piano::lossGain(mid, wTop) * keep > piano::lossGain(mid, w1) * keepTop ? lo : hi) = mid; }
            const double pole = 0.5 * (lo + hi);
            q.pole = (float)pole; t.at1 = (float)piano::lossGain(pole, w1);
            q.keep = (float)std::min(0.99995, keep / t.at1); q.gain = 1; t.to = 1;
            const double want = period - piano::lossDelay(pole, w1);
            const int whole = (int)std::floor(want - 0.25);
            t.ok = whole >= 2 && whole < size - 2;
            if (!t.ok) continue;   // a key this engine cannot sound at this rate
            q.fraction = frost::PluckString::AllPass; q.whole = whole; q.ap = (float)piano::tuningCoef(want - whole, w1);
#ifdef CLAV_TUNE_CONTROL   // (the tuning check's failing control: the loop cut to whole samples only)
            q.ap = 1;
#endif
            // the pickups: two taps each, this share of the string apart
            t.tapA = (float)std::max(1.0, within(c.placeA, 0.01f, 0.5f) * period); t.tapB = (float)std::max(1.0, within(c.placeB, 0.01f, 0.5f) * period);
            // the strike: a tangent slaps its string onto the anvil in well under a millisecond (0.07 to 0.9 ms here: a
            // longer push has a hole in its sound, at 1.9 kHz for 0.8 ms, where the record is at its brightest);
            // shorter for a harder tip and a harder key, never longer than half the note's own wave; the same
            // push whatever its length, and sized by the string's length so the keys come out about as loud as each other
            const double tip = within(c.tip + 0.5f * k.tip, 0, 1);
            const int len = std::max(2, (int)std::lround(std::min(0.45 * (1.5 - 1.1 * tip) * (1.4 - 0.8 * vn) * 0.001 * sr, 0.5 * period)));
            float amp = (float)(kStrike * std::pow(vn, 0.4f + 1.6f * within(k.touch, 0, 1)) * std::sqrt(period * 261.6 / sr) * (0.001 * sr) / len);
            int wait = 0;
            if (j) {   // the second take: its own lateness and its own force, a little different every strike
                wait = (int)(c.secondMs * 0.001 * sr * (0.35 + 0.65 * dice()));
                amp *= (float)(std::pow(10.0, c.secondDb / 20.0) * (0.9 + 0.2 * dice()));
            }
            // (at the string's end: no echo of the push; pulseAt counts up to 0 through the second take's lateness)
            q.push = amp; q.pulseLen = len; q.echo = 0; q.echoGain = 0; q.round = true; q.pulseAt = -wait;
            t.thunk = c.thunk * amp * 0.5f; t.thunkWait = wait; t.thunkLeft = (int)(0.004 * sr);
        }
    }
    void noteOff(int key, const piano::Clavinet &c, const Play &k) {
        if (key < 0 || key > 127) return;
        for (auto &v : voice) {
            if (v.key != key || !v.held) continue;
            v.held = false;
#ifdef CLAV_SNAP_CONTROL   // (the click check's failing control: a let-go string is emptied in one sample)
            for (int j = 0; j < v.takes; j++) if (v.t[j].s.line) { std::memset(v.t[j].s.line, 0, size * sizeof(float)); v.t[j].s.lp = v.t[j].s.apIn = v.t[j].s.apOut = 0; }
#endif
#ifndef CLAV_NO_YARN_CONTROL   // (the let-go check's failing control: a let-go string rings on as if held)
            const double secs = std::max(0.008, 0.001 * c.letGoMs * within(k.release, 0.2f, 4));
            for (int j = 0; j < v.takes; j++) {
                Take &t = v.t[j]; if (!t.ok) continue;
                // the yarn: the loop's gain glides down to what stops the note in `secs` (a step in it would tick)
                t.to = (float)std::min(1.0, std::pow(10.0, -3.0 / (t.hz * secs)) / t.at1 / t.s.keep);
                // the tangent coming away: a small push the other way, as big as the string is still loud
                t.s.push = -0.6f * within(c.cluck, 0, 1) * t.level; t.s.pulseLen = std::max(2, (int)(0.0007 * sr)); t.s.pulseAt = 0;
            }
#else
            (void)c; (void)k;
#endif
        }
    }

    // m frames (m <= kChunk) ADDED to L and R; keyLevel[key] is raised to how loud each key's string is
    void process(const piano::Clavinet &c, float *L, float *R, int m, float *keyLevel) {
        float x[kChunk]; std::fill(x, x + m, 0.0f);
        const float la = c.levelA, lb = c.levelB;
        const float glide = 1 - (float)std::exp(-1.0 / (0.002 * sr)), thunkFall = (float)std::exp(-1.0 / (0.0012 * sr));
        for (auto &v : voice) {
            if (v.key < 0) continue;
            float peak = 0, light = 0; bool busy = false;
            for (int j = 0; j < v.takes; j++) {
                Take &t = v.t[j]; if (!t.ok) continue;
                frost::PluckString &q = t.s; float *line = q.line;
                busy = busy || q.plucking() || t.thunkLeft > 0;
                const int ia = (int)t.tapA, ib = (int)t.tapB; const float fa = t.tapA - ia, fb = t.tapB - ib;
                const float to = t.to; float top = 0;
                for (int i = 0; i < m; i++) {
                    float now = q.step(mask, to, glide);
                    const int w = (q.w - 1) & mask;   // where step() wrote
                    if (t.thunkLeft > 0) {   // the tangent's knock on the anvil: a few ms of noise into the string
                        if (t.thunkWait > 0) t.thunkWait--;
                        else { now += t.thunk * ((float)(int32_t)hiss() * (1.0f / 2147483648.0f)); line[w] = now; t.thunk *= thunkFall; t.thunkLeft--; }
                    }
                    // each pickup: the wave now, less the wave as it was a share of the string ago
                    const float a = line[(w - ia) & mask] * (1 - fa) + line[(w - ia - 1) & mask] * fa;
                    const float b = line[(w - ib) & mask] * (1 - fb) + line[(w - ib - 1) & mask] * fb;
#ifndef CLAV_ONE_TAP_CONTROL
                    x[i] += la * (now - a) + lb * (now - b);
#else   // (the pickup check's failing control: a pickup that hears the wave once, so no harmonic is missing)
                    x[i] += la * now + lb * now; (void)a; (void)b;
#endif
                    top = std::max(top, std::fabs(now));
                }
                t.level = top; peak = std::max(peak, top);
                // (the key's light holds its level for 80 ms: a low string's push passes the reading point once a trip,
                // and its light flickered; the voice is still freed by the level as it is)
                t.light = std::max(top, t.light * (float)std::exp(-m / (0.08 * sr))); light = std::max(light, t.light);
            }
            v.level = peak; v.top = std::max(v.top, peak);
            // (a held key stays lit while its string still sounds at all: a Clavinet's low strings are quiet in the loop)
            keyLevel[v.key] = std::max(keyLevel[v.key], std::min(1.0f, (v.held && light > 1e-4f ? 0.35f : 0.0f) + light * 8));
            // rung out: 90 dB under its own loudest for two trips round the string, then the voice is free
            v.quiet = busy || peak >= std::max(1e-9f, v.top * 3e-5f) ? 0 : v.quiet + m;
            if (v.quiet > 2 * std::max(v.t[0].s.whole, v.t[1].s.whole) + 64) v.key = -1;
        }
        // the tone rockers, side by side
        const float ws = within(c.soft, 0, 1), wm = within(c.medium, 0, 1), wt = within(c.treble, 0, 1), wb = within(c.brilliant, 0, 1);
        // the two sides: the body right, the bite left (upside down, a moment late), or the middle
        const bool split = c.splitHz > 0 && c.splitDepth > 0;
        const float other = 1 - within(c.splitDepth, 0, 1);   // how much of the other half each side keeps
        const float cross = split ? 1 - (float)std::exp(-2 * piano::kPi * c.splitHz / sr) : 0;
        const float lateBy = (float)within(c.splitUs * 1e-6f * (float)sr, 0, kLate - 4); const int li = (int)lateBy; const float lf = lateBy - li;
        for (int i = 0; i < m; i++) {
            const float in = x[i];
            // (each band is what the one before left over, so the four add back to `in`)
            band[0] += cut[0] * (in - band[0]); const float r1 = in - band[0];
            band[1] += cut[1] * (r1 - band[1]); const float r2 = r1 - band[1];
            band[2] += cut[2] * (r2 - band[2]);
            const float y = ws * band[0] + wm * band[1] + wt * band[2] + wb * (r2 - band[2]);
            if (split) {
                low += cross * (y - low);
                const float body = low, bite = y - low;
                late[lateW] = bite + other * body;
                const float left = late[(lateW - li) & (kLate - 1)] * (1 - lf) + late[(lateW - li - 1) & (kLate - 1)] * lf;
                lateW = (lateW + 1) & (kLate - 1);
                R[i] += body + other * bite; L[i] -= left;
            } else { L[i] += 0.7071f * y; R[i] += 0.7071f * y; }
        }
    }

private:
    // one take of one key: the suite's string loop, what its let-go glides the loop's gain to, its two pickups' taps
    struct Take {
        frost::PluckString s; bool ok = false; double hz = 0;
        float to = 1, at1 = 1, tapA = 1, tapB = 1, level = 0, light = 0, thunk = 0; int thunkWait = 0, thunkLeft = 0;
    };
    struct Voice { int key = -1; bool held = false; unsigned long age = 0; int quiet = 0, takes = 1; float level = 0, top = 0; Take t[kTakes]; };
    uint32_t hiss() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    double dice() { return (hiss() >> 8) * (1.0 / 16777216.0); }

    double sr = 48000;
    int size = 4096, mask = 4095;
    std::vector<float> lines;
    Voice voice[kVoices];
    float cut[3] = {}, band[3] = {};
    uint32_t rng = 0x1F123BB5u; unsigned long clock = 0;
    float low = 0, late[kLate] = {}; int lateW = 0;
};

}  // namespace clav
