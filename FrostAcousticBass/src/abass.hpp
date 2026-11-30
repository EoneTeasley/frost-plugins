// FROST ACOUSTIC BASS's engine. Header-only, no SDK: the Audio Unit and the tools include it. WHICH sound is a row of
// sounds.hpp. What one key does:
//   a STRING: a delay line the length of the note, its fraction of a sample held by a one-pole all-pass (so it is in
//     tune at every key), a one-pole low-pass in the loop so the top dies before the fundamental, each set from the
//     row's two ring times. A pluck is pushed in as a rounded pulse (soft = a thumb, short = a pick) minus its own echo
//     off the bridge, which is what a plucking point does to the overtones.
//   the HAND: the string slapping the frets on a hard pluck (the part of the wave past a threshold, high-passed: it
//     stops by itself as the note dies), the finger's scrape, and the knock of the hand on the top.
// All of it -> ONE wooden BODY: a high-pass under the box's lowest resonance, the row's resonances (peaks that ring), the
// mic's top -> the squeeze (Frost Compressor's own code, by path) -> a soft ceiling on the spike -> volume.
// "Circuits are guides" (FrostSuite SUITE.md): nothing is solved by iteration in the audio path. process(), noteOn() and
// noteOff() never allocate or lock. reset() clears all state (SUITE.md rule 3), the random draws' seed included.
#pragma once
#include "sounds.hpp"
#include "../../FrostSuite/kit/biquad.hpp"               // frost::Biquad, the suite's one biquad
#include "../../FrostSuite/kit/pluck_string.hpp"         // frost::PluckString, the suite's one plucked string (shared with Frost Funk Bass)
#include "../../FrostCompressor/src/frostcomp.hpp"       // frostcomp::Compressor, the squeeze (the same code, by path)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace abass {

constexpr double kPi = 3.141592653589793;
constexpr int kLowKey = 23, kHighKey = 67;   // B0 (a five-string's low B) ... G4 (the top of a four-string's neck and a little over)

struct Knobs {
    float volumeDb = 0;   // -36..+12
    float body = 1;       // 0 no wooden box (the bare string) ... 1 the sound's own ... 2 twice its resonances
    float boomDb = 0;     // -12..+12: the box's lowest resonance, its boom
    float bright = 0;     // -1 duller (a thumb, the top dies sooner) ... +1 brighter (a pick, the top rings)
    float ring = 1;       // 0.25..3 x how long a note rings
    float buzz = 1;       // 0..2 x the fret buzz of a hard pluck
    float finger = 1;     // 0..2 x the finger's scrape and the hand's knock
    float squeeze = 0;    // 0..2: squeeze ADDED to the sound's own (0 = as the sound is; the fitted sound has none of its own)
    float release = 0.06f;// seconds for a let-go note to be damped by the hand
    float pluck = 0;      // -1 plucked near the bridge (thin, nasal) ... +1 over the sound hole (round, hollow)
    float lateMs = 0;     // 0..30: each strike lands up to this many ms late, at random (0 = on the grid, the default)
    float life = 1;       // 0..1 x the sound's strike-to-strike unevenness (0 = every strike alike)
    float bendRange = 2;  // 0..12 semitones the pitch wheel reaches either way
};

class Engine {
public:
    enum { kVoices = 8, kChunk = 64 };
    Knobs knobs;
    float keyLevel[128] = {};   // each key's sound now, 0..1: the window lights its fret
    int8_t keyString[128] = {}; // and the string it is being played on (0 G ... 3 E)

    void prepare(double sampleRate, int index = 0) {
        sr = sampleRate;
        size = 1; while (size < (int)(2 * sr / keyHz(kLowKey)) + 16) size <<= 1;   // room for the lowest key bent down an octave
        lines.assign((size_t)kVoices * size, 0.0f);
        comp.prepare(sr, 2);
        cur = std::min(kNumSounds - 1, std::max(0, index));
        reset();
    }
    void setSound(int index) { index = std::min(kNumSounds - 1, std::max(0, index)); if (index != cur) { cur = index; reset(); } }
    int sound() const { return cur; }
    const Sound &row() const { return custom ? *custom : kSounds[cur]; }
    // tools only (tools/render, tools/fit.py): play a row that is not in the table, and scale every row's lateness
    // (a render of the record's own note times must not be made late a second time). The plugin never calls these.
    void useRow(const Sound *s) { custom = s; designed = {}; reset(); }
    float lateScale = 1;
    static double keyHz(int key) { return 440.0 * std::pow(2.0, (key - 69) / 12.0); }

