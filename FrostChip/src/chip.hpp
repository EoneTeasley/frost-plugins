// FROST CHIP: the sound engine. An old games console's sound chip, worked out the way the chip made it:
//   PULSE     a square wave at one of four widths (thin 12.5%, hollow 25%, full 50%, 75%)
//   TRIANGLE  the console's 32-step staircase triangle (soft, and it has that faint buzz)
//   SAW       a ramp (the extra chip some cartridges carried)
//   NOISE     a 15-bit shift register clocked at the note's rate: hiss, or the short 93-step loop's metal buzz
//   GENESIS FM    four sine operators bending each other's phase, in eight hook-ups, the 16-bit console's FM chip
//   GAME BOY WAVE a 32-step, 16-level wave played round and round: built-in shapes, or one you draw
//   WAVE LAND     the twelve GAME BOY shapes laid out as a land; a path across it is the wave, so moving or tilting the
//                 path melts one wave into the next (and it can travel on its own, in time with the song)
//   SCULPT        a ball you dent: the sound is the ball's OUTLINE as you see it, so a smooth ball is a pure tone, a
//                 spiky one is bright, and turning the ball brings other dents round to the edge
// and, after the voices, where you hold the sound: GRAB (tone, brightness, space) and the ROOM (where it stands round
// your head: left/right, front/back, height, or circling you in time). Left at rest they change nothing at all.
// and the tricks every old game sound is built from: a volume that falls in 16 steps, pitch that slides, sweeps and
// wobbles 60 times a second, and "arpeggios" -- one voice playing a chord's notes so fast it reads as a chord or as
// a jingle. One key can therefore be a whole sound effect.
//
// No aliasing whine: each wave is not sampled, its exact AVERAGE over every slice of time is worked out (the waves
// are flat steps or a straight ramp, so the area under them is exact), at 8x the output rate, then filtered down.
#pragma once
#include "chip_params.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <atomic>
#include "../../FrostSuite/kit/fir.hpp"   // frost::kaiserLowpassFIR, the decimator FIR (SUITE.md rule 1)

namespace chip {

static const int kVoices = 8;
static const double kPi = 3.14159265358979323846;

// a 32-step wave as levels round zero, and its running area (for the exact-average trick)
static inline void stepTable(const unsigned char lv[32], double tab[32], double cum[33]) {
    double mean = 0; for (int k = 0; k < 32; k++) mean += lv[k] / 32.0;
    for (int k = 0; k < 32; k++) tab[k] = (lv[k] - mean) / 7.5;
    cum[0] = 0; for (int k = 0; k < 32; k++) cum[k + 1] = cum[k] + tab[k] / 32.0;
}
struct Tables {
    double tri[32], triCum[33];
    double gb[kChipWaveShapes][32], gbCum[kChipWaveShapes][33];
    enum { kSin = 4096 }; float sine[kSin + 1];
    Tables() {
        for (int k = 0; k < 32; k++) { int s = k < 16 ? 15 - k : k - 16; tri[k] = (s - 7.5) / 7.5; }
        triCum[0] = 0; for (int k = 0; k < 32; k++) triCum[k + 1] = triCum[k] + tri[k] / 32.0;
        for (int sh = 0; sh < kChipWaveShapes; sh++) { unsigned char lv[32]; chipWaveShape(sh, lv); stepTable(lv, gb[sh], gbCum[sh]); }
        for (int i = 0; i <= kSin; i++) sine[i] = (float)std::sin(2 * 3.14159265358979323846 * i / kSin);
    }
};
static inline const Tables &tables() { static Tables t; return t; }

// the area under one cycle of a wave from phase 0 to p (0 <= p < 1); every wave here has zero mean, so the area
// over whole cycles is zero and a slice that wraps needs nothing extra
static inline double areaPulse(double p, double d) { double hi = 2 * (1 - d), lo = -2 * d; return p < d ? hi * p : hi * d + lo * (p - d); }
static inline double areaTri(double p) { const Tables &t = tables(); double x = p * 32; int k = (int)x; if (k > 31) k = 31; return t.triCum[k] + t.tri[k] * (x - k) / 32.0; }
static inline double areaSaw(double p) { return p * p - p; }
static inline double areaTab(double p, const double *tab, const double *cum) { double x = p * 32; int k = (int)x; if (k > 31) k = 31; return cum[k] + tab[k] * (x - k) / 32.0; }
// SCULPT's outline: 128 points joined by straight lines (so a smooth ball is a clean sine), v[128] == v[0]
enum { kLinN = 128 };
// SHAPES: a finer outline (1024 points) so a sine is clean to about -110 dB
enum { kShapeN = 1024 };
static inline double areaLinN(double p, const double *v, const double *cum, int n) {
    double x = p * n; int k = (int)x; if (k > n - 1) k = n - 1; double t = x - k;
    return cum[k] + (v[k] * t + 0.5 * (v[k + 1] - v[k]) * t * t) / n;
}
// the SHAPES cycle as kShapeN + 1 points (the last = the first) with no standing offset and a peak of at most 1, and its
// running area for the exact-average trick (the points are joined by straight lines)
static inline void chipShapeTable(double shape, double bend, double sync, double *v, double *cum) {
    const int n = kShapeN; double mean = 0;
    for (int k = 0; k < n; k++) { v[k] = chipShapeAt(shape, bend, sync, (double)k / n); mean += v[k] / n; }
    double peak = 0; for (int k = 0; k < n; k++) { v[k] -= mean; peak = std::max(peak, std::fabs(v[k])); }
    if (peak > 1) for (int k = 0; k < n; k++) v[k] /= peak;
    v[n] = v[0];
    cum[0] = 0; for (int k = 0; k < n; k++) cum[k + 1] = cum[k] + 0.5 * (v[k] + v[k + 1]) / n;
}
static inline double areaLin(double p, const double *v, const double *cum) {
    double x = p * kLinN; int k = (int)x; if (k > kLinN - 1) k = kLinN - 1; double t = x - k;
    return cum[k] + (v[k] * t + 0.5 * (v[k + 1] - v[k]) * t * t) / kLinN;
}
// a 32-step table from levels that need not be whole numbers (WAVE LAND melts between shapes)
static inline void stepTableF(const double lv[32], double tab[32], double cum[33]) {
    double mean = 0; for (int k = 0; k < 32; k++) mean += lv[k] / 32.0;
    for (int k = 0; k < 32; k++) tab[k] = (lv[k] - mean) / 7.5;
    cum[0] = 0; for (int k = 0; k < 32; k++) cum[k + 1] = cum[k] + tab[k] / 32.0;
}
// sin(2 pi x) for x in cycles, from the table
static inline double fsin(double x) { const Tables &t = tables(); x -= std::floor(x); double f = x * Tables::kSin; int i = (int)f; return t.sine[i] + (t.sine[i + 1] - t.sine[i]) * (f - i); }

struct Osc {
    double ph = 0;
    inline double step(double inc, int wave, double duty, const double *tab = nullptr, const double *cum = nullptr) {     // the wave's average over the next `inc` of a cycle
        double p1 = ph + inc; p1 -= std::floor(p1);
        double a0, a1;
        switch (wave) {
            case 1: a0 = areaTri(ph); a1 = areaTri(p1); break;
            case 5: case 6: a0 = areaTab(ph, tab, cum); a1 = areaTab(p1, tab, cum); break;
            case 7: a0 = areaLin(ph, tab, cum); a1 = areaLin(p1, tab, cum); break;
            case 8: a0 = areaLinN(ph, tab, cum, kShapeN); a1 = areaLinN(p1, tab, cum, kShapeN); break;
            case 2: a0 = areaSaw(ph); a1 = areaSaw(p1); break;
            default: a0 = areaPulse(ph, duty); a1 = areaPulse(p1, duty); break;
        }
        ph = p1;
        return inc > 1e-12 ? (a1 - a0) / inc : 0.0;
    }
};

struct Noise {
    uint32_t reg = 1; double ph = 0; double val = 1;
    inline void clock(bool metal) {
        uint32_t fb = (reg ^ (reg >> (metal ? 6 : 1))) & 1u;
        reg = (reg >> 1) | (fb << 14);
        val = (reg & 1u) ? -1.0 : 1.0;
    }
    inline double step(double inc, bool metal) {                 // average over a slice that may hold several clocks
        double cur = ph, end = ph + inc, acc = 0;
        while (end >= 1.0) { acc += val * (1.0 - cur); clock(metal); cur = 0; end -= 1.0; }
        acc += val * (end - cur); ph = end;
        return inc > 1e-12 ? acc / inc : val;
    }
};

struct Patch { float v[kcNumParams]; };

struct Voice {
    bool on = false, held = false;
    int note = 60; double vel = 1;
    double t = 0;                 // seconds since the key went down
    double env = 0; int stage = 0;          // 0 attack, 1 decay/sustain, 2 release
    double relFrom = 0, relT = 0;
    double glideFrom = 0;         // semitones off the note at the start of a mono glide
    double semis = 0;             // the pitch being played, in semitones off the key (worked out at each control tick)
    bool rest = false;
    double gain = 0;              // smoothed
    double tick = 0;              // samples to the next control tick
    uint64_t age = 0;
    Osc a, b; Noise nz;
    double fph[4] = {0, 0, 0, 0}, fb0 = 0, fb1 = 0;   // GENESIS FM: the four operators' phases, and op 1's last two outputs (its feedback)
    double dutyPh = 0;
    double arpPh = 0; int arpStep = 0;      // the arp's place when it is matched to the tempo: counted sample by sample
    int key = 60;                 // the key that started it (a kit drum plays its own note, not the key's)
    int kit = -1;                 // which kit drum, -1 = the sound on the controls
    double trim = 1;              // a kit drum's own level
};

class Engine {
public:
    Patch p;
    double bend = 0;              // semitones, from the pitch wheel
    double tempo = 120;           // the host's tempo, beats a minute (the plugin sets it every buffer)
    double scopeHz = 0;           // the pitch of the newest note sounding (0 = none, or noise): the window draws two cycles of it
    double wheel = 0;             // 0..1 mod wheel: more vibrato

