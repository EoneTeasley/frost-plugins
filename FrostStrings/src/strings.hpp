// FROST STRINGS's engine. Header-only, no SDK: the Audio Unit and the tools include it. WHICH section is a row of
// sounds.hpp. A string SECTION, not one string: every key held is played by several PLAYERS on up to three desks (the
// note itself, an octave up, an octave under), and what makes them a section is what each does on its own:
//   a player  -> a sawtooth (a bowed string's wave; the suite's kit/saw.hpp) a little out of tune with the others,
//                wandering slowly, with a vibrato on its own clock that comes in after the note has started, starting
//                a few ms after the first player and a little flat
//   a key     -> its players across the room -> the bow's noise as it starts -> a low-pass that a harder key and a
//                louder moment open -> the key's loudness (on, held, let go)
//   all keys  -> the body's tone bands and the low cut (the suite's one biquad) -> the room (the booth's own reverb,
//                FrostBoothFX/src/boothfx.hpp, by path) -> volume
// process(), noteOn() and noteOff() never allocate or lock. The room is made in prepare(), off the audio thread.
#pragma once
#include "sounds.hpp"
#include "../../FrostSuite/kit/biquad.hpp"       // frost::Biquad, the suite's one biquad (SUITE.md rule 6)
#include "../../FrostSuite/kit/saw.hpp"          // frost::saw, the suite's one sawtooth
#include "../../FrostBoothFX/src/boothfx.hpp"    // boothfx::Reverb, the room (the booth's reverb, the same code)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace fstr {

constexpr double kTau = 6.283185307179586;
constexpr int kLowKey = 36, kHighKey = 108;   // C2 ... C8
constexpr int kVoices = 16;                   // keys sounding at once
constexpr int kSeats = 3 * kDesk;             // the most players on one key
constexpr int kTick = 16;                     // the slow things move every this many samples
constexpr int kChunk = 256;                   // the most samples worked on at once

class Engine {
public:
    Knobs knobs;
    float keyLevel[128] = {};   // each key's light, 0..1
    float levelNow = 0;         // how loud it is right now, 0..1
    int playersNow = 0;         // how many players are sounding
    int deskNow[2] = {0, 0};    // ... on the loudest key: its note desk and its octave-up desk (what the window draws)

    Engine() = default;
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;
    ~Engine() { rev.dropAll(); }

    // NOT ON THE AUDIO THREAD: it makes the sound's room. Choosing another sound is prepare() again (the plugin does it
    // with the audio side held off for that moment), because each sound stands in its own room.
    void prepare(double sampleRate, int index = 0) {
        sr = sampleRate; cur = std::min(kNumSounds - 1, std::max(0, index));
        rev.dropAll(); rev.setup(sr, kChunk);
        const boothfx::ReverbKnobs k = roomKnobs(row());
        rev.set(k, true); rev.take(boothfx::buildRoom(sr, k).release());
        reset();
    }
    int sound() const { return cur; }
    const Sound &row() const { return trial ? *trial : kSounds[cur]; }
    void tryRow(const Sound *s) { trial = s; }   // tools only: a row that is not in the list yet (the fit)

    // the room this sound stands in (the booth reverb's own knobs)
    static boothfx::ReverbKnobs roomKnobs(const Sound &s) {
        boothfx::ReverbKnobs k; k.pre = 0.03; k.size = s.roomSize; k.diff = 1; k.decay = s.roomDecay; k.damp = s.roomDamp; k.er = 0.3; k.sep = 1;
        return k;
    }

