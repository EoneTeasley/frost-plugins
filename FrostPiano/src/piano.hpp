// FROST PIANO's engine: a piano made of strings, not recordings. Header-only, no SDK, no Objective-C: the Audio Unit
// (au/PianoAU.cpp) and the tools (tools/*.cpp) all include it. WHICH piano it is comes from one row of src/pianos.hpp.
//
// A key is one to three STRINGS (one in the low bass, two above it, three from B2 up), each a loop the sound runs round:
//   - the loop's length is the note; a tuning all-pass sets the fraction of a sample, so every key is in tune to well
//     under a cent before the piano's own out-of-tune numbers are added (a key's drift, and each string's unison offset);
//   - a low-pass in the loop makes the note die (the row's ring times) and its overtones die sooner (highLoss);
//   - a few all-passes in the loop make the string STIFF: its overtones run sharp, as a real piano's do (stretch);
//   - the HAMMER is a short blow put into every string of the key: harder playing makes it shorter (brighter), and it
//     lands at `strike` along the string. A key struck again while it rings is hit again, as a real one is;
//   - letting the key go drops the DAMPER on it (Release seconds), unless the pedal (CC 64) is down; the top octave and
//     a half has no dampers, as on a real piano.
// What the strings give goes through the piano's CASE (low cut, high cut, eight bands, a little drive), an optional
// WOBBLE (an old tape's slow pitch drift), and the ROOM (the booth's own reverb, FrostBoothFX/src/boothfx.hpp).
// "Circuits are guides" (SUITE.md): nothing here solves anything per sample; a string is a delay line and five small
// filters. tools/pianotest.cpp measures the tuning, the stretch, the ring times and the share of a core it takes.
//
// process(), noteOn(), noteOff() and pedal() never allocate or lock. prepare() and setPiano() do the sums for all 88
// keys (a few milliseconds): prepare() is called off the audio thread; setPiano() stops every note anyway.
#pragma once
#include "pianos.hpp"
#include "recorded.hpp"
#include "loop.hpp"                                  // the sums of a string's loop, and keyHz
#include "organ.hpp"                                 // a row with a Registration is a tonewheel organ (src/organ.hpp)
#include "clav.hpp"                                  // a row with a Clavinet is a Hohner Clavinet (src/clav.hpp)
#include "../../FrostSuite/kit/biquad.hpp"       // frost::BiquadF, the suite's one biquad (SUITE.md rule 6)
#include "../../FrostBoothFX/src/boothfx.hpp"      // boothfx::Reverb, the room (the booth's reverb, the same code)
#include "../../FrostCompressor/src/frostcomp.hpp" // frostcomp::Compressor, the squeeze (Frost Compressor, the same code)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace piano {

constexpr int kLowKey = 21, kHighKey = 108;   // A0..C8, a piano's 88 keys
constexpr int kNoDamperFrom = 90;             // F#6 and up ring on: no dampers there
// the knobs (the plugin sets them before each process). "x the piano's own" knobs sit at 1 for the piano as measured.
struct Knobs {
    float volumeDb = 0;      // -36..+12
    float tone = 0;          // -1 darker ... +1 brighter
    float outOfTune = 1;     // 0 perfectly in tune ... 2 twice as far out as the piano is
    float ring = 1;          // 0.25..2 x the piano's own ring time
    float release = 1;       // 0.2..4 x the piano's own damper time (a let-go note's seconds to fall 60 dB)
    float room = 1;          // 0 dry ... 2 twice the piano's own room
    float wobble = 0;        // 0 steady ... 1 an old tape's pitch drift (12 cents)
    float velocity = 0.6f;   // 0 every blow the same ... 1 soft playing is far quieter
    float width = 1;         // 0 mono ... 2 twice the piano's own width
    float hammer = 0;        // -1 softer felt ... +1 harder
    // a Clavinet's tabs and mute slider (src/pianos.hpp withTabs): each tab 0 as the row, 1 flipped; mute added to the row's
    float clavFlip[kTabs] = {0, 0, 0, 0, 0, 0};
    float clavMute = 0;
};

// how stiff a real upright's strings are at each key (B in f_n = n f_1 sqrt(1 + B n^2)): least around A2, 2.4e-4 at
// middle C, 1.7e-3 at C6, about 1e-2 at the top
inline double stiffness(int key) { return key >= 45 ? 7e-5 * std::pow(2.0, (key - 45) / 8.5) : 7e-5 * std::pow(2.0, (45 - key) / 20.0); }
// (keyHz, wander and the loop sums allpassDelay / lossDelay / lossGain / tuningCoef are in src/loop.hpp)

// What one key is at this sample rate, for this piano and these knobs: worked out once, read when the key is struck.
struct KeyPlan {
    bool ok = false;
    int strings = 0;
    double hz = 0;                 // the key's own pitch, drift included (not the strings' unison offsets)
    struct String { int delay; float tune, panL, panR, blow; double hz; } s[3];
    int stiff = 0; float stiffA = 0;    // the all-passes that make it stiff: how many, and their coefficient
    float lossP = 0, hold = 0;          // the loop's low-pass pole, and its gain while the key is held
    float lossAt1 = 1;                  // that low-pass's gain at the note itself (for the damper's sum)
    int strikeDelay = 1;                // the hammer's place along the string, in samples
    float even = 1;                     // makes up what that place takes from the note itself, so keys are even
    float blowMs = 1;                   // the hammer's time on the string at a middling blow
    float pan = 0;                      // -1 left ... +1 right
};

class Engine {
public:
    enum { kVoices = 40, kMaxStiff = 8, kChunk = 128, kBlows = 2, kNotes = 64 };
    Knobs knobs;
    float keyLevel[128] = {};   // each key's sound in the last process(), 0..1: the window lights its keys from it