    void reset() {
        for (auto &v : voice) v = Voice{};
        std::fill(lines.begin(), lines.end(), 0.0f);
        for (auto &w : waiting) w = Waiting{};
        for (int &d : delayOf) d = 0;
        for (float &k : keyLevel) k = 0;
        rng = 0x2545F491u; clock = 0; bendTo = bendNow = 0; samples = 0; lastInstant = -1; lastDelay = 0; dc = 0;
        for (auto &b : bodyF) b.reset();
        lowCut.reset(); highCut.reset(); designed = {};
        comp.clear();
    }

    // A key. With a row's lateMs it lands a little later, the same lateness for every key struck at that instant (a
    // chord, or two copies of the plugin on one beat): drawn from the instant itself. Its let-go waits as long.
    void noteOn(int key, int vel) {
        if (key < kLowKey || key > kHighKey) return;
        if (vel <= 0) { noteOff(key); return; }
        const float late = (row().lateMs + std::min(30.0f, std::max(0.0f, knobs.lateMs))) * lateScale;
#ifndef AB_LATE_CONTROL
        if (late <= 0) { delayOf[key] = 0; strike(key, vel); return; }   // and its let-go waits for nothing (Late was turned down since)
#else
        if (late <= 0) { strike(key, vel); return; }   // the control: a lateness left over from before still holds the let-go back
#endif
        if (samples != lastInstant) { lastInstant = samples; lastDelay = (int)(hash01((uint64_t)samples) * late * 0.001 * sr); }
        delayOf[key] = lastDelay;
        if (!later(key, vel, lastDelay)) strike(key, vel);
    }
    void noteOff(int key) {
        if (key < 0 || key > 127) return;
        if (delayOf[key] > 0 && later(key, 0, delayOf[key])) return;
        letGo(key);
    }
    // the pitch wheel, -1..+1 (FL's slides send it too): every sounding string glides there over about 8 ms
    void bend(float wheel) { bendTo = std::min(1.0f, std::max(-1.0f, wheel)); }
    void allOff() { for (auto &v : voice) v.key = -1; for (auto &w : waiting) w = Waiting{}; for (int &d : delayOf) d = 0; for (float &k : keyLevel) k = 0; bendTo = bendNow = 0; }
    int voicesPlaying() const { int c = 0; for (auto &v : voice) c += v.key >= 0; return c; }