    float voiceNote[kVoices] = {}, voiceGain[kVoices] = {};    // what each voice is sounding, for the window's NOTE CITY (0 = silent)
    double lastR = 0;             // process() returns the left side; this is the right (the same, unless the ROOM or SPACE moved it)
    double landPos = 0, roomAng = 0, roomXNow = 0, roomZNow = 0.5;    // where WAVE LAND's path and the ROOM's sound are now, for the window
    // the song's place in beats: locked to the host's while it plays, running on at its tempo while it is stopped
    void syncBeat(double b, bool playing) { if (playing) beatPos = b; }

    Engine() {
        for (int i = 0; i < kcNumParams; i++) p.v[i] = kChipParams[i].def; for (int d = 0; d < 12; d++) { kitChoice[d] = 0; chipKitDrum(d, 0, kitPatch[d], kitLevel[d], kitNote[d]); }
        unsigned char w[kChipWaveSteps]; chipWaveShape(0, w); setUserWave(w);       // YOUR OWN starts as the soft sine
        for (int r = 0; r < 12; r++) { unsigned char lv[kChipWaveSteps]; chipWaveShape(kChipLandRow[r], lv); for (int k = 0; k < 32; k++) land[r][k] = lv[k]; }
    }
    // the wave you draw (GAME BOY WAVE, YOUR OWN): built into the spare copy, then swapped in, so the sound never reads half of one
    void setUserWave(const unsigned char lv[kChipWaveSteps]) {
        int spare = 1 - userIdx.load(std::memory_order_acquire);
        for (int k = 0; k < kChipWaveSteps; k++) userLv[k] = std::min<unsigned char>(15, lv[k]);
        stepTable(userLv, userTab[spare], userCum[spare]);
        userIdx.store(spare, std::memory_order_release);
    }
    void userWave(unsigned char out[kChipWaveSteps]) const { std::memcpy(out, userLv, kChipWaveSteps); }
    // the sculpt's dents: copied in under a sequence count; the sound picks them up at its next control tick
    void setSculpt(const ChipSculpt &h) { sculptSeq.fetch_add(1, std::memory_order_acq_rel); sculpt = h; sculptSeq.fetch_add(1, std::memory_order_acq_rel); sculptDirty.store(true, std::memory_order_release); }

    // YOUR SOUND: the dropped recording, already 8-bitified at this engine's rate (src/bitify.hpp). The caller owns the
    // memory and keeps it alive until it hands over another; a sound already playing reads the new one from where it is.
    void setYourSound(const float *x, size_t n) { your = n ? x : nullptr; yourN = x ? n : 0; }
    static constexpr double kYourLevel = 0.3;          // the recording's peak lands where a chip note's does (chiptool test measures it)