    Engine() { for (int i = 0; i <= kShape; i++) shape[i] = (float)std::sin(kPi * i / kShape); }
    ~Engine() { rev.dropAll(); }
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    // Off the audio thread: sizes everything for this sample rate, builds piano `index` and its room, clears all state.
    void prepare(double sampleRate, int index = 0) {
        sr = sampleRate;
        int need = (int)std::ceil(sr / keyHz(kLowKey) * 1.06) + 8;
        size = 1; while (size < need) size <<= 1;
        mask = size - 1;
        lines.assign((size_t)kVoices * 3 * size, 0.0f);
        wobSize = 1; while (wobSize < (int)(sr * 0.012) + 8) wobSize <<= 1;
        wobL.assign(wobSize, 0.0f); wobR.assign(wobSize, 0.0f);
        rev.dropAll(); rev.setup(sr, kChunk);
        comp.prepare(sr, 2);
        org.prepare(sr);
        clv.prepare(sr);
        board = buildBoard(sr, &boardPower);
        index = std::min(kNumPianos - 1, std::max(0, index));
        rev.take(buildRoom(sr, kPianos[index]).release()); roomOf = index;
        cur = -1; setPiano(index);
        if (kPianos[index].recorded) giveRecorded(recordedIn(kPianos[index].recorded, kPianos[index].map), index);
        reset();
    }
    // Everything a note or an effect remembers is cleared: after it the engine plays exactly as a fresh one would
    // (SUITE.md rule 3: the wobble's phase and the knock's noise included).
    void reset() {
        for (auto &v : voice) v = Voice{};
        for (auto &n : note) n = Note{};
        std::fill(lines.begin(), lines.end(), 0.0f);
        std::fill(wobL.begin(), wobL.end(), 0.0f); std::fill(wobR.begin(), wobR.end(), 0.0f);
        wobW = 0; wobPhase = 0; wobDepth = 0; noise = 0x2545F491u; clock = 0; down = false;
        for (auto &c : chan) c = Channel{};
        rev.clear(); if (board) board->clear();
        org.reset();
        clv.reset();
        squeezeFor(); comp.clear();   // its settings first: clear() starts its gains from them, as a fresh engine's do
        for (float &k : keyLevel) k = 0;
        for (bool &h : heldKey) h = false;
        shaped = Knobs{}; shaped.tone = 99;   // the case is set again on the next process()
    }

    // Which piano (a row of pianos.hpp). Every note stops; its room follows when the plugin hands one over (giveRoom).
    void setPiano(int index) {
        index = std::min(kNumPianos - 1, std::max(0, index));
        if (index == cur && !trying) return;
        cur = index; trying = false; allOff(); squeezeFor(); comp.clear();
        planned = Knobs{}; planned.outOfTune = -1;   // the keys are planned again on the next process()
        shaped.tone = 99;
    }
    int piano() const { return cur; }
    const Piano &row() const { return trying ? tried : kPianos[cur]; }
    // a piano that is not in the list yet (tools/render.cpp, for tools/fit.py trying a row's numbers). Every note stops;
    // the caller hands over its room. Not for the plugin: a project could not save it.
    void tryPiano(const Piano &p) { tried = p; trying = true; allOff(); planned.outOfTune = -1; shaped.tone = 99; squeezeFor(); comp.clear(); }

    // ---- the SOUNDBOARD of a piano made of strings (added after his verdict on the first build, 2026-11-23: "it sounds
    // very keyboardy"): a string alone is a bare tone; on a piano it drives a big sheet of wood that rings back with
    // thousands of short notes of its own, and the hammer's blow knocks on that wood too. Here the wood is half a second
    // of dying noise (its low end rings 0.45 s, its top 0.12 s), the strings and each blow are played through it (the
    // booth's zero-delay convolver, the same code as the room), and that is mixed with the strings themselves.
    // The same wood every time: its noise is seeded. A recorded piano has its own real wood and does not use this.
    static constexpr double kBoardLow = 2.2, kBoardHigh = 1.5, kBoardSplit = 900, kBoardLowRing = 0.45, kBoardHighRing = 0.12;
    static std::unique_ptr<boothfx::Convolver> buildBoard(double sampleRate, double *itsPower = nullptr) {
        const size_t n = (size_t)(0.45 * sampleRate);
        std::vector<float> ir[2] = {std::vector<float>(n), std::vector<float>(n)};
        const double k = std::exp(-2 * kPi * kBoardSplit / sampleRate);
        for (int c = 0; c < 2; c++) {
            // seven tenths of each side's noise is the same on both sides: the wood is one board, heard a little apart
            uint32_t seed = c ? 0x9E3779B9u : 0x7F4A7C15u, both = 0x2545F491u; double lp = 0, power = 0;
            for (size_t i = 0; i < n; i++) {
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                both ^= both << 13; both ^= both >> 17; both ^= both << 5;
                const double white = 0.837 * ((double)(int32_t)both / 2147483648.0) + 0.548 * ((double)(int32_t)seed / 2147483648.0), t = i / sampleRate;
                lp = (1 - k) * white + k * lp;
                const double y = kBoardLow * lp * std::exp(-6.9 * t / kBoardLowRing) + kBoardHigh * (white - lp) * std::exp(-6.9 * t / kBoardHighRing);
                ir[c][i] = (float)(y * std::min(1.0, t / 0.0015));   // the wood answers a moment after the string
                power += y * y;
            }
            const float scale = (float)(1.0 / std::sqrt(power));     // as loud as what goes in, for a steady sound
            if (itsPower && c == 0) *itsPower = power;
            for (float &v : ir[c]) v *= scale;
        }
        return std::make_unique<boothfx::Convolver>(ir[0].data(), ir[1].data(), n);
    }

    // ---- the room: built off the audio thread, handed over on it
    static std::unique_ptr<boothfx::Convolver> buildRoom(double sampleRate, const Piano &p) {
        boothfx::ReverbKnobs k; k.pre = 0.02; k.size = p.roomSize; k.diff = 1; k.decay = p.roomDecay; k.damp = p.roomDamp; k.er = 0.3; k.sep = 1;
        return boothfx::buildRoom(sampleRate, k);
    }
    int roomPiano() const { return roomOf; }                      // which piano's room is sounding
    bool canTakeRoom() const { return rev.canTake(); }
    void giveRoom(boothfx::Convolver *c, int index) { rev.take(c); roomOf = index; }
    boothfx::Convolver *oldRoom() { return rev.takeRetired(); }   // to be freed off the audio thread