    // everything a key, a player, a filter or the room remembers is cleared: after it the engine plays as a fresh one
    void reset() {
        for (Voice &v : voice) v = Voice{};
        seed = 0x2545F4914F6CDD1DULL; clock = 0; tickLeft = 0; order = 0; wheel = 0; wheelNow = 0; mod = 0;
        for (int c = 0; c < 2; c++) { for (auto &b : body[c]) b.reset(); cut[c].reset(); }
        bodyAt = -1e9f; bodyOf = -1; cutAt = -1;
#ifndef FS_STALE_RESET_CONTROL   // (the reset check's failing control leaves the room ringing)
        rev.clear();
#endif
        for (float &k : keyLevel) k = 0;
        levelNow = 0; playersNow = 0; deskNow[0] = deskNow[1] = 0;
    }
    static double keyHz(double key) { return 440.0 * std::pow(2.0, (key - 69) / 12.0); }

    void noteOn(int key, int vel) {
        if (key < kLowKey || key > kHighKey) return;
        if (vel <= 0) { noteOff(key); return; }
        const Sound &s = row();
        Voice *v = nullptr;
        for (Voice &w : voice) if (w.live && w.key == key) { v = &w; break; }          // the same key again: the same players bow again
        const bool again = v != nullptr;
        if (!v) for (Voice &w : voice) if (!w.live) { v = &w; break; }
        if (!v) {   // every seat is taken: the quietest key that has been let go, else the oldest key
            for (Voice &w : voice) if (!w.gate && (!v || w.loud < v->loud)) v = &w;
            if (!v) { v = &voice[0]; for (Voice &w : voice) if (w.born < v->born) v = &w; }
            *v = Voice{};
        }
        const float touch01 = std::min(1.0f, vel / 127.0f);
        v->key = key; v->hard = touch01; v->gate = true; v->live = true; v->born = ++order; v->t = 0;
        v->level = std::pow(10.0f, -s.touch * (1 - touch01) / 20);
        if (again) { for (int i = 0; i < v->count; i++) v->seat[i].wait = v->seat[i].waitOwn; return; }
        v->lp[0].reset(); v->lp[1].reset(); v->noiseHp[0] = v->noiseHp[1] = 0; v->loud = 0; v->noiseNow = 0; v->noiseStep = 0;
        // ---- seat the players: three desks, each spread evenly out of tune and across the room, in a shuffled order
        const int n[3] = {playersOf(s.players, knobs.section),
                          knobs.octave > kOctaveOff + 0.5f ? playersOf(s.upPlayers, knobs.section) : 0,
                          s.downDb > -50 ? playersOf(s.downPlayers, knobs.section) : 0};
        const float ratio[3] = {1, 2, 0.5f};
        const float deskDb[3] = {0, held(knobs.octave, kOctaveOff, 0), s.downDb};
        const float side[3] = {0.0f, -0.35f, 0.45f};   // where each desk sits: violins to the left, cellos to the right
        int c = 0; bool first = true;
        v->desk[0] = n[0]; v->desk[1] = n[1];
        for (int d = 0; d < 3; d++) {
            const float each = std::pow(10.0f, deskDb[d] / 20) / std::sqrt((float)std::max(1, n[d]));
            const int turn = n[d] > 0 ? (int)(rnd() * n[d]) : 0;
            for (int i = 0; i < n[d]; i++, c++) {
                Seat &p = v->seat[c];
                const float place = n[d] > 1 ? 2.0f * ((i + turn) % n[d]) / (n[d] - 1) - 1 : 0;        // -1..1, in a turned order
                const float pan = n[d] > 1 ? 2.0f * i / (n[d] - 1) - 1 : 0;
                p.ratio = ratio[d]; p.gain = each;
                p.detune = place + 0.25f * (rnd() * 2 - 1) / std::max(1, n[d] - 1);
                p.pan = held(side[d] + 0.65f * pan, -1, 1);
                p.phase = rnd(); p.step = 0; p.now = 0; p.nowStep = 0;
                p.vibPhase = (float)(kTau * rnd() * (1 - held(s.vibTogether, 0, 1)));
                p.vibRate = 1 + 0.14f * (rnd() * 2 - 1) * (1 - held(s.vibTogether, 0, 1));
                p.vibSwing = 0.7f + 0.6f * rnd();
                p.drift = rnd() * 2 - 1; p.driftTo = rnd() * 2 - 1; p.driftLeft = rnd();
                p.waitOwn = first ? 0 : rnd(); p.wait = p.waitOwn;      // of staggerMs; the first player starts at once
                p.scoop = 0.3f + 0.7f * rnd();
                p.swell = p.swellTo = 0; p.swellLeft = 0;
                if (s.swellDb > 0) { p.swell = rnd() * 2 - 1; p.swellTo = rnd() * 2 - 1; p.swellLeft = rnd(); }   // (no draw when off)
                first = false;
            }
        }
        v->count = c;
        v->shade = v->shadeTo = 0; v->shadeLeft = 0;
        if (s.shadeOct > 0) { v->shade = rnd() * 2 - 1; v->shadeTo = rnd() * 2 - 1; v->shadeLeft = rnd(); }
    }
    void noteOff(int key) { for (Voice &v : voice) if (v.live && v.key == key && v.gate) { v.gate = false; v.heldS = (float)v.t; } }
    // the pitch wheel: -1 (full down) ... 0 ... +1 (full up), two keys either way
    void bend(float amount) { wheel = held(amount, -1, 1); }
    // the mod wheel, 0..1: more vibrato (up to three times the swing)
    void modWheel(float amount) { mod = held(amount, 0, 1); }
    void allOff() { for (Voice &v : voice) v = Voice{}; for (float &k : keyLevel) k = 0; }
    // TOOLS ONLY (tools/render --seed): another run of random numbers, so a reading can be averaged over several seatings.
    // The plugin never calls it; reset() puts the plugin's own back.
    void reseed(uint64_t n) { seed = 0x2545F4914F6CDD1DULL ^ (n * 0x9E3779B97F4A7C15ULL); if (!seed) seed = 1; }
    bool sounding() const { for (const Voice &v : voice) if (v.live) return true; return false; }