    void prepare(double sampleRate) {
        fs = sampleRate;
        os = fs <= 50000 ? 8 : (fs <= 100000 ? 4 : 2);
        design();
        echo.assign((size_t)(fs * 0.7) + 8, 0.0f); echoW = 0;
        static const double kLen[4] = {0.0397, 0.0431, 0.0353, 0.0467};        // the stone room's four echo paths, seconds
        for (int i = 0; i < 4; i++) { rvLen[i] = (int)(kLen[i] * fs); rv[i].assign((size_t)rvLen[i] + 2, 0.0f); }
        magicPrepare();
        clear();
    }
    void clear() {
        for (auto &v : voice) v = Voice();
        std::fill(hist.begin(), hist.end(), 0.0); histW = 0;
        std::fill(echo.begin(), echo.end(), 0.0f);
        dc = 0; dcX = 0; lastSemisAbs = 1e9; counter = 0; nHeld = 0;
        for (int i = 0; i < 4; i++) { std::fill(rv[i].begin(), rv[i].end(), 0.0f); rvW[i] = 0; rvLp[i] = 0; }
        sTone = sBright = sSpace = 0; sGL = sGR = 1; sMuf = 1; sSend = 0; lpRound = lpRound2 = lpTilt = mufL = mufR = mufL2 = mufR2 = 0; globalTick = 0; lastR = 0;
        magicClear();
        kitClear();
        for (auto &y : yourPlay) y.on = false;
        beatPos = 0;                                    // a reset starts the song clock over (a playing host sets it every buffer anyway)
        for (int i = 0; i < kVoices; i++) voiceNote[i] = voiceGain[i] = 0;
    }
    bool silent() const { for (auto &v : voice) if (v.on) return false; return true; }

    void noteOn(int note, int velocity) {
        if (p.v[kcDrop] >= 0.5f && yourN) {             // YOUR SOUND: the key plays the recording once, to its end (none yet: the chip plays)
            YourPlay *y = &yourPlay[0];
            for (auto &x : yourPlay) if (!x.on) { y = &x; break; } else if (x.age < y->age) y = &x;
            y->on = true; y->pos = 0; y->inc = std::exp2((note - 60) / 12.0); y->gain = velocity / 127.0; y->age = ++counter;
            lastSemisAbs = note; return;
        }
        const bool kit = p.v[kcKit] >= 0.5f, heldArp = !kit && (int)std::lround(p.v[kcArp]) == kArpHeld;
        bool mono = !kit && (heldArp || p.v[kcMono] >= 0.5f);
        if (heldArp) {                                   // a chord on one voice: the new key joins the keys it runs round
            bool have = false; for (int i = 0; i < nHeld; i++) have |= held[i] == note;
            if (!have && nHeld < 16) { int i = nHeld++; while (i > 0 && held[i - 1] > note) { held[i] = held[i - 1]; i--; } held[i] = note; }
            if (voice[0].on && voice[0].held) return;      // already sounding: it simply picks the key up on its next step
        }
        if (kit) for (int d = 0; d < 12; d++) kitRefresh(d);     // a drum swapped on the DRUMS screen takes its new sound from its next hit
        if (kit) {                                       // a closed or pedal hat stops an open one, as on a real kit
            int d = chipDrumOf(note);
            if (d == 6 || d == 8) for (auto &x : voice) if (x.on && x.kit == 10) { x.held = false; x.stage = 2; x.relFrom = x.env; x.relT = 0.9 * kitPatch[10][kcRelease] / 1000.0; }
        }
        Voice *v = nullptr;
        if (mono) {
            v = &voice[0];
            for (int i = 1; i < kVoices; i++) voice[i].on = false;
        } else {
            for (auto &x : voice) if (!x.on) { v = &x; break; }
            if (!v) { v = &voice[0]; for (auto &x : voice) if ((!x.held && v->held) || (x.held == v->held && x.age < v->age)) v = &x; }
        }
        double startGain = v->on ? v->gain : 0;
        double glide = 0;
        if (mono && p.v[kcGlide] > 0 && lastSemisAbs < 1e8) glide = lastSemisAbs - note;
        Osc a = v->a, b = v->b; Noise nz = v->nz;        // keep the waves' phase: a retriggered note does not click
        *v = Voice();
        v->a = a; v->b = b; v->nz = nz; if (v->nz.reg == 0) v->nz.reg = 1;
        v->on = v->held = true; v->note = note; v->key = note; v->vel = velocity / 127.0; v->gain = startGain;
        v->glideFrom = glide; v->age = ++counter; v->tick = 0;
        if (kit) {
            v->kit = chipDrumOf(note); v->trim = kitLevel[v->kit]; v->glideFrom = 0;
            v->note = note >= kChipHatLo && note <= kChipHatHi ? kitNote[6] + (note - kChipHatHi) : kitNote[v->kit];      // the tuned hat's own pitch
        }
        if (heldArp) v->note = held[0];
        lastSemisAbs = note;
    }
    void noteOff(int note) {
        if (nHeld > 0) {                                 // a key of a held chord: the voice goes on until the last key is up
            int k = 0; for (int i = 0; i < nHeld; i++) if (held[i] != note) held[k++] = held[i];
            bool was = k != nHeld; nHeld = k;
            if (was) { if (nHeld == 0) allOff(); return; }
        }
        for (auto &v : voice) if (v.on && v.held && v.key == note) { v.held = false; v.stage = 2; v.relFrom = v.env; v.relT = 0; }
    }
    void allOff() { nHeld = 0; for (auto &v : voice) if (v.on && v.held) { v.held = false; v.stage = 2; v.relFrom = v.env; v.relT = 0; } }