    // ---- a recorded piano's notes: read off the audio thread (recordedIn), handed over on it
    bool wantsRecorded() const { return row().recorded && recOf != cur; }   // this piano's recordings are not here yet
    int recordedPiano() const { return recOf; }
    void giveRecorded(const Recorded *r, int index) { for (auto &n : note) n.key = -1; rec = r; recOf = index; }
    // 0 ready to play, 1 its recordings are still being read, 2 they are not on this Mac
    int state() const { return !row().recorded ? 0 : wantsRecorded() || !rec ? 1 : rec->why.empty() ? 0 : 2; }

    // ---- playing
    void noteOn(int key, int vel) {
        if (key < kLowKey || key > kHighKey) return;
        if (vel <= 0) { noteOff(key); return; }
        if (row().organ) { heldKey[key] = true; org.noteOn(key, *row().organ, knobs.hammer); return; }   // an organ: no strings
        if (row().clav) { heldKey[key] = true; clv.noteOn(key, vel, clavRow(), clavKnobs()); return; }   // a Clavinet: its own strings
        if (row().recorded) { strike(key, vel); if (row().strings <= 0) return; }
        plan();
        const KeyPlan &k = keys[key];
        if (!k.ok) return;
        heldKey[key] = true;
        Voice *v = nullptr;
        for (auto &x : voice) if (x.key == key) { v = &x; break; }
        if (!v) {
            for (auto &x : voice) if (x.key < 0) { v = &x; break; }
            if (!v) {   // all busy: the quietest key nobody is holding, else the quietest
                for (auto &x : voice) if (!heldKey[x.key] && (!v || x.level < v->level)) v = &x;
                if (!v) for (auto &x : voice) if (!v || x.level < v->level) v = &x;
            }
            int slot = (int)(v - voice);
            *v = Voice{};
            v->key = key;
            for (int j = 0; j < k.strings; j++) {
                v->s[j].line = lines.data() + ((size_t)slot * 3 + j) * size;
                std::memset(v->s[j].line, 0, size * sizeof(float));
            }
        }
        v->age = ++clock; v->damped = false; v->gain = k.hold;
        // the blow
        float vn = std::min(1.0f, vel / 127.0f);
        const Piano &p = row();
        // (under a recording the strings' own hammer is soft: the recording has the blow)
        float hard = p.recorded ? 0.3f : std::min(1.0f, std::max(0.0f, p.hardness + 0.5f * knobs.hammer));
        float ms = k.blowMs * (1.6f - 1.2f * hard) * (1.5f - 0.9f * vn);
        double period = sr / k.hz;
        int len = (int)std::lround(std::min(ms * 0.001 * sr, 0.7 * period));
        len = std::max(2, len);
        Blow *b = &v->blow[0];
        for (auto &x : v->blow) if (!x.on) { b = &x; break; }
        if (b->on) for (auto &x : v->blow) if (x.at > b->at) b = &x;   // both busy: the one further along
        b->on = true; b->at = 0; b->len = len;
        // the same push on the string whatever the note or the blow's length: its area is a fixed share of the period
        b->amp = (float)(kBlow * std::pow(vn, 0.4f + 1.6f * knobs.velocity) * period * kPi / (2.0 * len));
        // ... and the note itself as strong whatever the blow's length: a half-sine blow of T gives cos(pi f T) / (1 - (2 f T)^2) at f
        { double ft = len / period, lost = std::fabs(std::cos(kPi * ft)) / std::max(1e-6, std::fabs(1 - 4 * ft * ft));
          if (std::fabs(ft - 0.5) < 1e-3) lost = kPi / 4;
          b->amp *= k.even / (float)std::max(0.25, lost); }
        if (p.recorded) b->amp *= p.strings;
        // the same blow knocks on the soundboard: as hard on every key (a string's blow is sized by its length, the wood's is not)
        b->thump = (float)(len / (period * k.even));
        // the knock of the hammer and the key bed, through the case
        v->knockAt = 0; v->knockAmp = 0.05f * p.knock * vn; v->knockPhase = 0;
        v->knockStep = (float)(2 * kPi * (85 + 0.9 * (key - kLowKey)) / sr);
    }
    void noteOff(int key) {
        if (key < 0 || key > 127) return;
        heldKey[key] = false;
        if (down) return;
        for (auto &v : voice) if (v.key == key) damp(v);
        for (auto &n : note) if (n.key == key) letGo(n);
        if (row().organ) org.noteOff(key, *row().organ, knobs.hammer);
        if (row().clav) clv.noteOff(key, clavRow(), clavKnobs());
    }
    // the mod wheel (CC 1): an organ's Leslie on fast at 64 and over, slow under (a piano has no use for it)
    void modWheel(int value) { org.fast(value >= 64); }
    // the right pedal (CC 64): while it is down no damper falls
    void pedal(bool isDown) {
        if (down && !isDown) {
            down = false;
            for (auto &v : voice) if (v.key >= 0 && !heldKey[v.key]) damp(v);
            for (auto &n : note) if (n.key >= 0 && !heldKey[n.key]) letGo(n);
            if (row().organ) for (int k = 0; k < 128; k++) if (!heldKey[k]) org.noteOff(k, *row().organ, knobs.hammer);   // on an organ the pedal holds keys down
            if (row().clav) for (int k = 0; k < 128; k++) if (!heldKey[k]) clv.noteOff(k, clavRow(), clavKnobs());      // and on a Clavinet (a real one has no pedal)
        }
        down = isDown;
    }
    void allOff() {
        for (auto &v : voice) v.key = -1;
        for (auto &n : note) n.key = -1;
        for (bool &h : heldKey) h = false;
        for (float &k : keyLevel) k = 0;
        down = false;
        org.allOff();
        clv.allOff();
    }
    int voicesPlaying() const { int c = org.sounding() + clv.sounding(); for (auto &v : voice) c += v.key >= 0; for (auto &n : note) c += n.key >= 0; return c; }
    const Recorded *recordings() const { return rec; }
    const KeyPlan &keyPlan(int key) { plan(); return keys[key & 127]; }

