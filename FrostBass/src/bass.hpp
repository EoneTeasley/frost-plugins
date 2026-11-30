// FROST FUNK BASS's engine. Header-only, no SDK: the Audio Unit and the tools include it. WHICH sound is a row of sounds.hpp.
//   keys -> up to 8 plucked STRINGS (a delay line each, its length the note; a low-pass in the loop makes it die, the
//           top end first), a pure SUB tone under each and, if the sound asks, the OCTAVE above
//        -> ONE ENVELOPE FILTER for all of them, as a pedal is: every pluck throws a four-pole resonant low-pass open
//           as far as it was hard, and it then falls shut on its own time. (A pedal hears the string's level; here the
//           pluck itself opens it: a modelled string holds its level far longer than a real one's first snap, and a
//           follower on it never let the filter close: the first render stayed wide open.)
//        -> drive, the squeeze (Frost Compressor's own code), volume
// "Circuits are guides" (FrostSuite SUITE.md): the filter is a plain four-stage ladder worked out in closed form each
// sample, nothing is solved by iteration. process(), noteOn() and noteOff() never allocate or lock.
#pragma once
#include "sounds.hpp"
#include "../../FrostCompressor/src/frostcomp.hpp"   // frostcomp::Compressor, the squeeze (the same code, by path)
#include "../../FrostSuite/kit/pluck_string.hpp"   // frost::PluckString, the suite's one plucked string
#include "../../FrostSuite/kit/biquad.hpp"   // frost::BiquadF, the suite's one biquad: the middle bell
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace fbass {

constexpr double kTau = 6.283185307179586;
constexpr int kLowKey = 16, kHighKey = 84;   // E0 ... C6: a six-string bass and a little either side

struct Knobs {
    float volumeDb = 0;     // -36..+12
    float quack = 1;        // 0 no resonance, 1 the sound's own, 2 just short of whistling
    float sweep = 1;        // 0.25..2 x how far the filter opens (past 2 the top of hearing is reached and nothing more happens)
    float speed = 1;        // 0.25..4 x how fast it falls shut (2 = twice as fast)
    float bright = 0;       // -1 duller pluck ... +1 brighter
    float sub = 0;          // dB added to the sound's own sub
    float octave = 0;       // 0 the sound's own ... 1 the octave above as loud as the string
    float drive = 1;        // 0..2 x the sound's own
    float squeeze = 1;      // 0..2 x the sound's own
    float release = 0.08f;  // seconds for a let-go note to die
    float filter = 1;       // 0 the bare string ("effects off") ... 1 all of it through the envelope filter
    float middle = 0;       // -18..+12 dB added to the sound's own middle (the bell at 500 Hz): 0 the sound as it is
};

class Engine {
public:
    enum { kVoices = 8, kChunk = 64 };
    Knobs knobs;
    float keyLevel[128] = {};
    float cutoffNow = 0;    // where the filter stands, Hz: the window draws it
    float thumbTry = -1;    // tools only (render --thumb): a thumb length in ms to try instead of the sound's own; -1 the sound's
    float middleTry = 1;    // tools only (basstest, render --middle 0): 0 leaves the sound's middle cut out; anything else plays it

    void prepare(double sampleRate, int index = 0) {
        sr = sampleRate;
        size = 1; while (size < (int)(sr / keyHz(kLowKey) * 1.1) + 8) size <<= 1;
        lines.assign((size_t)kVoices * 2 * size, 0.0f);
        comp.prepare(sr, 2);
        cur = std::min(kNumSounds - 1, std::max(0, index));
        reset();
    }
    void setSound(int index) { index = std::min(kNumSounds - 1, std::max(0, index)); if (index != cur) { cur = index; reset(); } }
    int sound() const { return cur; }
    const Sound &row() const { return kSounds[cur]; }
    // everything a note or the filter remembers is cleared: after it the engine plays exactly as a fresh one
    void reset() {
        for (auto &v : voice) v = Voice{};
        std::fill(lines.begin(), lines.end(), 0.0f);
        for (float &s : stage) s = 0; follow = 0; opened = 0; opening = false; hp = 0; lowKeep = 0; clock = 0;
        for (float &k : keyLevel) k = 0;
        for (auto &q : pending) q = Pending{}; for (int &d : lateOf) d = 0; seed = 0x9E3779B9u; now = 0; lastOnAt = -1; lastWait = 0;
        squeezeFor(); comp.clear(); middleFor();
    }
    static double keyHz(int key) { return 440.0 * std::pow(2.0, (key - 69) / 12.0); }

    // A key: struck now, or (a sound with lateMs) a little later at random, as a hand lands off the grid. Its let-go is
    // held back by the same amount, so the note keeps its length.
    void noteOn(int key, int vel) {
        if (key < kLowKey || key > kHighKey) return;
        if (vel <= 0) { noteOff(key); return; }
        const float late = row().lateMs;
        if (late <= 0) { strike(key, vel); return; }
        // one lateness for every key struck at the same instant (a chord, or the three parts on one beat, which a hand
        // strikes as one): drawn from the instant itself, so copies of the plugin whose clocks started together agree
        if (now != lastOnAt) { uint32_t h = (uint32_t)(now * 2654435761u) ^ (uint32_t)(now >> 32); h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
                               lastWait = (int)((h >> 8) * (1.0f / 16777216.0f) * late * 0.001 * sr); lastOnAt = now; }
#ifndef FB_FLAM_CONTROL
        const int wait = lastWait;
#else   // the control build: the first try, a lateness drawn for every key, so a chord is smeared apart (tools/basstest must catch it)
        const int wait = (int)(rand01() * late * 0.001 * sr);
#endif
        lateOf[key] = wait;
        if (!queue(key, vel, wait)) strike(key, vel);
    }
    void noteOff(int key) {
        if (key >= 0 && key < 128 && lateOf[key] > 0) { if (queue(key, 0, lateOf[key])) return; }
        release(key);
    }

private:
    void strike(int key, int vel) {
        const Sound &s = row();
        Voice *v = nullptr;
        for (auto &x : voice) if (x.key == key) { v = &x; break; }
        if (!v) for (auto &x : voice) if (x.key < 0) { v = &x; break; }
        if (!v) { v = &voice[0]; for (auto &x : voice) if (x.level < v->level) v = &x; }   // all busy: the quietest
        const bool again = v->key == key;
        const int slot = (int)(v - voice);
        if (!again) { *v = Voice{}; std::memset(lines.data() + (size_t)slot * 2 * size, 0, 2 * size * sizeof(float)); }
        v->key = key; v->held = true; v->age = ++clock;
        // Life: no two strikes alike. How hard (up to +-3.5 dB), how bright, where along the string and a hair of
        // intonation, each drawn afresh (seeded, so a render is the same every time).
        const float l = std::min(1.0f, std::max(0.0f, s.life));
        const float uHard = l * rand11(), uBright = l * rand11(), uAt = l * rand11(), uTune = l * rand11(), uLoud = l * rand11();
        // (how hard mostly reaches the filter, and the squeeze levels what is left: so the note's own loudness is drawn
        // apart too, by kLoudDb, on THIS note only. A first try scaled the whole output, and every strike moved the notes
        // already ringing: a held low E stepped 4 dB on other keys' strikes, which the third review measured.)
        v->loud = l > 0 ? std::pow(10.0f, kLoudDb * uLoud / 20) : 1.0f; if (!again) v->loudNow = v->loud;
#ifdef FB_LOUD_CONTROL   // the control build: the first try, every ringing note takes the new strike's loudness (tools/basstest must catch it)
        for (auto &x : voice) x.loud = v->loud;
#endif
        const float vn = std::min(1.0f, vel / 127.0f), force = std::pow(vn, 1.3f) * std::pow(10.0f, 3.5f * uHard / 20);
        const double hz = keyHz(key) * std::pow(2.0, 4.0 * uTune / 1200);
        const float brightness = std::min(1.0f, std::max(0.0f, brightnessOf(s, knobs.bright) + 0.4f * uBright));
        for (int o = 0; o < 2; o++) {   // the string, and the octave above it
            Str &st = v->s[o]; const double f = hz * (o ? 2 : 1), period = sr / f;
            st.line = lines.data() + ((size_t)slot * 2 + o) * size;
            // how it dies: per trip round the string, so that the note falls 60 dB in `ring` seconds at low E, shorter higher up
            const double seconds = s.ring * std::pow(41.2 / f, 0.35);
            st.keep = (float)std::pow(10.0, -3.0 / (f * seconds));
            // ... and its top end sooner: a low-pass in the loop set so that 1.5 kHz falls 60 dB in 0.15 s (dull) to 0.9 s
            // (bright). In closed form: a one-pole of pole p loses about 4.34 p/(1-p)^2 w^2 dB a trip at w.
            const double w = kTau * 1500 / sr, q = (60.0 / (0.15 + 0.75 * brightness)) / (4.343 * f * w * w);
            st.pole = (float)(((2 * q + 1) - std::sqrt(4 * q + 1)) / (2 * q));
            st.back = (float)(period - st.pole / (1 - st.pole));   // that low-pass is that many samples late
            st.fraction = frost::PluckString::Linear; st.whole = (int)st.back; st.frac = st.back - st.whole;
            // the pluck: a short push, shorter when harder and brighter, and its echo off the bridge (where it is plucked)
            st.pulseLen = std::max(2, (int)(sr * 0.001 * (1.6 - 1.1 * brightness) * (1.25 - 0.5 * vn)));
            // a thumb: the push is round (raised cosine) and at least thumbMs long, so the strike has no corner in it
            // (the review of 2026-11-25 measured the old push's first-sample step 11 dB sharper than the record's strike)
            const float thumb = thumbTry >= 0 ? thumbTry : s.thumbMs;
            st.round = thumb > 0; if (st.round) st.pulseLen = std::max(st.pulseLen, (int)(sr * 0.001 * thumb));
            st.pulseAt = 0; st.echo = std::max(1, (int)(s.pluckAt * (1 + 0.3f * uAt) * period)); st.echoGain = 0.9f;
            const float octave = o ? std::max(std::pow(10.0f, s.octaveDb / 20), knobs.octave) : 1.0f;
            st.push = (float)(0.4 * force * octave * period / st.pulseLen);
        }
        v->subStep = (float)(kTau * hz / sr); v->subGain = force * std::pow(10.0f, (s.subDb + knobs.sub) / 20);
        if (!again) { v->subPhase = 0; v->subEnv = 0; }
        v->subFall = (float)std::pow(10.0, -3.0 / (sr * s.ring * 0.6));
        // the finger: a few ms of noise as it lets go of the string. It goes round the pedal: the filter is still shut at
        // the strike (it takes openMs to open), and through it the scratch was lost (measured: no more noise at all).
        v->fingerLeft = s.finger > 0 ? (int)(0.006 * sr) : 0; v->fingerLen = std::max(1, v->fingerLeft);
        v->fingerAmp = 0.22f * s.finger * force;
        opened = std::max(opened, std::min(1.0f, 0.45f + 0.55f * force));   // the pluck throws the filter open: even a soft one a good way, a hard one all the way
        opening = true;
    }
    void release(int key) { for (auto &v : voice) if (v.key == key) v.held = false; }
    struct Pending { int key = -1, vel = 0, wait = 0; };
    Pending pending[32]; int lateOf[128] = {}; uint32_t seed = 0x9E3779B9u;
    float rand01() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) * (1.0f / 16777216.0f); }
    float rand11() { return 2 * rand01() - 1; }
    bool queue(int key, int vel, int wait) { for (auto &q : pending) if (q.key < 0) { q = {key, vel, wait}; return true; } return false; }
    // the late strikes and let-goes whose time has come, at the start of a 64-sample piece (so within 1.3 ms)
    void due(int m) {
        for (int pass = 0; pass < 2; pass++)   // let-goes first, as a host sends them, then strikes
            for (auto &q : pending) if (q.key >= 0 && q.wait <= 0 && (pass == 0) == (q.vel == 0)) { q.vel ? strike(q.key, q.vel) : release(q.key); q.key = -1; }
        for (auto &q : pending) if (q.key >= 0) q.wait -= m;
    }