    void process(float *L, float *R, int n) {
        for (float &k : keyLevel) k = 0;
        float most = 0;
        for (int done = 0; done < n;) {
            const int m = std::min(kChunk, n - done);
            chunk(m);
            for (int i = 0; i < m; i++) { L[done + i] = outL[i]; if (R) R[done + i] = outR[i]; else L[done + i] = 0.5f * (outL[i] + outR[i]); most = std::max(most, std::fabs(outL[i])); }
            done += m;
        }
        int sounding = 0; const Voice *loudest = nullptr;
        for (const Voice &v : voice) if (v.live) {
            keyLevel[v.key] = std::min(1.0f, 0.15f + 0.85f * v.loud); sounding += v.count;
            if (!loudest || v.loud > loudest->loud) loudest = &v;
        }
        playersNow = sounding; levelNow = std::min(1.0f, most * 2);
        deskNow[0] = loudest ? loudest->desk[0] : 0; deskNow[1] = loudest ? loudest->desk[1] : 0;
    }

private:
    struct Seat {   // one player on one key
        float ratio = 1, gain = 0, detune = 0, pan = 0;
        float phase = 0, step = 0;          // the sawtooth
        float now = 0, nowStep = 0;         // how loud this player is, and its move a sample
        float vibPhase = 0, vibRate = 1, vibSwing = 1;
        float drift = 0, driftTo = 0, driftLeft = 0;
        float swell = 0, swellTo = 0, swellLeft = 0;   // the bow arm's level wander, -1..1 of swellDb
        float wait = 0, waitOwn = 0, scoop = 1;
    };
    struct Voice {
        bool live = false, gate = false; int key = 0, count = 0, desk[2] = {0, 0}; uint64_t born = 0;   // desk: players on the note, an octave up
        float hard = 1, level = 1, loud = 0, heldS = 0; double t = 0;   // heldS: how long it was held when let go
        float noiseNow = 0, noiseStep = 0, noiseHp[2] = {0, 0};
        float shade = 0, shadeTo = 0, shadeLeft = 0;   // the key's brightness wander, -1..1 of shadeOct
        frost::Biquad lp[2];
        Seat seat[kSeats];
    };