    // n frames to L and, if given, R (mono when R is null: the two sides added)
    void process(float *L, float *R, int n) {
        plan(); shapeCase();
        for (float &k : keyLevel) k = 0;
        const Piano &p = row();
        const float vol = (float)std::pow(10.0, (knobs.volumeDb + p.trimDb) / 20.0);
        const float wide = std::min(2.0f, std::max(0.0f, knobs.width)) * p.sides;
        const float send = p.roomMix * std::min(2.0f, std::max(0.0f, knobs.room)) * 1.1f;
        const float push = 1 + 6 * p.drive;
        const float wobTo = (float)(std::min(1.0f, std::max(0.0f, knobs.wobble)) * 12 * 5.776e-4 * sr / (2 * kPi * kWobHz));
        float bl[kChunk], br[kChunk], mono[kChunk], wl[kChunk], wr[kChunk];
        const bool wood = board && !p.organ && !p.clav && (!p.recorded || p.strings > 0);
        if (p.clav) clavRow();   // the tabs and the mute slider as they stand this block
        for (int at = 0; at < n; at += kChunk) {
            int m = std::min((int)kChunk, n - at);
            std::fill(bl, bl + m, 0.0f); std::fill(br, br + m, 0.0f); std::fill(hit, hit + m, 0.0f);
            for (auto &v : voice) if (v.key >= 0) run(v, bl, br, m);
            if (wood) {   // the strings and the blows through the soundboard, mixed with the strings themselves
                for (int i = 0; i < m; i++) { mono[i] = 0.5f * (bl[i] + br[i]) + kHit * p.knock * hit[i]; bl[i] *= kDry; br[i] *= kDry; }
                board->process(mono, bl, br, (size_t)m, kWood);
            }
            for (auto &n : note) if (n.key >= 0) play(n, bl, br, m);   // a recording has its own wood: it does not go through the board
            if (p.organ) org.process(*p.organ, bl, br, m, keyLevel);    // the organ (and its Leslie, if it has one), then the case
            if (p.clav) clv.process(clavNow, bl, br, m, keyLevel);      // the Clavinet (its pickups, rockers and two sides), then the case
            for (int i = 0; i < m; i++) {
                float l = bl[i], r = br[i];
                for (int c = 0; c < kFilters; c++) { l = chan[0].f[c].run(l); r = chan[1].f[c].run(r); }
                float mid = 0.5f * (l + r), side = 0.5f * (l - r) * wide;
                l = mid + side; r = mid - side;
                if (p.drive > 0) { l *= push; r *= push; l /= std::sqrt(1 + l * l) * push; r /= std::sqrt(1 + r * r) * push; }
                // the wobble: a delay that breathes (nothing at all while the knob is at 0)
                wobDepth += (wobTo - wobDepth) * 0.0005f;
                if (wobDepth > 0.01f) {
                    wobL[wobW] = l; wobR[wobW] = r;
                    float a = (float)std::sin(wobPhase), b = (float)std::sin(wobPhase * 7.3 + 1.0), c = (float)std::sin(wobPhase + 1.3);
                    l = tap(wobL, 1 + wobDepth * (1 + 0.85f * a + 0.15f * b));
                    r = tap(wobR, 1 + wobDepth * (1 + 0.85f * c + 0.15f * b));
                    wobW = (wobW + 1) & (wobSize - 1);
                    wobPhase += 2 * kPi * kWobHz / sr; if (wobPhase > 2 * kPi * 1000) wobPhase -= 2 * kPi * 1000;
                }
                bl[i] = l; br[i] = r; mono[i] = 0.5f * (l + r) * send;
            }
            rev.process(mono, wl, wr, (size_t)m);
            for (int i = 0; i < m; i++) { bl[i] += wl[i]; br[i] += wr[i]; }
            if (p.squeeze > 0) {   // the piano and its room, squeezed together like a finished record
                squeezeFor();
                float *both[2] = {bl, br};
                comp.process(both, both, 2, nullptr, 0, m);
            }
            for (int i = 0; i < m; i++) {
                float l = bl[i] * vol, r = br[i] * vol;
                if (R) { L[at + i] = l; R[at + i] = r; } else L[at + i] = 0.5f * (l + r);
            }
        }
    }

private:
    enum { kShape = 1024, kFilters = 13 };
    static constexpr double kBlow = 0.1;      // the blow's size: with a row's trimDb at 0, ten keys at full force peak near -6 dBFS
    static constexpr double kWobHz = 0.6;
    static constexpr float kDry = 0.55f, kWood = 0.8f, kHit = 0.9f;   // the strings themselves, the soundboard's answer, the blow on the wood
    static constexpr double kTopDb = 3;       // how much weaker the top key is than the bottom one (tools/pianotest.cpp prints every key)

    struct Blow { bool on = false; int at = 0, len = 2; float amp = 0, thump = 0; };
    struct String { float *line = nullptr; float zt = 0, zl = 0, zs[kMaxStiff] = {}; };
    struct Voice {
        int key = -1; unsigned long age = 0; int w = 0, quiet = 0; bool damped = false; float gain = 0, level = 0, top = 0;
        String s[3]; Blow blow[kBlows];
        int knockAt = 1 << 30; float knockAmp = 0, knockPhase = 0, knockStep = 0, knockLp = 0;
    };
    struct Channel { frost::BiquadF f[kFilters]; };
    // a recorded note sounding: up to three copies of one recording, each at its own pitch and place
    struct Copy { double at = 0, step = 1; float gl = 0, gr = 0; bool on = false; };
    struct Note {
        int key = -1; const Zone *zone = nullptr; const Take *take = nullptr;
        Copy copy[3]; int copies = 1;
        float env = 1, fall = 1, loopFall = 1, level = 0;   // env is multiplied by fall every sample (and by loopFall once looping)
        bool looping = false, gone = false; unsigned long age = 0;
    };
    static constexpr double kRecorded = 0.5;   // a recorded note's level: its files peak near full scale