    void process(float *L, float *R, int n) {
        const Sound &s = row();
        design(s);
        for (float &k : keyLevel) k = 0;
        const float trim = (float)std::pow(10.0, s.trimDb / 20.0), vol = (float)std::pow(10.0, knobs.volumeDb / 20.0);
        const float damp = (float)std::pow(10.0, -3.0 / (sr * std::max(0.01f, knobs.release)));
        const float dcK = 1 - (float)std::exp(-2 * kPi * 16 / sr);
        const float choke = (float)std::pow(10.0, -3.0 / (sr * 0.03));   // a string struck again by another note is damped in 30 ms
        const float bendGlide = 1 - (float)std::exp(-(double)kChunk / (sr * 0.008));
        const bool squeezing = s.squeeze + std::max(0.0f, knobs.squeeze) > 0.001f;
        if (squeezing) squeezeFor(s);
        float bus[kChunk], out[kChunk];
        for (int at = 0; at < n; at += kChunk) {
            const int m = std::min((int)kChunk, n - at);
            std::fill(bus, bus + m, 0.0f);
            arrive(m);
            bendNow += (bendTo - bendNow) * bendGlide;
            if (std::fabs(bendTo - bendNow) < 1e-5f) bendNow = bendTo;
            const float semis = bendNow * std::min(12.0f, std::max(0.0f, knobs.bendRange));
            for (auto &v : voice) if (v.key >= 0) { if (semis != v.bentBy) tune(v, semis); run(v, bus, m, damp, choke); }
            for (int i = 0; i < m; i++) {
                double x = lowCut.run(bus[i]);
                for (int k = 0; k < kModes; k++) if (s.modes[k].hz > 0) x = bodyF[k].run(x);
                x = highCut.run(x);
                const float y = (float)x;
                dc += (y - dc) * dcK; out[i] = y - dc;
            }
            if (squeezing) { float *one[2] = {out, out}; comp.process(one, one, 1, nullptr, 0, m); }
            for (int i = 0; i < m; i++) {
                // a soft ceiling on the pluck's spike, before Volume: untouched under 0.56 (-5 dBFS), never past 0.94 (-0.5 dBFS).
                // A pick's corner is a spike over the note that a compressor (it reads the average) lets through.
                float y = out[i] * trim; const float a = std::fabs(y);
                if (a > kKnee) y = std::copysign(kKnee + (kCeil - kKnee) * std::tanh((a - kKnee) / (kCeil - kKnee)), y);
                L[at + i] = y * vol; if (R) R[at + i] = y * vol;
            }
            samples += m;
        }
    }

private:
    // a voice is a string (the suite's one, FrostSuite/kit/pluck_string.hpp: the delay with its all-pass fraction, the loop's
    // low-pass and loss, the let-go glide, the pluck and its echo off the bridge) and what this bass adds round it
    struct Voice : frost::PluckString {
        int key = -1; bool held = false; unsigned long age = 0;
        float peak = 0, buzzAt = 1e9f, buzzK = 0, buzzHp = 0; int trip = 0, tripSamples = 0;   // the fret buzz
        float scrape = 0, scrapeLp = 0, scrapeHp = 0; int scrapeLeft = 0, scrapeLen = 1;      // the finger's scrape
        float knock = 0; int knockLeft = 0, knockLen = 1;                                     // the hand on the top
        float level = 0, loud = 1; int quiet = 0;
        int string = 0; bool choked = false;                                                  // which of the four strings plays it
        double period0 = 100, lpLate = 0; float bentBy = 0;                                    // its unbent period and the low-pass's delay
    };
    struct Waiting { int key = -1, vel = 0, wait = 0; };