    float rnd() {   // 0..1, the same run of numbers after every reset()
        seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
        return (float)((seed >> 40) * (1.0 / 16777216.0));
    }

    // the slow things, every kTick samples: each player's pitch and loudness, each key's low-pass and bow noise
    void tick() {
        const Sound &s = row();
        const double dt = kTick / sr;
        const double tune = std::pow(2.0, held(knobs.tune, -100, 100) / 1200.0);
        wheelNow += (wheel * 2 - wheelNow) * (1 - std::exp(-dt / 0.005));
        const float spread = s.spreadCents * held(knobs.spread, 0, 3);
        const float swing = s.vibCents * held(knobs.vibrato, 0, 3) * (1 + 2 * mod);
        const double attack = timesOf(knobs.attack, -3, 3);
        const double release = timesOf(knobs.release, -2, 4);
        const float driftK = 1 - (float)std::exp(-dt * kTau * std::max(0.05f, s.driftHz));
        const float swellK = 1 - (float)std::exp(-dt * kTau * std::max(0.05f, s.swellHz));
        const float shadeK = 1 - (float)std::exp(-dt * kTau * std::max(0.05f, s.shadeHz));
        const float bow = held(knobs.bow, 0, 3);
        const float stagger = 0.001f * s.staggerMs * (float)attack;
        for (Voice &v : voice) {
            if (!v.live) continue;
            v.t += dt;
            const double hz = keyHz(v.key + wheelNow) * tune;
            // a note comes on faster the harder it is played: a held line swells, a stab bites
            const double onS = 0.001 * s.onSoftMs * std::pow((double)s.onHardMs / s.onSoftMs, (double)v.hard) * attack;
            const float onK = 1 - (float)std::exp(-dt / (onS / 3));
            // and goes faster the shorter it was held: a stab is stopped on the string, a held note lifts off
#ifndef FS_LETGO_CONTROL
            const double longer = held((float)(std::log(std::max(1e-3f, v.heldS) / kShortS) / std::log(kLongS / kShortS)), 0, 1);
#else       // the let-go check's failing control (tools/stringstest): every note lets go as a held one
            const double longer = 1;
#endif
            const double offS = 0.001 * s.offShortMs * std::pow((double)s.offMs / s.offShortMs, longer) * release;
            const float offK = 1 - (float)std::exp(-dt / (offS / 3));
            // the vibrato comes in after the note has started
            const float vibIn = held((float)((v.t * 1000 - s.vibDelayMs) / std::max(1.0f, s.vibRiseMs)), 0, 1);
            const float scoopNow = s.scoopCents * (float)std::exp(-v.t * 1000 / std::max(1.0f, s.scoopMs));
            float sum = 0, full = 0;
            for (int i = 0; i < v.count; i++) {
                Seat &p = v.seat[i];
                // its pitch: its own place out of tune, its slow wander, its vibrato, the scoop up to the note
                p.driftLeft -= (float)(dt * s.driftHz * 2);
                if (p.driftLeft <= 0) { p.driftTo = rnd() * 2 - 1; p.driftLeft += 0.5f + rnd(); }
                p.drift += (p.driftTo - p.drift) * driftK;
                p.vibPhase += (float)(kTau * s.vibHz * p.vibRate * dt); if (p.vibPhase > kTau) p.vibPhase -= (float)kTau;
                const float cents = p.detune * spread + p.drift * s.driftCents * std::min(1.0f, held(knobs.spread, 0, 3)) +
                                    std::sin(p.vibPhase) * swing * p.vibSwing * vibIn - scoopNow * p.scoop;
                const double x = cents * (0.6931471805599453 / 1200);
                p.step = (float)(hz * p.ratio * (1 + x + 0.5 * x * x) / sr);
                // its loudness: on once its turn has come, off when the key is let go
                float to = 0;
                if (v.gate) { if (p.wait * stagger <= v.t) to = p.gain; }
                if (s.swellDb > 0) {   // the bow arm: this player's level wanders, new targets swellHz times a second
                    p.swellLeft -= (float)(dt * s.swellHz);
                    if (p.swellLeft <= 0) { p.swellTo = rnd() * 2 - 1; p.swellLeft += 0.5f + rnd(); }
                    p.swell += (p.swellTo - p.swell) * swellK;
                    to *= std::pow(10.0f, p.swell * s.swellDb / 20);
                }
#ifndef FS_SNAP_CONTROL
                const float next = p.now + (to - p.now) * (v.gate ? onK : offK);
#else   // the click check's failing control: a let-go note is cut off at once
                const float next = v.gate ? p.now + (to - p.now) * onK : 0;
#endif
                p.nowStep = (next - p.now) / kTick;
                sum += next; full += p.gain;
            }
            v.loud = full > 0 ? sum / full : 0;
            // the low-pass: a harder key and a louder moment open it
            double hzLp = std::min(0.45 * sr, toneHz(s, knobs.bright, v.hard, v.key) * std::pow(2.0, -kOpenOct * (1 - v.loud)));
            if (s.shadeOct > 0) {   // the bow arm: the key's brightness wanders, new targets shadeHz times a second
                v.shadeLeft -= (float)(dt * s.shadeHz);
                if (v.shadeLeft <= 0) { v.shadeTo = rnd() * 2 - 1; v.shadeLeft += 0.5f + rnd(); }
                v.shade += (v.shadeTo - v.shade) * shadeK;
                hzLp = std::min(0.45 * sr, hzLp * std::exp2((double)v.shade * s.shadeOct));
            }
            v.lp[0].lowpass(hzLp, 0.7071, sr); sameNumbers(v.lp[1], v.lp[0]);
            // the bow's noise: a scratch as the note starts, and a little rosin under a held note
            const float scratch = v.gate ? s.scratch * (float)std::exp(-v.t * 1000 / std::max(1.0f, s.scratchMs)) : 0;
            const float noiseTo = bow * (scratch + s.hiss) * v.loud * (0.4f + 0.6f * v.hard);
            v.noiseStep = (noiseTo - v.noiseNow) / kTick;
            if (!v.gate && v.loud < 1e-4f) { v.live = false; v.loud = 0; }
        }
    }
    // (the other side's filter takes the same numbers and keeps what it remembers)
    static void sameNumbers(frost::Biquad &to, const frost::Biquad &from) { to.b0 = from.b0; to.b1 = from.b1; to.b2 = from.b2; to.a1 = from.a1; to.a2 = from.a2; }