    // seconds for a key to fall 60 dB by the row (its three ring times joined over the keys), times the Ring knob; 0 when
    // the row leaves the ring alone
    double ringOf(int key) const {
        const Piano &p = row();
        if (p.ringLow <= 0 || p.ringMid <= 0 || p.ringHigh <= 0) return 0;
        const double lo = std::log(p.ringLow), mid = std::log(p.ringMid), hi = std::log(p.ringHigh);
        return std::min(2.0f, std::max(0.25f, knobs.ring)) * std::exp(key <= 60 ? lo + (mid - lo) * (key - kLowKey) / (60.0 - kLowKey) : mid + (hi - mid) * (key - 60) / (kHighKey - 60.0));
    }
    // the squeeze's settings for this piano (Frost Compressor's GLUE; no ceiling, no look-ahead: nothing is delayed)
    void squeezeFor() {
        const Piano &p = row(); frostcomp::Settings &c = comp.s;
        c.mode = frostcomp::kGlue; c.threshold = -34; c.ratio = 1 + 3.0 * p.squeeze; c.attack_ms = 1.0; c.release_ms = 180;
        c.makeup_db = 7.0 * p.squeeze; c.ceiling = false; c.lookahead = false; c.autogain = false; c.mix = 1;
    }
    // seconds for a let-go note to fall 60 dB: the piano's own dampers, times the Release knob
    double damperTime() const { return std::max(0.03, (double)row().release * std::min(4.0f, std::max(0.2f, knobs.release))); }
    float perSample(double dbPerSecond) const { return (float)std::pow(10.0, -dbPerSecond / (20.0 * sr)); }
    void letGo(Note &n) {
        if (n.key >= kNoDamperFrom || n.gone) return;
        n.fall = std::min(n.fall, perSample(60.0 / damperTime())); n.gone = true;   // never slower than it was already dying
    }
    // strike a key of a recorded piano
    void strike(int key, int vel) {
        if (!rec || !rec->why.empty() || wantsRecorded()) return;
        const Piano &p = row();
        const float vn = std::min(1.0f, vel / 127.0f);
        // which loudness of recording: a harder hammer reaches the hard recordings at a softer blow
        const int as = std::min(127, std::max(1, (int)std::lround(vel + (p.hardness - 0.5f) * 60 + knobs.hammer * 40)));
        const Zone *z = rec->find(key, as);
        if (!z) return;
        heldKey[key] = true;
        for (auto &n : note) if (n.key == key && !n.gone) { n.fall = perSample(60.0 / 0.08); n.gone = true; }   // the same strings, struck again
        Note *n = nullptr;
        for (auto &x : note) if (x.key < 0) { n = &x; break; }
        if (!n) {   // all busy: the quietest one already let go, else the quietest
            for (auto &x : note) if (x.gone && (!n || x.level < n->level)) n = &x;
            if (!n) for (auto &x : note) if (!n || x.level < n->level) n = &x;
        }
        *n = Note{};
        n->key = key; n->zone = z; n->take = &rec->takes[z->take]; n->age = ++clock;
        const double far = std::min(2.0f, std::max(0.0f, knobs.outOfTune));
        const double drift = (wander(p.seed, key, 0) * 2 - 1) * p.driftCents * far;
        n->copies = p.unisonCents * far < 0.3 ? 1 : key < 30 ? 1 : key < 47 ? 2 : 3;
        static const double spread3[3] = {-1.0, 0.12, 0.86}, spread2[2] = {-0.55, 0.6}, side3[3] = {-1, 0, 1}, side2[2] = {-0.7, 0.7};
        static const float share3[3] = {0.63f, 0.57f, 0.52f}, share2[2] = {0.75f, 0.66f};
        const float gain = (float)(kRecorded * std::pow(10.0, z->volumeDb / 20.0) * std::pow(vn, 0.4f + 1.6f * knobs.velocity));
        const double pan = (key - 64.5) / 43.5 * 0.35;
        for (int j = 0; j < n->copies; j++) {
            Copy &c = n->copy[j];
            double off = n->copies == 3 ? spread3[j] : n->copies == 2 ? spread2[j] : 0;
            off *= p.unisonCents * far * (0.55 + 0.9 * wander(p.seed, key, 1 + j));
            c.step = std::pow(2.0, ((key - z->root) * 100.0 + z->tuneCents + drift + off) / 1200.0) * n->take->rate / sr;
            // a two-sided recording keeps its own left and right (its real width); its copies only lean a little apart.
            // a one-sided one is placed, as a string is.
            const bool two = !n->take->r.empty();
            double place = std::min(1.0, std::max(-1.0, (two ? 0.3 : 1.0) * pan + (n->copies == 3 ? side3[j] : n->copies == 2 ? side2[j] : 0) * (two ? 0.3 : 0.6) * p.width));
            float share = gain * (n->copies == 3 ? share3[j] : n->copies == 2 ? share2[j] : 1.0f) * (two ? 1.4142f : 1.0f);
            c.gl = share * (float)std::cos((place + 1) * kPi / 4); c.gr = share * (float)std::sin((place + 1) * kPi / 4);
            c.at = 0; c.on = true;
        }
        // the row's ring: if this piano is to die sooner than the recorded one did, the difference is taken off
        const double ring = ringOf(key);
        const double want = ring > 0 ? 60.0 / ring : z->fall / std::min(2.0f, std::max(0.25f, knobs.ring));
        n->fall = perSample(std::max(0.0, want - z->fall));
        n->loopFall = perSample(z->fall);
    }
    // one recorded note for m frames, added to the two sides
    void play(Note &n, float *outL, float *outR, int m) {
        const Zone &z = *n.zone; const float *d = n.take->d.data(); const long size = (long)n.take->d.size();
        const float *d2 = n.take->r.empty() ? d : n.take->r.data();   // the right side (the same one for a mono file)
        const double loopLen = (double)(z.loopEnd - z.loopStart);
        float peak = 0; bool any = false;
        for (int j = 0; j < n.copies; j++) {
            Copy &c = n.copy[j]; if (!c.on) continue;
            float env = n.env; double at = c.at;
            for (int i = 0; i < m; i++) {
                if (z.loop && at >= z.loopEnd) { at -= loopLen; if (j == 0) n.looping = true; }
                long k = (long)at;
                if (k >= size - 2) { c.on = false; break; }
                // a smooth curve through the four samples around the point (Catmull-Rom)
                const float t = (float)(at - k), a = k > 0 ? d[k - 1] : 0.0f, b = d[k], e = d[k + 1], f = d[k + 2];
                const float y = b + 0.5f * t * (e - a + t * (2 * a - 5 * b + 4 * e - f + t * (3 * (b - e) + f - a)));
                float y2 = y;
                if (d2 != d) { const float a2 = k > 0 ? d2[k - 1] : 0.0f, b2 = d2[k], e2 = d2[k + 1], f2 = d2[k + 2];
                               y2 = b2 + 0.5f * t * (e2 - a2 + t * (2 * a2 - 5 * b2 + 4 * e2 - f2 + t * (3 * (b2 - e2) + f2 - a2))); }
                outL[i] += y * env * c.gl; outR[i] += y2 * env * c.gr;
                peak = std::max(peak, std::max(std::fabs(y), std::fabs(y2)) * env);
                env *= n.fall; if (n.looping) env *= n.loopFall;
                at += c.step;
            }
            c.at = at; any = any || c.on;
            if (j == n.copies - 1) n.env = env;
        }
        if (n.copies > 1 && !n.copy[n.copies - 1].on) { float e = n.env; for (int i = 0; i < m; i++) { e *= n.fall; if (n.looping) e *= n.loopFall; } n.env = e; }
        n.level = peak;
        keyLevel[n.key] = std::max(keyLevel[n.key], std::min(1.0f, peak * 3));
        if (!any || n.env < 3e-5f) n.key = -1;
    }