    void strike(int key, int vel) {
        const Sound &s = row();
        Voice *v = nullptr;
        for (auto &x : voice) if (x.key == key) { v = &x; break; }
        if (!v) for (auto &x : voice) if (x.key < 0) { v = &x; break; }
        if (!v) { v = &voice[0]; for (auto &x : voice) if (x.level < v->level) v = &x; }   // all busy: the quietest goes
        const bool again = v->key == key; const int slot = (int)(v - voice);
        float *line = lines.data() + (size_t)slot * size;
        if (!again) { *v = Voice{}; std::memset(line, 0, size * sizeof(float)); }
        v->line = line; v->key = key; v->held = true; v->age = ++clock; v->gain = 1; v->choked = false;
        // one note a string, as a bass player's hand does it: the key goes on the lowest-fret string that reaches it and is not
        // holding a note down (so a chord spreads over the strings), and that string stops whatever it was still ringing. Only
        // when every string that reaches it is held does a held note get stopped (four strings, four notes at most).
#ifdef AB_CHORD_CONTROL
        v->string = stringOf(key);   // the control: one fixed string a key, as first built (a chord on one string plays one note)
#else
        v->string = stringFor(key, v);
#endif
        for (auto &x : voice) if (&x != v && x.key >= 0 && x.key != key && x.string == v->string) { x.held = false; x.choked = true; }
        // a hand: no two strikes alike (seeded, so a render repeats)
        const float life = std::min(1.0f, std::max(0.0f, s.life * std::min(1.0f, std::max(0.0f, knobs.life))));
        const float uForce = life * rand11(), uSoft = life * rand11(), uAt = life * rand11(), uTune = life * rand11();
        const float vn = std::min(1.0f, vel / 127.0f), force = std::pow(vn, 1.2f) * std::pow(10.0f, 2.5f * uForce / 20);
        const double hz = keyHz(key) * std::pow(2.0, 3.0 * uTune / 1200), period = sr / hz;
        // how it dies: per trip round the string. ring at low E (41.2 Hz), shorter higher up; the top end (1 kHz) by topRing
        const double ringK = std::min(3.0f, std::max(0.25f, knobs.ring)), bright = std::min(1.0f, std::max(-1.0f, knobs.bright));
        const double ringLow = s.ring * ringK * std::pow(41.2 / hz, 0.4);
        const double ringTop = std::min(ringLow * 0.95, s.topRing * ringK * std::pow(2.0, 1.2 * bright));
        const double lossLow = 60.0 / (hz * ringLow), lossTop = 60.0 / (hz * ringTop);   // dB a trip
        v->keep = (float)std::pow(10.0, -lossLow / 20);
        // (a pole so big its low-pass would hold back more than a fifth of the period is not a string: it is capped there)
        const double w0 = 2 * kPi * hz / sr;
        double pole = poleFor(lossTop - lossLow, 2 * kPi * 1000 / sr);
        auto lateBy = [&](double p) { return std::atan2(p * std::sin(w0), 1 - p * std::cos(w0)) / w0; };   // its phase delay at the note, samples
        if (lateBy(pole) > 0.2 * period) { double lo = 0, hi = pole; for (int i = 0; i < 40; i++) { const double p = 0.5 * (lo + hi); (lateBy(p) > 0.2 * period ? hi : lo) = p; } pole = lo; }
        v->pole = (float)pole;
        // the loop is late by the low-pass (its phase delay at the note) and the all-pass; the rest is the delay line
#ifndef AB_TUNE_CONTROL
        v->lpLate = lateBy(pole);
#else
        v->lpLate = 0;   // tools/abtest's control: the low-pass's delay left in, which "in tune" must catch
#endif
        v->period0 = period; tune(*v, std::min(12.0f, std::max(0.0f, knobs.bendRange)) * bendNow);
        // the pluck: a rounded push (0.35 ms for a pick, 4.5 ms for a thumb; harder is shorter) minus its echo off the bridge
        const double soft = std::min(1.0, std::max(0.0, s.soft * (1 + 0.2 * uSoft) - 0.35 * bright));
        const double ms = (0.35 + 4.2 * soft * soft) * (1.15 - 0.3 * vn);
        const int len = std::max(2, (int)(ms * 0.001 * sr));
        const double at01 = std::min(0.48, std::max(0.06, (double)s.pluckAt * std::pow(2.0, 1.1 * std::min(1.0f, std::max(-1.0f, knobs.pluck))) * (1 + 0.25 * uAt)));
        v->pulseLen = len; v->echo = std::max(1, (int)(at01 * period)); v->pulseAt = 0;
        // the same AREA at every softness (so the same fundamental: a pick is a sharper corner, more top, not louder), and at
        // every key and rate; 0.25 high at 0.534 ms, the fitted Femmes row's push at velocity 100
        v->push = (float)(0.25 * force * 0.534 / ms);
        // the frets: past this part of the string's first swing the wave slaps (soft strikes never reach it)
        const float buzz = s.buzz * std::sqrt(std::min(2.0f, std::max(0.0f, knobs.buzz)));   // square root: the slap grows faster than the knob, so its first quarter would be nearly silent
        v->peak = 0; v->trip = 0; v->tripSamples = 0; v->buzzAt = 1e9f;
        v->buzzK = buzz * vn * vn; v->buzzHp = 0;
        const float hand = std::min(2.0f, std::max(0.0f, knobs.finger));
        v->scrapeLen = std::max(1, (int)(0.008 * sr)); v->scrapeLeft = s.finger > 0 ? v->scrapeLen : 0; v->scrape = 0.05f * s.finger * hand * force;
        v->knockLen = std::max(1, (int)(0.012 * sr)); v->knockLeft = s.thump > 0 ? v->knockLen : 0; v->knock = 0.35f * s.thump * hand * force;
        v->loud = 1;
    }
    // the delay for the voice's note bent by `semis`: the whole samples and the all-pass fraction (the low-pass's delay off)
    void tune(Voice &v, float semis) {
#ifdef AB_BEND_CONTROL
        semis = 0;   // tools/abtest's control: the wheel ignored, which "the pitch wheel bends" must catch
#endif
        const double rest = v.period0 * std::pow(2.0, -semis / 12.0) - v.lpLate;
        int whole = (int)std::floor(rest - 0.5); double frac = rest - whole;   // frac in [0.5, 1.5): the all-pass is well behaved there
        if (whole < 2) { whole = 2; frac = 0.5; }
        if (whole > size - 8) { whole = size - 8; frac = 0.5; }
        v.whole = whole; v.ap = (float)((1 - frac) / (1 + frac)); v.bentBy = semis;
    }
    static constexpr int kOpenKey[4] = {43, 38, 33, 28}, kReach = 24;   // G D A E, and the highest fret a string is played at
    static int stringOf(int key) { for (int s = 0; s < 4; s++) if (key >= kOpenKey[s]) return s; return 3; }   // the lowest fret
    int stringFor(int key, const Voice *self) const {
        int first = -1;
        for (int s = 0; s < 4; s++) {
            const int fret = key - kOpenKey[s]; if (fret < 0 || fret > kReach) continue;
            if (first < 0) first = s;
            bool busy = false; for (auto &x : voice) if (&x != self && x.key >= 0 && x.key != key && x.held && x.string == s) busy = true;
            if (!busy) return s;
        }
        return first >= 0 ? first : stringOf(key);   // every string that reaches it is held (or none reaches: past the 24th fret)
    }
    void letGo(int key) { for (auto &v : voice) if (v.key == key) v.held = false; }