    void chunk(int m) {
        const Sound &s = row();
        for (int i = 0; i < m; i++) dryL[i] = dryR[i] = 0;
        // Width: the players sit across the room up to wall to wall (1); past that, the sides are lifted (mid/side) by
        // the rest, so the knob keeps moving the sound to its top whatever the sound's own width
        const float wideAll = s.width * held(knobs.width, 0, 2), wide = std::min(1.0f, wideAll), lift = std::max(1.0f, wideAll);
        const float hpK = 1 - (float)std::exp(-kTau * 1800 / sr);
        for (int done = 0; done < m;) {
            if (tickLeft == 0) { tick(); tickLeft = kTick; }
            const int run = std::min(m - done, tickLeft);
            for (Voice &v : voice) {
                if (!v.live) continue;
                float a[kTick] = {}, b[kTick] = {};
                for (int k = 0; k < v.count; k++) {
                    Seat &p = v.seat[k];
                    const float pan = p.pan * wide, gl = std::sqrt(0.5f * (1 - pan)), gr = std::sqrt(0.5f * (1 + pan));
                    float phase = p.phase, now = p.now; const float step = p.step, nowStep = p.nowStep;
                    for (int i = 0; i < run; i++) {
                        phase += step; if (phase >= 1) phase -= 1;
                        now += nowStep;
                        const float x = frost::saw(phase, step) * now;
                        a[i] += x * gl; b[i] += x * gr;
                    }
                    p.phase = phase; p.now = now;
                }
                for (int i = 0; i < run; i++) {
                    v.noiseNow += v.noiseStep;
                    if (v.noiseNow > 1e-5f) {   // the bow's noise, its low end taken away, a different run each side
                        const float n0 = (rnd() * 2 - 1) * v.noiseNow, n1 = (rnd() * 2 - 1) * v.noiseNow;
                        v.noiseHp[0] += (n0 - v.noiseHp[0]) * hpK; v.noiseHp[1] += (n1 - v.noiseHp[1]) * hpK;
                        a[i] += n0 - v.noiseHp[0]; b[i] += n1 - v.noiseHp[1];
                    }
                    dryL[done + i] += (float)v.lp[0].run(a[i]) * v.level;
                    dryR[done + i] += (float)v.lp[1].run(b[i]) * v.level;
                }
            }
            tickLeft -= run; done += run;
        }
        // ---- the body's tone bands and the low cut
        const float bodyKnob = held(knobs.body, 0, 2);
        if (bodyKnob != bodyAt || bodyOf != cur || trial) {
            for (int c = 0; c < 2; c++) for (int k = 0; k < kBands; k++) body[c][k].peak(kBandHz[k], kBandQ, s.band[k] * bodyKnob, sr);
            bodyAt = bodyKnob; bodyOf = cur;
        }
        if (s.lowCutHz != cutAt) { for (int c = 0; c < 2; c++) cut[c].highpass(s.lowCutHz, 0.7071, sr); cutAt = s.lowCutHz; }
        for (int i = 0; i < m; i++) {
            double l = dryL[i], r = dryR[i];
            for (int k = 0; k < kBands; k++) { l = body[0][k].run(l); r = body[1][k].run(r); }
            l = cut[0].run(l); r = cut[1].run(r);
            const double mid = 0.5 * (l + r), side = 0.5 * (l - r) * lift;
            dryL[i] = (float)(mid + side); dryR[i] = (float)(mid - side);
        }
        // ---- the room, and out
        const float roomMix = s.room * held(knobs.room, 0, 2) * kRoomLevel;
        for (int i = 0; i < m; i++) send[i] = 0.5f * (dryL[i] + dryR[i]) * roomMix;
        rev.process(send, wetL, wetR, (size_t)m);
        const float vol = (float)std::pow(10.0, (held(knobs.volumeDb, -36, 12) + s.trimDb) / 20.0);
        for (int i = 0; i < m; i++) { outL[i] = (dryL[i] + wetL[i]) * vol; outR[i] = (dryR[i] + wetR[i]) * vol; }
    }

    static constexpr double kBandQ = 1.1;        // each tone band's width: neighbours meet without a dip
    static constexpr double kOpenOct = 1.0;      // how far the low-pass opens as a note comes on, octaves
    static constexpr float kRoomLevel = 1.0f;    // the booth reverb's level against its send: left at 1, so a sound's `room`
                                                 // alone sets it (Canned Heat's was fitted to the record's fall after a cut)

    double sr = 48000; int cur = 0; const Sound *trial = nullptr;
    Voice voice[kVoices];
    uint64_t seed = 0x2545F4914F6CDD1DULL, order = 0; long clock = 0; int tickLeft = 0;
    float wheel = 0, mod = 0; double wheelNow = 0;
    frost::Biquad body[2][kBands], cut[2]; float bodyAt = -1e9f, cutAt = -1; int bodyOf = -1;
    boothfx::Reverb rev;
    float dryL[kChunk], dryR[kChunk], send[kChunk], wetL[kChunk], wetR[kChunk], outL[kChunk], outR[kChunk];
};

}  // namespace fstr