    void damp(Voice &v) {
        if (v.key >= kNoDamperFrom || v.damped) return;
        const KeyPlan &k = keys[v.key];
        double g = std::pow(10.0, -3.0 / (k.hz * damperTime())) / k.lossAt1;
        v.gain = (float)std::min((double)k.hold, g); v.damped = true;
    }
    float tap(const std::vector<float> &d, float back) const {
        float at = (float)wobW - back; int i = (int)std::floor(at); float t = at - i;
        return d[i & (wobSize - 1)] * (1 - t) + d[(i + 1) & (wobSize - 1)] * t;
    }

    // one key's strings for m frames, added to the two sides
    void run(Voice &v, float *outL, float *outR, int m) {
        const KeyPlan &k = keys[v.key];
        float e[kChunk]; std::fill(e, e + m, 0.0f);
        bool blowing = false;
        for (auto &b : v.blow) {
            if (!b.on) continue;
            const float step = (float)kShape / b.len;
            for (int i = 0; i < m; i++) {
                int a = b.at + i, c = a - k.strikeDelay;
                if (a < b.len) { float push = b.amp * shape[(int)(a * step)]; e[i] += push; hit[i] += push * b.thump; }
                if (c >= 0 && c < b.len) e[i] -= 0.95f * b.amp * shape[(int)(c * step)];   // the blow's echo off the near end
            }
            b.at += m; if (b.at - k.strikeDelay >= b.len) b.on = false; else blowing = true;
        }
        float peak = 0;
        const float p = k.lossP, gk = v.gain * (1 - p), a = k.stiffA; const int ns = k.stiff;
        for (int j = 0; j < k.strings; j++) {
            String &s = v.s[j]; const auto &sp = k.s[j];
            float *line = s.line; int w = v.w; const int back = sp.delay; const float c = sp.tune, blow = sp.blow, gl = sp.panL, gr = sp.panR;
            float zt = s.zt, zl = s.zl;
            for (int i = 0; i < m; i++) {
                float x = line[(w - back) & mask];
                for (int d = 0; d < ns; d++) { float y = a * x + s.zs[d]; s.zs[d] = x - a * y; x = y; }
                float y = c * x + zt; zt = x - c * y;
                zl = gk * y + p * zl;
                line[w] = zl + e[i] * blow;
                outL[i] += zl * gl; outR[i] += zl * gr;
                peak = std::max(peak, std::fabs(zl));
                w = (w + 1) & mask;
            }
            s.zt = zt; s.zl = zl;
        }
        v.w = (v.w + m) & mask;
        // the knock: a low thump and a little noise, 60 ms
        const int knockLen = (int)(0.06 * sr);
        if (v.knockAt < knockLen) {
            const float fall = (float)std::exp(-1.0 / (0.012 * sr));
            float env = v.knockAmp * (float)std::exp(-v.knockAt / (0.012 * sr));
            const float gl = (float)std::cos((k.pan + 1) * kPi / 4), gr = (float)std::sin((k.pan + 1) * kPi / 4);
            for (int i = 0; i < m && v.knockAt < knockLen; i++, v.knockAt++) {
                noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
                v.knockLp += 0.12f * ((float)(int32_t)noise * (1.0f / 2147483648.0f) - v.knockLp);
                float y = env * (std::sin(v.knockPhase) + 1.5f * v.knockLp);
                v.knockPhase += v.knockStep; env *= fall;
                outL[i] += y * gl; outR[i] += y * gr;
            }
            blowing = true;
        }
        v.level = peak;
        keyLevel[v.key] = std::max(keyLevel[v.key], std::min(1.0f, peak * 6));
        // rung out: 90 dB under its own loudest, for longer than the sound takes to come round the string twice (a bass
        // string is silent at its far end for a whole trip after the blow), then the voice is free
        v.top = std::max(v.top, peak);
        v.quiet = blowing || peak >= std::max(1e-9f, v.top * 3e-5f) ? 0 : v.quiet + m;
        if (v.quiet > 2 * k.s[0].delay + 64) v.key = -1;
    }