    // the one-pole low-pass pole p that takes `db` dB more off at w than at DC, a trip: (1-2p cos w + p^2)/(1-p)^2 = 10^(db/10)
    static double poleFor(double db, double w) {
        if (db <= 0) return 0;
        const double t = std::pow(10.0, db / 10); double lo = 0, hi = 0.9999;
        for (int i = 0; i < 40; i++) { const double p = 0.5 * (lo + hi); ((1 - 2 * p * std::cos(w) + p * p) / ((1 - p) * (1 - p)) < t ? lo : hi) = p; }
        return 0.5 * (lo + hi);
    }

    void run(Voice &v, float *mix, int m, float damp, float choke) {
        const int mask = size - 1; float top = 0; bool busy = false;
#ifndef AB_RELEASE_CONTROL
        const float glide = 1 - (float)std::exp(-1.0 / (sr * 0.003));   // a let-go glides to its damping over 3 ms (a step in the loop gain ticks)
#else
        const float glide = 1;   // tools/abtest's control: the step, which "no tick at the let-go" must catch
#endif
        const float gainTo = v.held ? 1.0f : std::pow(v.choked ? choke : damp, (float)v.whole);
        const float hpK = 1 - (float)std::exp(-2 * kPi * 1400 / sr), scK = 1 - (float)std::exp(-2 * kPi * 1800 / sr), scL = 1 - (float)std::exp(-2 * kPi * 6000 / sr);
        const float knockK = 1 - (float)std::exp(-2 * kPi * 160 / sr);
        for (int i = 0; i < m; i++) {
            if (v.plucking()) busy = true;   // the pluck: a raised-cosine push, and the same push upside down from the bridge
            const float y = v.step(mask, gainTo, glide);   // one sample round the string (the kit's)
            const float a = std::fabs(y);
            // the frets: the first two trips round set how big the swing is; past 85% of it (less with more buzz) the string slaps
            if (v.trip < 2) v.peak = std::max(v.peak, a);
            float slap = 0;
            if (v.buzzK > 0) {
                if (v.trip >= 2 && v.buzzAt > 1e8f) v.buzzAt = v.peak * (0.85f - 0.3f * std::min(1.0f, v.buzzK));   // any buzz slaps the top 15% of the swing; more, lower
                if (a > v.buzzAt) slap = std::copysign(a - v.buzzAt, y) * 3.0f * v.buzzK;
                v.buzzHp += (slap - v.buzzHp) * hpK; slap -= v.buzzHp;
            }
            float hand = 0;
            if (v.scrapeLeft > 0) {   // the finger's scrape: a few ms of noise between 1.8 and 6 kHz, fading
                const float nz = rand11(); v.scrapeLp += (nz - v.scrapeLp) * scL; v.scrapeHp += (v.scrapeLp - v.scrapeHp) * scK;
                const float f = (float)v.scrapeLeft-- / v.scrapeLen; hand += v.scrape * f * f * (v.scrapeLp - v.scrapeHp); busy = true;
            }
            if (v.knockLeft > 0) {    // the hand on the top: a soft low knock, which the box's air mode rings
                const float f = (float)v.knockLeft-- / v.knockLen, ph = 1 - f;
                hand += v.knock * (float)std::sin(kPi * ph) * f * knockK * 40; busy = true;
            }
            mix[i] += (y + slap) * v.loud + hand;
            top = std::max(top, a);
        }
        v.tripSamples += m; v.trip = std::min(1000, v.tripSamples / std::max(1, v.whole + 1));   // whole trips round the string since the strike
        v.level = std::max(top, v.level * (float)std::exp(-m / (0.08 * sr)));   // held between passes of a low string's wave (~80 ms)
        keyLevel[v.key] = std::max(keyLevel[v.key], std::min(1.0f, v.level * 2)); keyString[v.key] = (int8_t)v.string;
        v.quiet = busy || top > 3e-5f ? 0 : v.quiet + m;
        if (v.quiet > 2 * v.whole + 64) v.key = -1;
    }
    void design(const Sound &s) {
        const float body = std::min(2.0f, std::max(0.0f, knobs.body)), boom = std::min(12.0f, std::max(-12.0f, knobs.boomDb));
        if (designed.valid && designed.sound == cur && designed.body == body && designed.boom == boom) return;
        // the body knob scales the resonances AND lets the deep lows through when it is down (0 = the bare string, flat)
        lowCut.highpass(std::max(20.0f, s.lowCutHz * std::min(1.0f, body)), 0.707, sr);
        highCut.lowpass(std::min(0.45 * sr, s.highCutHz * (body < 1 ? std::pow(20000.0 / s.highCutHz, 1 - body) : 1.0)), 0.707, sr);
        for (int k = 0; k < kModes; k++) {
            const Mode &md = s.modes[k];
            if (md.hz <= 0) { bodyF[k].identity(); continue; }
            bodyF[k].peak(md.hz, md.q, md.db * body + (k == 0 ? boom : 0), sr);
        }
        designed = {true, cur, body, boom};
    }
    void squeezeFor(const Sound &s) {
        frostcomp::Settings &c = comp.s; const double amount = std::min(4.0f, std::max(0.0f, s.squeeze + 1.5f * std::min(2.0f, std::max(0.0f, knobs.squeeze))));
        c.mode = frostcomp::kGlue; c.threshold = -30;   // the body's output sits near -27 dBFS at a full pluck (-16 never engaged: tools/fit.py found Squeeze doing nothing)
         c.ratio = 1 + 2.5 * amount; c.attack_ms = 4; c.release_ms = 140;
        c.makeup_db = 2.5 * amount; c.ceiling = false; c.lookahead = false; c.autogain = false; c.mix = 1;
    }