public:
    void allOff() { for (auto &v : voice) v.key = -1; for (float &k : keyLevel) k = 0; for (auto &q : pending) q = Pending{}; for (int &d : lateOf) d = 0; }
    int voicesPlaying() const { int c = 0; for (auto &v : voice) c += v.key >= 0; return c; }

    void process(float *L, float *R, int n) {
        now += n;   // the engine's clock: a strike's instant, for the lateness one chord shares
        const Sound &s = row();
        for (float &k : keyLevel) k = 0;
        const float vol = (float)std::pow(10.0, (knobs.volumeDb + s.trimDb) / 20.0);
        const float damp = (float)std::pow(10.0, -3.0 / (sr * std::max(0.01f, knobs.release)));
        const double shut = s.shutHz, open = std::min(0.4 * sr, (double)s.shutHz * std::pow((double)s.openHz / s.shutHz, (double)std::min(2.0f, std::max(0.25f, knobs.sweep))));
        // Quack: 0 none, 1 the sound's own, 2 as close to whistling as is safe. (Not "own x knob": with a sound already
        // at the ceiling the top half of the knob did nothing, which a review caught; this way every part of it moves.)
        const float res = 3.9f * resonanceOf(s, knobs.quack);
        // (above the sound's own Quack the soft ceiling lets go as well, so the peak rings longer and louder: 0.6 to 0.25)
        const float ceiling = ceilingOf(knobs.quack);
        const float up = 1 - (float)std::exp(-1.0 / (sr * 0.001 * s.openMs)), down = (float)std::exp(-1.0 / (sr * 0.001 * s.shutMs / std::min(4.0f, std::max(0.25f, knobs.speed))));
        const float push = 1 + 5 * driveOf(s, knobs.drive);
        const float keepK = 1 - (float)std::exp(-kTau * 150 / sr), dcK = 1 - (float)std::exp(-kTau * 18 / sr);
        const float wet = s.filter * std::min(1.0f, std::max(0.0f, knobs.filter));
        float bus[kChunk], out[kChunk];
        for (int at = 0; at < n; at += kChunk) {
            const int m = std::min((int)kChunk, n - at);
            std::fill(bus, bus + m, 0.0f); std::fill(fingerBus, fingerBus + m, 0.0f);
            due(m);
            for (auto &v : voice) if (v.key >= 0) run(v, bus, m, damp);
            for (int i = 0; i < m; i++) {
                const float x = bus[i];
                // the filter's own motion: up to where the last pluck threw it (openMs), then falling shut (shutMs)
                if (opening) { follow += (opened - follow) * up; if (follow > 0.97f * opened) opening = false; }
                else { follow *= down; opened = follow; }
                if ((i & 7) == 0) {   // the filter's place, eight times in sixty-four samples
                    const double hz = shut * std::pow(open / shut, (double)follow);
                    cutoffNow = (float)hz; const double g = std::tan(kTau * 0.5 * std::min(hz, 0.45 * sr) / sr); G = (float)(g / (1 + g));
                }
                // the four-pole ladder, its feedback worked out in closed form (no iteration)
                const float G2 = G * G, sum = G2 * G * (1 - G) * stage[0] + G2 * (1 - G) * stage[1] + G * (1 - G) * stage[2] + (1 - G) * stage[3];
                float u = (x * (1 + 0.5f * res) - res * sum) / (1 + res * G2 * G2);
                u = u / (1 + std::fabs(u) * ceiling);   // the pedal's own soft ceiling: keeps a high quack from running away
                float y = u;
                for (float &st : stage) { const float w = (y - st) * G; y = w + st; st = y + w; }
                lowKeep += (x - lowKeep) * keepK;                       // the string's own low end, kept under the filter
                y += s.under * lowKeep;
                y = x + (y - x) * wet;                                  // Filter at 0: the bare string
                y += fingerBus[i];
                y *= push; y = y / std::sqrt(1 + y * y) / std::sqrt(push);   // the drive
                hp += (y - hp) * dcK; out[i] = y - hp;
            }
            if (s.squeeze * knobs.squeeze > 0) { squeezeFor(); float *one[2] = {out, out}; comp.process(one, one, 1, nullptr, 0, m); } else capOn = false;
            if (capOn) {   // the top half of Squeeze: a soft cap on the pluck's spike, which the compressor (it reads the average level) lets through
                const float cap = std::pow(10.0f, capDb / 20), knee = 0.5f * cap, gain = std::pow(10.0f, capMakeDb / 20);
                for (int i = 0; i < m; i++) { const float a = std::fabs(out[i]); if (a > knee) out[i] = std::copysign(knee + (cap - knee) * std::tanh((a - knee) / (cap - knee)), out[i]); out[i] *= gain; }
            }
            // the middle: one bell after everything (so the squeeze cannot win it back), the sound's own cut plus the MIDDLE
            // knob. At 0 dB nothing runs, so a sound without a cut and the knob at 0 play exactly as before.
            const float midDb = (middleTry != 0 ? s.middleDb : 0.0f) + std::min(12.0f, std::max(-18.0f, knobs.middle));
            if (midDb != midNow) { if (midNow == 0) middle.reset(); middle.peak(kMidHz, kMidQ, midDb, sr); midNow = midDb; }
            if (midDb != 0) for (int i = 0; i < m; i++) out[i] = middle.run(out[i]);
            for (int i = 0; i < m; i++) { L[at + i] = out[i] * vol; if (R) R[at + i] = out[i] * vol; }
        }
    }