    // ---- the plan for all 88 keys (when the piano, the sample rate or a tuning knob has changed)
    void plan() {
        if (planned.outOfTune == knobs.outOfTune && planned.ring == knobs.ring) return;
        planned.outOfTune = knobs.outOfTune; planned.ring = knobs.ring;
        const Piano &p = row();
        const double far = std::min(2.0f, std::max(0.0f, knobs.outOfTune)), ringX = std::min(2.0f, std::max(0.25f, knobs.ring));
        frost::BiquadF asIs[kFilters]; caseFor(0, asIs);
        for (int key = kLowKey; key <= kHighKey; key++) {
            KeyPlan &k = keys[key]; k = KeyPlan{};
            const double drift = (wander(p.seed, key, 0) * 2 - 1) * p.driftCents * far;
            k.hz = keyHz(key) * std::pow(2.0, drift / 1200);
            const double w1 = 2 * kPi * k.hz / sr, period = sr / k.hz;
            k.strings = key < 30 ? 1 : key < 47 ? 2 : 3;
            k.pan = (float)((key - 64.5) / 43.5 * 0.35);
            // how long it rings: the row's three times, joined in straight lines over the keys (in log time)
            const double lo = std::log(p.ringLow), mid = std::log(p.ringMid), hi = std::log(p.ringHigh);
            const double t1 = ringX * std::exp(key <= 60 ? lo + (mid - lo) * (key - kLowKey) / (60.0 - kLowKey) : mid + (hi - mid) * (key - 60) / (kHighKey - 60.0));
            // the loop's low-pass: the note itself falls 60 dB in t1, and the sound at 2 kHz (for a high key: an octave
            // above the note, as far as there is room) in less, by highLoss. A fixed pitch, not a fixed overtone: on a
            // real piano a bass string's overtones ring nearly as long as its note, and it is height that dies sooner.
            const double wb = std::min(std::max(2 * kPi * 2000 / sr, 2 * w1), 0.8 * kPi);
            const double g1 = std::pow(10.0, -3.0 / (k.hz * t1)), gb = std::pow(10.0, -3.0 / (k.hz * t1 * (1 - 0.8 * p.highLoss)));
            double a = 0, b = 0.98;
            for (int it = 0; it < 40; it++) { double m = 0.5 * (a + b); (lossGain(m, wb) / lossGain(m, w1) > gb / g1 ? a : b) = m; }
            double pole = 0.5 * (a + b);
            if (g1 / lossGain(pole, w1) > 0.99995) {   // the loop may never gain: less of the low-pass until it does not
                a = 0; b = pole;
                for (int it = 0; it < 40; it++) { double m = 0.5 * (a + b); (g1 / lossGain(m, w1) > 0.99995 ? b : a) = m; }
                pole = a;
            }
            k.lossP = (float)pole; k.lossAt1 = (float)lossGain(pole, w1); k.hold = (float)std::min(0.99995, g1 / lossGain(pole, w1));
            // the stiffness: the few all-passes whose delay falls off with pitch most like a stiff string's would
            const double B = stiffness(key) * p.stretch;
            const int top = std::min(16, (int)(0.35 * kPi / w1));   // the overtones that count: up to 8.4 kHz at 48 kHz
            double best = 0; int bestN = 0; double bestA = 0;
            if (B > 0 && top >= 3) {
                auto miss = [&](int count, double coef) {
                    double sum = 0, wsum = 0, at1 = count ? allpassDelay(coef, w1) : 0;
                    for (int nth = 2; nth <= top; nth++) {
                        double shrink = std::sqrt(1 + B) / std::sqrt(1 + B * nth * nth);            // the loop that overtone needs, over the note's
                        double got = count ? count * (at1 - allpassDelay(coef, w1 * nth / shrink)) : 0;
                        double cents = 1731.0 * (got - period * (1 - shrink)) / period;
                        sum += cents * cents / nth; wsum += 1.0 / nth;
                    }
                    return std::sqrt(sum / wsum) + 0.4 * count;   // each all-pass costs time on every sample: it must earn it
                };
                best = miss(0, 0);
                static const int counts[] = {1, 2, 3, 4, 6, 8};
                for (int count : counts) for (int q = 1; q <= 19; q++) {
                    double coef = -0.05 * q;
                    if (count * allpassDelay(coef, w1) > period - 6) continue;
                    double m = miss(count, coef);
                    if (m < best) { best = m; bestN = count; bestA = coef; }
                }
            }
            k.stiff = bestN; k.stiffA = (float)bestA;
            // the hammer
            k.strikeDelay = std::max(1, (int)std::lround(p.strike * period));
            k.even = (float)(1.0 / std::max(0.25, std::sqrt(1 - 1.9 * std::cos(w1 * k.strikeDelay) + 0.9025)));   // 1 / |1 - 0.95 e^-jwD|
            k.blowMs = (float)std::min(3.5 * std::pow(7.0, -(key - kLowKey) / 87.0), 600.0 / k.hz);
            // EVERY KEY ABOUT AS LOUD AS THE NEXT, whatever the piano's case does. The level a middling blow on this key
            // would have after the case (at Tone 0) is worked out overtone by overtone (the blow's own spectrum, the hammer's
            // place, the case), and the blow is sized so that level is the same on every key, less kTopDb by the top key
            // (a real piano's treble is the weaker). A new piano's bands so never make one octave shout.
            {
                const double hard = std::min(1.0f, std::max(0.0f, p.hardness));
                const double ft = std::min(k.blowMs * (1.6 - 1.2 * hard) * 0.87 * 0.001 * k.hz, 0.7);   // blow length over the period, velocity 90
                auto blowAt = [&](int nth) { double x = nth * ft; return std::fabs(x - 0.5) < 1e-3 ? kPi / 4 : std::fabs(std::cos(kPi * x)) / std::max(1e-6, std::fabs(1 - 4 * x * x)); };
                double sum = 0; const double first = std::max(0.25, blowAt(1));
                for (int nth = 1; nth <= 80 && nth * w1 < 0.9 * kPi; nth++) {
                    double comb = std::sqrt(1 - 1.9 * std::cos(nth * w1 * k.strikeDelay) + 0.9025);
                    double part = blowAt(nth) / first * comb * k.even * caseGain(asIs, nth * w1) * woodGain(nth * w1);
                    sum += part * part;
                }
                k.even *= (float)std::min(20.0, std::max(0.05, std::pow(10.0, -kTopDb * (key - kLowKey) / 87.0 / 20.0) / std::sqrt(std::max(1e-12, sum))));
            }
            // each string: its own pitch, its place left to right, its share of the blow
            static const double spread3[3] = {-1.0, 0.12, 0.86}, spread2[2] = {-0.55, 0.6};
            // (the shares squared add to 1 for any count: once the strings drift apart in phase a key is as loud with one as with
            // three, and three in step at the blow are the louder attack a real trichord has)
            static const float blow3[3] = {0.63f, 0.57f, 0.52f}, blow2[2] = {0.75f, 0.66f};
            static const double side3[3] = {-1, 0, 1}, side2[2] = {-0.7, 0.7};
            k.ok = true;
            for (int j = 0; j < k.strings; j++) {
                auto &s = k.s[j];
                double off = k.strings == 3 ? spread3[j] : k.strings == 2 ? spread2[j] : 0;
                off *= p.unisonCents * far * (0.55 + 0.9 * wander(p.seed, key, 1 + j));
                s.hz = k.hz * std::pow(2.0, off / 1200);
                s.blow = k.strings == 3 ? blow3[j] : k.strings == 2 ? blow2[j] : 1.0f;
                double place = k.pan + (k.strings == 3 ? side3[j] : k.strings == 2 ? side2[j] : 0) * 0.6 * p.width;
                place = std::min(1.0, std::max(-1.0, place));
                s.panL = (float)std::cos((place + 1) * kPi / 4); s.panR = (float)std::sin((place + 1) * kPi / 4);
                // the loop: whole samples, and a tuning all-pass for the rest (its own delay at this pitch, found exactly)
                const double w = 2 * kPi * s.hz / sr;
                const double want = sr / s.hz - k.stiff * allpassDelay(k.stiffA, w) - lossDelay(pole, w);
                s.delay = (int)std::floor(want - 0.25);
                s.tune = (float)tuningCoef(want - s.delay, w);
                if (s.delay < 2 || s.delay >= size - 2) k.ok = false;
            }
        }
    }