    // one output sample (mono)
    double process() {
        const bool crunch = p.v[kcCrunch] >= 0.5f;
        const double ctlEvery = crunch ? fs / 60.0 : 32.0;
        static const double duties[4] = {0.125, 0.25, 0.5, 0.75};
        const double dt = 1.0 / fs;

        double sub[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        const bool split = p.v[kcKitOuts] >= 0.5f;                   // DRUM OUTS: each kit drum into its own output, not the main one
        if (split || kitAny) std::memset(ksub, 0, sizeof ksub);
        uint64_t newest = 0; double newestHz = 0;
        beatPos += tempo / 60.0 * dt;
        if (globalTick <= 0) { globalTick += 32; worldTick(); }
        globalTick -= 1;
        for (auto &v : voice) {
            if (!v.on) continue;
            const float *q = v.kit >= 0 ? kitPatch[v.kit] : p.v;      // the sound this voice is making: a kit drum's own, or the controls'
            double *dst = sub;
            if (split && v.kit >= 0) { dst = ksub[v.kit]; kitLive[v.kit] = kitHold; }
            const bool metal = q[kcNoiseMetal] >= 0.5f;
            const int wave = std::min(8, std::max(0, (int)std::lround(q[kcWave])));
            const double noiseMix = wave == 3 ? 1.0 : q[kcNoiseLayer] / 100.0;
            const double toneMix = wave == 3 ? 0.0 : 1.0 - 0.5 * noiseMix;
            const double detune = q[kcDetune];
            const int dutyBase = std::min(3, std::max(0, (int)std::lround(q[kcDuty])));
            // ---- control tick: where the pitch is now
            const int sync = v.kit < 0 ? std::min(7, std::max(0, (int)std::lround(p.v[kcArpSync]))) : 0;
            if (sync) {                                   // matched to the tempo: the arp steps on the exact sample, not on the next 60th of a second
                v.arpPh += tempo / 60.0 * kChipArpPerBeat[sync] * dt;
                if ((int)v.arpPh != v.arpStep) { v.arpStep = (int)v.arpPh; v.tick = 0; }
            }
            if (v.tick <= 0) { v.tick += ctlEvery; pitch(v); }
            v.tick -= 1; v.t += dt;
            // ---- volume
            double a = q[kcAttack] / 1000.0, d = q[kcDecay] / 1000.0, s = q[kcSustain] / 100.0, r = q[kcRelease] / 1000.0;
            if (v.stage == 0) { v.env = a <= 0 ? 1.0 : v.env + dt / a; if (v.env >= 1.0) { v.env = 1.0; v.stage = 1; } }
            else if (v.stage == 1) { if (v.env > s) v.env = std::max(s, v.env - dt * (1.0 - s) / std::max(d, 1e-4)); }
            else { v.relT += dt; v.env = v.relFrom * std::max(0.0, 1.0 - v.relT / std::max(r, 1e-4)); }
            double lvl = v.env * v.vel * v.trim;
            if (crunch) lvl = std::floor(lvl * 15.0 + 0.5) / 15.0;            // the chip's 16 volume steps
            if (v.rest) lvl = 0;
            v.gain += (lvl - v.gain) * smooth;
            if (v.stage == 2 && v.env <= 0 && v.gain < 1e-4) { v.on = false; voiceNote[&v - voice] = 0; voiceGain[&v - voice] = 0; continue; }
            // ---- the waves
            double f = 440.0 * std::pow(2.0, (v.note + v.semis + bend - 69) / 12.0);
            f = std::min(f, 0.45 * fs);
            if (v.age >= newest) { newest = v.age; newestHz = wave == 3 ? 0.0 : f; }
            double inc = f / (fs * os);
            int di = dutyBase;
            if (q[kcDutyCycle] > 0) { v.dutyPh += q[kcDutyCycle] * dt; di = (dutyBase + (int)v.dutyPh) & 3; }
            double duty = duties[di];
            double g = v.gain * 0.25;
            voiceNote[&v - voice] = (float)(v.note + v.semis + bend); voiceGain[&v - voice] = (float)v.gain;
            if (wave == 4) {                              // GENESIS FM
                const int algo = std::min(7, std::max(0, (int)std::lround(q[kcFmAlgo])));
                const unsigned char *feeds = kChipFmFeeds[algo];
                const double r[4] = {chipFmRatio((int)std::lround(q[kcFmRatioA])), chipFmRatio((int)std::lround(q[kcFmRatioB])), chipFmRatio((int)std::lround(q[kcFmRatioC])), 1.0};
                static const double fbAmt[8] = {0, 0.12, 0.25, 0.42, 0.65, 0.95, 1.35, 1.9};       // radians of self-bend
                static const double carScale[5] = {1, 1.15, 0.8, 0.66, 0.58};
                const double fall = q[kcFmFall] / 1000.0, bright = fall > 0 ? 0.25 + 0.75 * std::exp(-v.t / fall) : 1.0;
                const double index = q[kcFmDepth] / 100.0 * 7.0 * bright * (0.45 + 0.55 * v.vel) / (2 * kPi);   // in cycles of phase
                const double fb = fbAmt[std::min(7, std::max(0, (int)std::lround(q[kcFmFeedback])))] / (2 * kPi);
                int nCar = 0; for (int o = 0; o < 4; o++) nCar += feeds[o] == 0;
                for (int k = 0; k < os; k++) {
                    double out[4], in[4] = {0, 0, 0, 0}, heard = 0;
                    for (int o = 0; o < 4; o++) {
                        double x = o == 0 ? v.fph[0] + fb * 0.5 * (v.fb0 + v.fb1) : v.fph[o] + in[o];
                        out[o] = fsin(x);
                        if (o == 0) { v.fb1 = v.fb0; v.fb0 = out[0]; }
                        if (feeds[o]) { for (int t = 1; t < 4; t++) if (feeds[o] & (1 << t)) in[t] += index * out[o]; }
                        else heard += out[o];
                        v.fph[o] += inc * r[o]; v.fph[o] -= std::floor(v.fph[o]);
                    }
                    dst[k] += g * toneMix * heard * carScale[nCar];
                }
            } else if (toneMix > 0) {
                const double *tab = nullptr, *cum = nullptr;
                if (wave == 5) {                          // GAME BOY WAVE
                    int sh = std::min((int)kChipWaveOwn, std::max(0, (int)std::lround(q[kcWaveShape])));
                    if (sh == kChipWaveOwn) { int u = userIdx.load(std::memory_order_acquire); tab = userTab[u]; cum = userCum[u]; }
                    else { tab = tables().gb[sh]; cum = tables().gbCum[sh]; }
                } else if (wave == 6) { tab = landTab; cum = landCum; }        // WAVE LAND
                else if (wave == 7) { tab = sculptV; cum = sculptCum; }         // SCULPT
                else if (wave == 8) { tab = shapeV; cum = shapeCum; }           // SHAPES
                double inc2 = inc * std::pow(2.0, detune / 1200.0);
                for (int k = 0; k < os; k++) {
                    double x = v.a.step(inc, wave, duty, tab, cum);
                    if (detune > 0) x = 0.5 * (x + v.b.step(inc2, wave, duty, tab, cum));
                    dst[k] += g * toneMix * x;
                }
            }
            if (noiseMix > 0) {
                double ninc = std::min(f * 16.0, 400000.0) / (fs * os);
                for (int k = 0; k < os; k++) dst[k] += g * noiseMix * 0.8 * v.nz.step(ninc, metal);
            }
        }
        scopeHz = newestHz;
        // ---- GRAB, right: the wave folded over on itself (done at the fast rate, so the grit does not whine)
        sTone += (p.v[kcGrabTone] / 100.0 - sTone) * smooth; if (std::fabs(sTone - p.v[kcGrabTone] / 100.0) < 1e-7) sTone = p.v[kcGrabTone] / 100.0;
        if (sTone > 0) {
            const double drive = 1 + 7 * sTone;
            for (int k = 0; k < os; k++) { double x = sub[k] * 2.2; sub[k] += sTone * (std::sin(drive * x * 1.5707963) / 2.2 * 0.8 - sub[k]); }
        }
        // ---- down to the output rate
        double y;
        if (os == 1) y = sub[0];
        else {
            for (int k = 0; k < os; k++) { hist[histW] = hist[histW + taps] = sub[k]; histW = (histW + 1) % taps; }
            const double *h = &hist[histW]; double acc = 0;
            for (int i = 0; i < taps; i++) acc += h[i] * fir[i];
            y = acc;
        }
        // ---- YOUR SOUND, held sample by sample the way a chip's sample channel played (no smoothing between them)
        if (yourN) {
            const double bendMul = bend != 0 ? std::exp2(bend / 12.0) : 1.0;
            for (auto &q : yourPlay) {
                if (!q.on) continue;
                size_t i = (size_t)q.pos;
                if (i >= yourN) { q.on = false; continue; }
                y += your[i] * q.gain * kYourLevel; q.pos += q.inc * bendMul;
            }
        }
        // ---- echo, then take out any standing offset
        double et = std::min(0.69, std::max(0.03, p.v[kcEchoTime] / 1000.0)), el = p.v[kcEchoLevel] / 100.0;
        size_t n = echo.size(), rd = (echoW + n - (size_t)(et * fs)) % n;
        double e = echo[rd];
        echo[echoW] = (float)(y + e * el * 0.55); echoW = (echoW + 1) % n;
        y += e * el * 0.7;
        dc += (y - dcX) - dc * dcK; dcX = y;      // one-pole high-pass at 12 Hz
        y = dc * (p.v[kcLevel] / 100.0);
        if (split || kitAny) kitMix();
        return place(y);
    }

    // ---- DRUM OUTS: what each kit drum played this sample, for its own output (KICK..CRASH, in kChipKit's order).
    // Each comes out dry and in the middle: brought down to the output rate and its standing offset taken out like the
    // main mix, at the same LEVEL, but without the main mix's GRAB, ECHO, ROOM, SPACE or MAGIC (do those on its FL track).
    static constexpr int kKitOuts = 12;
    float kitOut[kKitOuts] = {};
    struct YourPlay { bool on = false; double pos = 0, inc = 1, gain = 0; uint64_t age = 0; };
    YourPlay yourPlay[8];                // up to eight keys of YOUR SOUND at once (a ninth takes the oldest)
    const float *your = nullptr; size_t yourN = 0;

    double tailSeconds() const { return p.v[kcRelease] / 1000.0 + (p.v[kcEchoLevel] > 0 ? 3.0 : 0.05) + (p.v[kcGrabSpace] > 0 || p.v[kcRoomFront] != 50 || p.v[kcRoomX] != 0 ? 2.5 : 0.0) + (p.v[kcShimmer] > 0 ? 9.0 : 0.0) + (p.v[kcSpread] > 0 ? 0.05 : 0.0); }

private:
    // ---- every 32 samples: where WAVE LAND's path is, and the sculpt's outline if the dents or the turn changed
    void worldTick() {
        const float *q = p.v;
        double pos = q[kcLandPlace] / 100.0 * 11.0;
        const int tr = std::min(6, std::max(0, (int)std::lround(q[kcLandTravel])));
        if (tr) { double ph = beatPos / kChipTravelBeats[tr]; ph -= std::floor(ph); double tri = 1 - std::fabs(2 * ph - 1); pos += q[kcLandSpan] / 100.0 * 11.0 * tri; }
        if (pos > 11) pos = 22 - pos;                               // the travel bounces back off the far edge
        pos = std::max(0.0, std::min(11.0, pos)); landPos = pos;
        const double tilt = q[kcLandTilt] / 100.0;
        double lv[32];
        for (int k = 0; k < 32; k++) {
            double r = std::max(0.0, std::min(11.0, pos + tilt * (k / 31.0 - 0.5) * 8.0));
            int i = std::min(10, (int)r); double fr = r - i;
            lv[k] = land[i][k] * (1 - fr) + land[i + 1][k] * fr;
        }
        stepTableF(lv, landTab, landCum);
        // SHAPES: rebuild the cycle when the shape, the bend or the sync moved
        if (q[kcShape] != shKey[0] || q[kcShapeBend] != shKey[1] || q[kcShapeSync] != shKey[2]) {
            shKey[0] = q[kcShape]; shKey[1] = q[kcShapeBend]; shKey[2] = q[kcShapeSync];
            chipShapeTable(shKey[0], shKey[1], shKey[2], shapeV, shapeCum);
        }
        // the sculpt: re-read the outline when the dents, the depth or the turn moved
        if (sculptDirty.exchange(false, std::memory_order_acq_rel) || q[kcSculptDepth] != sdDepth || q[kcSculptTilt] != sdTilt || q[kcSculptSpin] != sdSpin) {
            ChipSculpt h; unsigned a, b;
            do { a = sculptSeq.load(std::memory_order_acquire); h = sculpt; b = sculptSeq.load(std::memory_order_acquire); } while (a != b || (a & 1));
            sdDepth = q[kcSculptDepth]; sdTilt = q[kcSculptTilt]; sdSpin = q[kcSculptSpin];
            sculptOutline(h, sdDepth, sdTilt, sdSpin, sculptV);
            double mean = 0; for (int k = 0; k < kLinN; k++) mean += sculptV[k] / kLinN;
            for (int k = 0; k < kLinN; k++) sculptV[k] -= mean;
            sculptV[kLinN] = sculptV[0];
            sculptCum[0] = 0; for (int k = 0; k < kLinN; k++) sculptCum[k + 1] = sculptCum[k] + 0.5 * (sculptV[k] + sculptV[k + 1]) / kLinN;
        }
    }
public:
    // the ball's outline as you see it, 128 points round, after tipping it `tilt` degrees and turning it `spin`: a sine, plus
    // how far the outline stands out from a smooth ball at each angle. A smooth ball (r = 1 all round) gives exactly a sine,
    // and a dent is heard wherever it is on the edge -- at the sides too (r x sin(angle) hid the sides: sin is 0 there).
    // The window draws the same wave, unrolled under the ball.
    static void sculptOutline(const ChipSculpt &h, double depth, double tilt, double spin, double *out) {
        const double t = tilt * kPi / 180, sp = spin * kPi / 180;
        for (int k = 0; k < kLinN; k++) {
            double th = 2 * kPi * k / kLinN;
            out[k] = std::sin(th) + (sculptRadius(h, depth, t, sp, std::cos(th), std::sin(th), 0) - 1.0);
        }
    }
    // the ball's radius in the direction (vx, vy, vz) as seen (x right, y up, z towards you), after the tip and the turn
    static double sculptRadius(const ChipSculpt &h, double depth, double t, double sp, double vx, double vy, double vz) {
        double y1 = vy * std::cos(t) + vz * std::sin(t), z1 = -vy * std::sin(t) + vz * std::cos(t);        // undo the tip
        double x2 = vx * std::cos(sp) - z1 * std::sin(sp), z2 = vx * std::sin(sp) + z1 * std::cos(sp);    // undo the turn
        double lon = std::atan2(z2, x2); if (lon < 0) lon += 2 * kPi;
        double lat = std::asin(std::max(-1.0, std::min(1.0, y1)));
        double u = lon / (2 * kPi) * kChipSculptLon - 0.5, v = (lat / kPi + 0.5) * kChipSculptLat - 0.5;
        int j0 = (int)std::floor(u), i0 = (int)std::floor(v); double fu = u - j0, fv = v - i0;
        auto at = [&](int i, int j) { i = std::max(0, std::min(kChipSculptLat - 1, i)); j = ((j % kChipSculptLon) + kChipSculptLon) % kChipSculptLon; return (double)h.h[i][j]; };
        double d = (at(i0, j0) * (1 - fu) + at(i0, j0 + 1) * fu) * (1 - fv) + (at(i0 + 1, j0) * (1 - fu) + at(i0 + 1, j0 + 1) * fu) * fv;
        return std::max(0.2, 1.0 + 0.45 * d / 100.0 * depth / 100.0);
    }
private:
    // ---- after the voices: GRAB's roundness and brightness, then where the sound stands in the ROOM, then the room's reverb.
    // Every stage is skipped while its control is at rest, so a sound left alone comes out exactly as before.
    double place(double y) {
        const float *q = p.v;
        // GRAB, left: rounder (a low-pass sliding down from 18 kHz to about 500 Hz)
        if (sTone < 0) { double fc = 18000.0 * std::exp(3.6 * sTone), a = 1 - std::exp(-2 * kPi * std::min(fc, 0.45 * fs) / fs); lpRound += (y - lpRound) * a; lpRound2 += (lpRound - lpRound2) * a; y = lpRound2; }
        else { lpRound = lpRound2 = y; }
        // GRAB, up/down: a tilt round 900 Hz, highs up to 12 dB and lows down 6 (or the other way)
        sBright += (q[kcGrabBright] / 100.0 - sBright) * smooth; if (std::fabs(sBright - q[kcGrabBright] / 100.0) < 1e-7) sBright = q[kcGrabBright] / 100.0;
        { double a = 1 - std::exp(-2 * kPi * 900.0 / fs); lpTilt += (y - lpTilt) * a;
          if (sBright != 0) { double hi = y - lpTilt; y = lpTilt * std::pow(10.0, -sBright * 6 / 20) + hi * std::pow(10.0, sBright * 12 / 20); } }
        // ROOM: where it stands. Distance 0.5 in front is "as it is": nearer is louder, farther quieter, duller and wetter
        double x = q[kcRoomX] / 100.0, z = q[kcRoomFront] / 100.0, h = q[kcRoomHeight] / 100.0;
        const int orb = std::min(5, std::max(0, (int)std::lround(q[kcRoomOrbit])));
        if (orb) {
            double r = std::hypot(x, z); if (r < 0.15) r = 0.5;
            double a0 = std::atan2(x, z), ph = beatPos / kChipOrbitBeats[orb]; ph -= std::floor(ph);
            roomAng = a0 + 2 * kPi * ph; x = r * std::sin(roomAng); z = r * std::cos(roomAng);
        } else roomAng = std::atan2(x, z);
        roomXNow = x; roomZNow = z;
        double flat = std::hypot(x, z), d = std::sqrt(x * x + z * z + h * h);
        double pan = flat > 1e-9 ? std::max(-1.0, std::min(1.0, x / std::max(flat, 0.35))) * (flat / std::max(d, 1e-9)) : 0.0;     // overhead is the middle
        double gain = std::min(1.5, 0.5 / std::max(d, 0.5 / 1.5));
        double tL = gain * std::cos((pan + 1) * kPi / 4) * std::sqrt(2.0), tR = gain * std::sin((pan + 1) * kPi / 4) * std::sqrt(2.0);
        if (x == 0 && h == 0 && z == 0.5) tL = tR = 1;                // exactly as it is
        double behind = z < 0 && d > 1e-9 ? std::min(1.0, -z / d) : 0.0, below = h < 0 ? -h : 0.0;
        double muf = std::exp(-1.3 * std::max(0.0, d - 0.5)) * (1 - 0.7 * behind) * (1 - 0.5 * below);     // 1 = clear
        double send = std::max(0.0, std::min(0.7, (d - 0.5) * 0.55)) + 0.75 * q[kcGrabSpace] / 100.0;
        sGL += (tL - sGL) * smooth; sGR += (tR - sGR) * smooth; sMuf += (muf - sMuf) * smooth; sSend += (send - sSend) * smooth;
        if (std::fabs(sGL - tL) < 1e-9) sGL = tL; if (std::fabs(sGR - tR) < 1e-9) sGR = tR; if (std::fabs(sMuf - muf) < 1e-9) sMuf = muf; if (std::fabs(sSend - send) < 1e-9) sSend = send;
        double L = y * sGL, R = y * sGR;
        { double fc = 20000.0 * sMuf * sMuf, a = 1 - std::exp(-2 * kPi * std::min(fc, 0.45 * fs) / fs);       // two poles: behind you is really behind
          mufL += (L - mufL) * a; mufR += (R - mufR) * a; mufL2 += (mufL - mufL2) * a; mufR2 += (mufR - mufR2) * a;
          if (sMuf < 0.999) { L = mufL2; R = mufR2; } }
        // the stone room: four echo paths that feed each other (a small reverb), heard in both ears
        double in = y * sSend;
        if (in != 0 || rvLive > 0) {
            double o[4]; for (int i = 0; i < 4; i++) { size_t n = rv[i].size(); o[i] = rv[i][(rvW[i] + n - rvLen[i]) % n]; }
            double sum = 0.5 * (o[0] + o[1] + o[2] + o[3]);
            double e = 0;
            for (int i = 0; i < 4; i++) {
                double fbk = (o[i] - sum) * 0.83; rvLp[i] += (fbk - rvLp[i]) * 0.42; size_t n = rv[i].size();
                rv[i][rvW[i]] = (float)(rvLp[i] + in * (i & 1 ? -0.5 : 0.5)); rvW[i] = (rvW[i] + 1) % n; e += std::fabs(o[i]);
            }
            L += 0.42 * (o[0] + o[2]); R += 0.42 * (o[1] + o[3]);
            rvLive = in != 0 || e > 1e-7 ? (int)fs : rvLive - 1;
        }
        magic(L, R);
        lastR = R;
        return L;
    }
    // ---- MAGIC, last of all: SPREAD (a slow stereo chorus) then SHIMMER (a big hall whose tail climbs an octave as it
    // rings). Both are part of the sound, saved in a factory sound like any other control. Each is skipped while its
    // control is at 0 and its own tail has died, so a sound without them comes out exactly as before.
    std::vector<float> chL, chR; size_t chW = 0; double chPh = 0, sSpread = 0;       // SPREAD: 60 ms of each side
    std::vector<float> fdn[8]; int fdnLen[8] = {}; size_t fdnW[8] = {}; double fdnLp[8] = {}, fdnG[8] = {};   // the hall: 8 paths
    std::vector<float> dif[4]; int difLen[4] = {}; size_t difW[4] = {};               // four smearing all-passes in front of it
    std::vector<float> shf; size_t shfW = 0; double shfPh = 0, shfLp = 0, shfHp = 0, shfBack = 0; // the octave-up shifter in its feedback
    double sShim = 0; int magicLive = 0;
    void magicPrepare() {
        const size_t ch = (size_t)(0.06 * fs) + 8; chL.assign(ch, 0.0f); chR.assign(ch, 0.0f);
        static const double kF[8] = {0.0593, 0.0671, 0.0757, 0.0859, 0.0958, 0.1074, 0.1173, 0.1275};   // seconds, no two in step
        const double rt60 = 4.2;
        for (int i = 0; i < 8; i++) { fdnLen[i] = (int)(kF[i] * fs); fdn[i].assign((size_t)fdnLen[i] + 2, 0.0f); fdnG[i] = std::pow(10.0, -3.0 * kF[i] / rt60); }
        static const double kD[4] = {0.0047, 0.0036, 0.0127, 0.0093};
        for (int i = 0; i < 4; i++) { difLen[i] = (int)(kD[i] * fs); dif[i].assign((size_t)difLen[i] + 2, 0.0f); }
        shf.assign(8192, 0.0f);
    }
    void magicClear() {
        std::fill(chL.begin(), chL.end(), 0.0f); std::fill(chR.begin(), chR.end(), 0.0f); chW = 0; chPh = 0; sSpread = 0;
        for (int i = 0; i < 8; i++) { std::fill(fdn[i].begin(), fdn[i].end(), 0.0f); fdnW[i] = 0; fdnLp[i] = 0; }
        for (int i = 0; i < 4; i++) { std::fill(dif[i].begin(), dif[i].end(), 0.0f); difW[i] = 0; }
        std::fill(shf.begin(), shf.end(), 0.0f); shfW = 0; shfPh = 0; shfLp = 0; shfHp = 0; shfBack = 0; sShim = 0; magicLive = 0;
    }
    static double magicTap(const std::vector<float> &b, size_t w, double d) {      // read d samples back, smoothly between samples
        const size_t n = b.size(); double fi = std::floor(d), fr = d - fi; size_t i0 = (w + n - (size_t)fi) % n, i1 = (i0 + n - 1) % n;
        return b[i0] + fr * (b[i1] - b[i0]);
    }
    void magic(double &L, double &R) {
        const double wantSp = p.v[kcSpread] / 100.0, wantSh = p.v[kcShimmer] / 100.0;
        // SPREAD: each side read back through two delays that drift slowly (12..20 ms), out of step with the other side's
        sSpread += (wantSp - sSpread) * smooth; if (std::fabs(sSpread - wantSp) < 1e-7) sSpread = wantSp;
        chL[chW] = (float)L; chR[chW] = (float)R;
        if (sSpread > 0) {
            chPh += 0.37 / fs; chPh -= std::floor(chPh);
            const double base = 0.016 * fs, depth = 0.004 * fs, P2 = 2 * kPi;
            double m = 0.5 * (L + R);
            double l1 = magicTap(chL, chW, base + depth * std::sin(P2 * chPh)), l2 = magicTap(chR, chW, base + depth * std::sin(P2 * (chPh * 1.61 + 0.33)));
            double r1 = magicTap(chR, chW, base + depth * std::sin(P2 * (chPh + 0.5))), r2 = magicTap(chL, chW, base + depth * std::sin(P2 * (chPh * 1.61 + 0.83)));
            double wl = 0.5 * (l1 + l2) - 0.15 * m, wr = 0.5 * (r1 + r2) - 0.15 * m;   // a little of the middle taken out: wider
            L = L * (1 - 0.3 * sSpread) + 0.8 * sSpread * wl; R = R * (1 - 0.3 * sSpread) + 0.8 * sSpread * wr;
        }
        chW = (chW + 1) % chL.size();
        // SHIMMER
        sShim += (wantSh - sShim) * smooth; if (std::fabs(sShim - wantSh) < 1e-7) sShim = wantSh;
        if (sShim <= 0 && magicLive <= 0) return;
        double in = 0.5 * (L + R) * sShim + 0.3 * shfBack;
        for (int i = 0; i < 4; i++) {                    // smear the attack into a cloud
            const size_t n = dif[i].size(); double d = dif[i][(difW[i] + n - difLen[i]) % n], v = in + 0.62 * d;
            dif[i][difW[i]] = (float)v; difW[i] = (difW[i] + 1) % n; in = d - 0.62 * v;
        }
        double o[8], e = 0;
        for (int i = 0; i < 8; i++) { const size_t n = fdn[i].size(); o[i] = fdn[i][(fdnW[i] + n - fdnLen[i]) % n]; }
        double h[8]; for (int i = 0; i < 8; i++) h[i] = o[i];
        for (int s = 1; s < 8; s <<= 1) for (int i = 0; i < 8; i++) if (!(i & s)) { double a = h[i], b = h[i + s]; h[i] = a + b; h[i + s] = a - b; }
        for (int i = 0; i < 8; i++) {
            double fb = h[i] * 0.35355339059327373 * fdnG[i];
            fdnLp[i] += (fb - fdnLp[i]) * 0.55;               // the highs die sooner than the lows
            const size_t n = fdn[i].size(); fdn[i][fdnW[i]] = (float)(fdnLp[i] + in * ((i * 5 + 1) % 3 == 0 ? -0.5 : 0.5)); fdnW[i] = (fdnW[i] + 1) % n;
            e += std::fabs(o[i]);
        }
        double wl = o[0] - o[2] + o[4] - o[6] + 0.5 * (o[1] + o[5]), wr = o[1] - o[3] + o[5] - o[7] + 0.5 * (o[2] + o[6]);
        // the octave above: two read heads gliding through the last 50 ms at double speed, each faded in and out so
        // they never click, half a sweep apart (their fades always add up to one)
        double mono = 0.25 * (o[0] + o[1] + o[2] + o[3] + o[4] + o[5] + o[6] + o[7]);
        shfHp += (mono - shfHp) * 0.025; shfLp += (mono - shfHp - shfLp) * 0.35; shf[shfW] = (float)shfLp;   // only 190 Hz .. 2.7 kHz climbs: nothing low can feed itself
        const double W = 0.05 * fs; shfPh += 1.0 / W; shfPh -= std::floor(shfPh);
        double up = 0; for (int k = 0; k < 2; k++) { double ph = shfPh + 0.5 * k; ph -= std::floor(ph); double d = 2 + W * (1 - ph), w = std::sin(kPi * ph); up += w * w * magicTap(shf, shfW, d); }
        shfW = (shfW + 1) % shf.size();
        shfBack = up / (1 + std::fabs(up));               // gently held back, so the climb can never run away
        L += 0.55 * wl; R += 0.55 * wr;
        magicLive = sShim > 0 || e > 1e-7 ? (int)fs : magicLive - 1;
    }
    void pitch(Voice &v) {
        const float *q = v.kit >= 0 ? kitPatch[v.kit] : p.v;
        double t = v.t, s = 0;
        const int arpIndex = std::min(kNumArps - 1, std::max(0, (int)std::lround(q[kcArp])));
        const ChipArp &arp = kArps[arpIndex];
        v.rest = false;
        const bool matched = v.kit < 0 && (int)std::lround(p.v[kcArpSync]) > 0;
        const int stepNow = matched ? v.arpStep : (int)(t * q[kcArpSpeed]);
        if (arpIndex == kArpHeld && v.kit < 0) { if (nHeld > 0) s += held[stepNow % nHeld] - v.note; }
        else if (arp.n > 1) {
            int i = stepNow;
            if (q[kcArpLoop] >= 0.5f) i %= arp.n; else if (i >= arp.n) { i = arp.n - 1; while (i > 0 && arp.steps[i] == CHIP_REST) i--; }
            if (arp.steps[i] == CHIP_REST) v.rest = true; else s += arp.steps[i];
        }
        double st = q[kcSlideTime] / 1000.0;
        if (q[kcSlideFrom] != 0 && t < st) s += q[kcSlideFrom] * (1.0 - t / st);
        s += std::max(-72.0, std::min(72.0, q[kcSweep] * t));
        double vd = q[kcVibDelay] / 1000.0, depth = q[kcVibDepth] + (v.kit < 0 ? wheel * 60.0 : 0.0);
        if (depth > 0 && t >= vd) s += depth / 100.0 * std::sin(2 * kPi * q[kcVibRate] * (t - vd));
        double gl = p.v[kcGlide] / 1000.0;
        if (v.glideFrom != 0 && t < gl) s += v.glideFrom * (1.0 - t / gl);
        v.semis = s;
    }
    void design() {            // Kaiser low-pass, -6 dB at the output's half rate (measured in kit/fir.hpp: -21 dB at 0.55, -60 dB from 0.60)
        smooth = 1.0 - std::exp(-1.0 / (0.0006 * fs));
        dcK = 2 * kPi * 12.0 / fs;
        if (os == 1) { taps = 1; fir.assign(1, 1.0); hist.assign(2, 0.0); return; }
        taps = 24 * os; hist.assign(2 * taps, 0.0); histW = 0;
        frost::kaiserLowpassFIR(fir, os, 24, 8.0);     // the suite's one decimator FIR (FrostSuite/kit/fir.hpp)
    }

    double fs = 48000; int os = 4, taps = 128;
    Voice voice[kVoices];
    // DRUM OUTS: each drum's fast-rate samples, its own copy of the down-to-rate filter's history, and its offset filter
    double ksub[kKitOuts][8] = {}; std::vector<double> kHist[kKitOuts]; int kHistW[kKitOuts] = {};
    double kDc[kKitOuts] = {}, kDcX[kKitOuts] = {}; int kitLive[kKitOuts] = {}, kitHold = 0; bool kitAny = false;
    void kitMix() {
        const double lv = p.v[kcLevel] / 100.0;
        kitAny = false;
        for (int d = 0; d < kKitOuts; d++) {
            if (kitLive[d] <= 0) { kitOut[d] = 0; continue; }
            kitAny = true; kitLive[d]--;
            double y;
            if (os == 1) y = ksub[d][0];
            else {
                std::vector<double> &hh = kHist[d]; int &w = kHistW[d];
                for (int k = 0; k < os; k++) { hh[w] = hh[w + taps] = ksub[d][k]; w = (w + 1) % taps; }
                const double *h = &hh[w]; double acc = 0;
                for (int i = 0; i < taps; i++) acc += h[i] * fir[i];
                y = acc;
            }
            kDc[d] += (y - kDcX[d]) - kDc[d] * dcK; kDcX[d] = y;
            kitOut[d] = (float)(kDc[d] * lv);
        }
    }
    void kitClear() {
        for (int d = 0; d < kKitOuts; d++) { kHist[d].assign((size_t)(2 * taps), 0.0); kHistW[d] = 0; kDc[d] = kDcX[d] = 0; kitLive[d] = 0; kitOut[d] = 0; }
        std::memset(ksub, 0, sizeof ksub); kitAny = false;
        kitHold = taps + (int)(fs * 0.25);           // after a drum's last sample: the filter's length, then a quarter second for the offset filter to settle
    }
    std::vector<double> fir, hist; int histW = 0;
    std::vector<float> echo; size_t echoW = 0;
    double dc = 0, dcX = 0, dcK = 0, smooth = 0.03;
    double lastSemisAbs = 1e9; uint64_t counter = 0;
    float kitPatch[12][kcNumParams];
    float kitLevel[12]; int kitNote[12]; int kitChoice[12];      // each kit drum's loudness, pitch and which sound it is (DRUM KIT SOUNDS)
    void kitRefresh(int d) { const int c = std::max(0, std::min((int)kNumKitSounds, (int)std::lround(p.v[kcKitSound + d]))); if (c != kitChoice[d]) { kitChoice[d] = c; chipKitDrum(d, c, kitPatch[d], kitLevel[d], kitNote[d]); } }
    int held[16]; int nHeld = 0;     // the keys down while the arp is HELD KEYS, low to high
    unsigned char userLv[kChipWaveSteps] = {};
    double userTab[2][32] = {}, userCum[2][33] = {}; std::atomic<int> userIdx{0};
    // 3D HANDS
    double beatPos = 0; int globalTick = 0;
    double land[12][32];                           // WAVE LAND's rows, built once
    double landTab[32] = {}, landCum[33] = {};
    ChipSculpt sculpt = {}; std::atomic<unsigned> sculptSeq{0}; std::atomic<bool> sculptDirty{true};
    float sdDepth = -1, sdTilt = 0, sdSpin = 0;
    double sculptV[kLinN + 1] = {}, sculptCum[kLinN + 1] = {};
    double shapeV[kShapeN + 1] = {}, shapeCum[kShapeN + 1] = {};       // SHAPES: one cycle and its running area
    float shKey[3] = {-1e9f, -1e9f, -1e9f};                             // the shape, bend and sync the table was built from
    double sTone = 0, sBright = 0, sSpace = 0, sGL = 1, sGR = 1, sMuf = 1, sSend = 0, lpRound = 0, lpRound2 = 0, lpTilt = 0, mufL = 0, mufR = 0, mufL2 = 0, mufR2 = 0;
    std::vector<float> rv[4]; int rvLen[4] = {1, 1, 1, 1}; size_t rvW[4] = {0, 0, 0, 0}; double rvLp[4] = {0, 0, 0, 0}; int rvLive = 0;
};

} // namespace chip