private:
    // the string: the suite's one plucked string (FrostSuite/kit/pluck_string.hpp, shared with Frost Acoustic Bass since
    // 2026-11-25), read with a straight line between samples; back: samples round the loop, the low-pass's delay off
    struct Str : frost::PluckString { float back = 100; };
    struct Voice { int key = -1; bool held = false; unsigned long age = 0; Str s[2]; float subPhase = 0, subStep = 0, subGain = 0, subEnv = 0, subFall = 1, level = 0, fingerAmp = 0, fingerLow = 0, loud = 1, loudNow = 1; int quiet = 0, fingerLeft = 0, fingerLen = 1; };

    // the middle bell (the kit's RBJ peaking EQ): centred on 500 Hz, Q 0.9, the row's middleDb down at its centre. Fitted
    // 2026-11-25 to the cut he picked by ear in reel 11 ("Version 4, less middle": 0.6 of a 250 Hz-1 kHz band taken out,
    // zero phase): within 1.1 dB of it in every third-octave from 31 Hz to 2.5 kHz at -9 dB.
    static constexpr double kMidHz = 500.0, kMidQ = 0.9;
    frost::BiquadF middle;
    float midNow = 0;
    void middleFor() { middle.reset(); midNow = 0; }
    float capDb = 6, capMakeDb = 0; bool capOn = false;
    void squeezeFor() {
        const Sound &s = row(); frostcomp::Settings &c = comp.s; const double amount = std::min(2.0f, std::max(0.0f, s.squeeze * knobs.squeeze));
        // Past the sound's own squeeze (the knob's top half) the pluck's SPIKE is held too: a soft cap comes down on it
        // (from +2 dBFS, out of reach, to -10 at 200%) with 3 dB of make-up, so the level stays put and the spike over
        // it shrinks. The compressor itself stays as at 100%: it reads the average level, so asking it for more only
        // crushed the body under spikes it let through (the first try, a lower threshold: at 200% it was 10 dB quieter
        // and twice as spiky, which a second review measured). tools/basstest holds the level and the spike now.
        const double more = std::max(0.0f, std::min(2.0f, knobs.squeeze) - 1.0f);
        c.mode = frostcomp::kGlue; c.threshold = -14; c.ratio = 1 + 3.0 * amount; c.attack_ms = 2; c.release_ms = 120;
        capDb = (float)(2 - 12 * more); capMakeDb = (float)(3 * more); capOn = more > 0 && amount > 0;
        c.makeup_db = 3.0 * amount; c.ceiling = false; c.lookahead = false; c.autogain = false; c.mix = 1;
    }
    void run(Voice &v, float *mix, int m, float damp) {
        float bus[kChunk] = {};
        struct Join { Voice &v; float *mix, *bus; int m; float k; ~Join() { for (int i = 0; i < m; i++) { v.loudNow += (v.loud - v.loudNow) * k; mix[i] += bus[i] * v.loudNow; } } } join{v, mix, bus, m, 1 - (float)std::exp(-1.0 / (sr * 0.003))};
        const int mask = size - 1; float peak = 0; bool plucking = false;
#ifndef FB_RELEASE_CONTROL
        const float glide = 1 - (float)std::exp(-1.0 / (sr * 0.003));
#else
        const float glide = 1;   // the control build: the old one-sample drop, which tools/basstest must catch
#endif
        for (int o = 0; o < 2; o++) {
            Str &st = v.s[o]; if (st.push <= 0 && o) continue;
            // a let-go string: `release` seconds, counted a trip at a time. The loop's gain glides there over ~3 ms:
            // dropped in one sample (1 to about 0.25 on a low note) it put a step in the wave, a tick at every let-go of
            // the Bare String (measured 2026-11-24: a -49 dBFS burst above 8 kHz in the 4 ms after release).
            const float offTo = v.held ? 1.0f : std::pow(damp, st.back);
            for (int i = 0; i < m; i++) {
                if (st.plucking()) plucking = true;   // the pluck (a short triangle, or round for a thumb) and its upside-down echo
                const float y = st.step(mask, offTo, glide);
                bus[i] += y; peak = std::max(peak, std::fabs(y));
            }
        }
        if (v.fingerLeft > 0) {   // the finger's noise: a scratch with no low end (one-pole high-pass near 700 Hz), fading out
            const float k = 1 - (float)std::exp(-kTau * 700 / sr);
            for (int i = 0; i < m && v.fingerLeft > 0; i++, v.fingerLeft--) {
                const float n = rand11(); v.fingerLow += (n - v.fingerLow) * k;
                const float fade = (float)v.fingerLeft / v.fingerLen; fingerBus[i] += v.fingerAmp * fade * fade * (n - v.fingerLow);
            }
            plucking = true;
        }
        for (int i = 0; i < m; i++) {   // the sub: a pure tone at the note, swelling in over a few ms so it never clicks
            v.subEnv += ((v.held ? v.subGain : 0) - v.subEnv) * 0.004f; if (!v.held) v.subGain *= 0.999f; else v.subGain *= v.subFall;
            bus[i] += 0.35f * v.subEnv * std::sin(v.subPhase); v.subPhase += v.subStep; if (v.subPhase > kTau) v.subPhase -= (float)kTau;
        }
        // a low string's pluck passes any one point only once a trip, so its level is held between passes (about 80 ms):
        // without that a key's light flickered and a block could read a ringing string as silent
        v.level = std::max(peak, v.level * (float)std::exp(-m / (0.08 * sr)));
        keyLevel[v.key] = std::max(keyLevel[v.key], std::min(1.0f, v.level * 3));
        v.quiet = plucking || peak > 2e-5f || v.subEnv > 1e-4f ? 0 : v.quiet + m;
        if (v.quiet > 2 * (int)v.s[0].back + 64) v.key = -1;
    }

    double sr = 48000; int cur = 0, size = 4096;
    Voice voice[kVoices]; std::vector<float> lines; unsigned long clock = 0;
    static constexpr float kLoudDb = 6.0f; float fingerBus[kChunk] = {}; long long now = 0, lastOnAt = -1; int lastWait = 0;
    float stage[4] = {}, follow = 0, opened = 0, G = 0.1f, hp = 0, lowKeep = 0; bool opening = false;
    frostcomp::Compressor comp;
};

}  // namespace fbass