    // ---- the case: the row's cuts and bands, moved by Tone
    void caseFor(float tone, frost::BiquadF *f) const {
        const Piano &p = row();
        f[0].highpass(p.lowCut, 0.707, sr);
        const double cut = std::min(0.45 * sr, p.highCut * std::pow(2.0, 0.9 * tone));
        f[1].lowpass(cut, 0.54, sr); f[2].lowpass(cut, 1.31, sr);   // the two halves of a fourth-order Butterworth
        for (int i = 0; i < kBands; i++) { if (std::fabs(p.band[i].db) > 0.05f) f[3 + i].peak(p.band[i].hz, p.band[i].q, p.band[i].db, sr); else f[3 + i].identity(); }
        if (std::fabs(tone) > 0.01f) f[11].highshelf(1200, 0.707, 10 * tone, sr); else f[11].identity();
        if (std::fabs(p.air) > 0.05f) f[12].highshelf(6000, 0.707, p.air, sr); else f[12].identity();
    }
    // what the soundboard and the strings beside it do to the level of a steady tone at w (from how the board's noise
    // was made: its two halves, how long each rings, and the power it was scaled by)
    double woodGain(double w) const {
        if ((row().recorded && row().strings <= 0) || boardPower <= 0) return 1;
        const double k = std::exp(-2 * kPi * kBoardSplit / sr), den = 1 - 2 * k * std::cos(w) + k * k;
        const double low = (1 - k) * (1 - k) / den, high = k * k * (2 - 2 * std::cos(w)) / den;
        const double tone = (kBoardLow * kBoardLow * low * kBoardLowRing + kBoardHigh * kBoardHigh * high * kBoardHighRing) * sr / (13.8 * 3) / boardPower;
        return std::sqrt(kDry * kDry + kWood * kWood * tone);
    }
    // what those filters do to the level at w radians per sample
    static double caseGain(const frost::BiquadF *f, double w) {
        const std::complex<double> z1 = std::polar(1.0, -w), z2 = std::polar(1.0, -2 * w);
        double g = 1;
        for (int i = 0; i < kFilters; i++) g *= std::abs(((double)f[i].b0 + (double)f[i].b1 * z1 + (double)f[i].b2 * z2) / (1.0 + (double)f[i].a1 * z1 + (double)f[i].a2 * z2));
        return g;
    }
    void shapeCase() {
        if (shaped.tone == knobs.tone) return;
        shaped.tone = knobs.tone;
        frost::BiquadF f[kFilters];
        caseFor(std::min(1.0f, std::max(-1.0f, knobs.tone)), f);
        for (auto &c : chan) for (int i = 0; i < kFilters; i++) { auto keep = c.f[i]; c.f[i] = f[i]; c.f[i].z1 = keep.z1; c.f[i].z2 = keep.z2; }
    }

    double sr = 48000;
    int cur = -1, roomOf = -1, size = 4096, mask = 4095;
    KeyPlan keys[128];
    Piano tried{}; bool trying = false;
    Knobs planned, shaped;
    Voice voice[kVoices];
    std::unique_ptr<boothfx::Convolver> board; float hit[kChunk] = {}; double boardPower = 0;
    Note note[kNotes];
    const Recorded *rec = nullptr; int recOf = -1;
    std::vector<float> lines;
    bool heldKey[128] = {};
    bool down = false;
    unsigned long clock = 0;
    uint32_t noise = 0x2545F491u;
    float shape[kShape + 1];
    Channel chan[2];
    std::vector<float> wobL, wobR; int wobSize = 1024, wobW = 0; double wobPhase = 0; float wobDepth = 0;
    boothfx::Reverb rev;
    frostcomp::Compressor comp;
    organ::Organ org;
    clav::Clav clv;
    // the knobs a Clavinet reads: Hammer is its tangent's tip, Out of tune its second take's distance, Touch its velocity
    clav::Play clavKnobs() const { return clav::Play{knobs.outOfTune, knobs.ring, knobs.release, knobs.hammer, knobs.velocity}; }
    // the row's Clavinet as its tabs and mute slider make it (src/pianos.hpp withTabs): read at each key and each block
    Clavinet clavNow{};
    const Clavinet &clavRow() { clavNow = withTabs(*row().clav, knobs.clavFlip, knobs.clavMute); return clavNow; }
};

}  // namespace piano