    bool later(int key, int vel, int wait) { for (auto &w : waiting) if (w.key < 0) { w = {key, vel, wait}; return true; } return false; }
    void arrive(int m) {   // the late strikes and let-goes whose time has come (within one 64-sample piece)
        for (int pass = 0; pass < 2; pass++)
            for (auto &w : waiting) if (w.key >= 0 && w.wait <= 0 && (pass == 0) == (w.vel == 0)) { if (w.vel) strike(w.key, w.vel); else letGo(w.key); w.key = -1; }
        for (auto &w : waiting) if (w.key >= 0) w.wait -= m;
    }
    float rand01() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng >> 8) * (1.0f / 16777216.0f); }
    float rand11() { return 2 * rand01() - 1; }
    static float hash01(uint64_t x) { x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33; return (x >> 40) * (1.0f / 16777216.0f); }

    struct Designed { bool valid = false; int sound = -1; float body = -1, boom = -99; };
    static constexpr float kKnee = 0.56f, kCeil = 0.94f;
    double sr = 48000; int cur = 0, size = 4096; const Sound *custom = nullptr;
    Voice voice[kVoices]; std::vector<float> lines; unsigned long clock = 0;
    Waiting waiting[32]; int delayOf[128] = {}; uint32_t rng = 0x2545F491u; long long samples = 0, lastInstant = -1; int lastDelay = 0; float bendTo = 0, bendNow = 0;
    frost::Biquad lowCut, highCut, bodyF[kModes]; Designed designed; float dc = 0;
    frostcomp::Compressor comp;
};

}  // namespace abass
