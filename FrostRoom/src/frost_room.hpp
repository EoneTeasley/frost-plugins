// FROST ROOM's sound: makes a modern sound sound like it comes out of an old room. Three things in a row, each one
// clickable on/off in the window and each with arrows to change it (his design, 2026-11-20):
//
//   PLAYER  (right of the TV)  VINYL, MIXTAPE, CD             what the music was on: crackle, hiss, wow, skips
//   CONSOLE (left of the TV)   NES, GAME BOY, SNES, PS1, N64,  the chip that played it: its sample rate, its 4-bit (or
//                              GAMECUBE, XBOX, XBOX SERIES X   1-bit) coding, its interpolation, its echo or reverb
//   TV      (the middle)       BLACK & WHITE TV, WOOD TV,      the speaker it came out of: its size, its box, its hum
//                              ARCADE CABINET, CRT TUBE TV,
//                              FLAT SCREEN, LAPTOP,
//                              OLD TELEPHONE, RADIO          (these two: FL Studio's "Old Telephone" and "Radio" EQ presets,
//                                                             played by Frost EQ's own code and starting points, 2026-11-23)
//
// The sound goes PLAYER -> CONSOLE -> TV. Each has an amount (how much of it), and MIX / OUTPUT at the end.
// Header-only C++17, no Audio Unit code (namespace froom), so another Frost plugin can include it. It includes Frost EQ's
// header (../../FrostEQ/src), which pulls in Accelerate's headers; nothing of Accelerate is called from here.
//
// Latency is fixed (kPlayerMs + the console's look-ahead, worked out in prepare()) whatever is switched on, so a
// switch never jumps in time and the dry sound lines up with the wet; the host is told the number.
// Nothing allocates in process(). Every switch of type or on/off crossfades over 30 ms, and a thing that comes back
// on starts from silence (its filters cleared), so a switch cannot burst.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../FrostSuite/kit/biquad.hpp"   // frost::BiquadF: the suite's one biquad (SUITE.md rule 1)
#include "../../FrostEQ/src/eq_params.h"     // Frost EQ's filters and its OLD TELEPHONE / RADIO starting points (SUITE.md rule 1)

namespace froom {

constexpr int kTVs = 8, kConsoles = 8, kPlayers = 3;
// 6 and 7 (his ask 2026-11-23): FL Studio's own "Old Telephone" and "Radio" EQ presets, played through Frost EQ
static const char *const kTVNames[kTVs] = {"Black & White TV", "Wood TV", "Arcade Cabinet", "CRT Tube TV", "Flat Screen", "Laptop", "Old Telephone", "Radio"};
static const char *const kTVEras[kTVs] = {"1950s", "1970s", "1980s", "1990s", "2010s", "2010s", "1960s", "1950s"};
static const bool kTVHasScreen[kTVs] = {true, true, true, true, true, true, false, false};   // the phone and the radio show no picture
static const char *const kConsoleNames[kConsoles] = {"NES", "Game Boy", "SNES", "PS1", "N64", "GameCube", "Xbox", "Xbox Series X"};
static const char *const kConsoleYears[kConsoles] = {"1985", "1989", "1991", "1995", "1996", "2001", "2001", "2020"};
static const char *const kPlayerNames[kPlayers] = {"Vinyl", "Mixtape", "CD"};
static const char *const kPlayerEras[kPlayers] = {"record", "cassette", "compact disc"};

constexpr double kPi = 3.14159265358979323846;
constexpr float kPlayerMs = 2.5f;      // the players' wow and skips read from this far back
constexpr float kFadeMs = 30.f;

struct Params {
    bool tvOn = true, consoleOn = true, playerOn = false;
    int tv = 3, console = 5, player = 0;
    float tvAmt = 1, chipAmt = 1, wear = 0.4f, mix = 1, outDb = 0;
};

// ------------------------------------------------------------------ small parts
struct Rng {
    uint32_t s = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 1) : s(seed ? seed : 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.f / 16777216.f); }          // 0..1
    float bi() { return uni() * 2.f - 1.f; }                            // -1..1
};

// Filters: frost::BiquadF (FrostSuite/kit/biquad.hpp), transposed direct form II in float, every design with the
// 5 Hz floor this engine always used (lo = 5). Bit-identical to the Biquad this file carried until 2026-11-22
// (FrostSuite/tests/biquad_parity.cpp case 3; the old struct is in attic/froom-biquad-before-kit.hpp).

struct OnePole {   // y += a (x - y)
    float a = 1, y = 0;
    void lp(double sr, double f) { a = float(1 - std::exp(-2 * kPi * std::min(f, sr * 0.49) / sr)); }
    float run(float x) { y += a * (x - y); return y; }
    float hp(float x) { return x - run(x); }
    void clear() { y = 0; }
};

// a fixed delay line (allocated in prepare)
struct Delay {
    std::vector<float> b; int w = 0, mask = 0;
    void alloc(int n) { int s = 1; while (s < n + 4) s <<= 1; b.assign(s, 0.f); mask = s - 1; w = 0; }
    void clear() { std::fill(b.begin(), b.end(), 0.f); }
    void push(float x) { b[w] = x; w = (w + 1) & mask; }
    float at(int d) const { return b[(w - 1 - d) & mask]; }                 // d = 0: the newest
    float frac(float d) const {                                            // cubic between samples
        int i = (int)d; float f = d - i;
        float y0 = at(i - 1 < 0 ? 0 : i - 1), y1 = at(i), y2 = at(i + 1), y3 = at(i + 2);
        float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

static inline float softSat(float x, float d, float bias = 0) {   // unity at small levels
    if (d < 1e-3f) return x;
    return (std::tanh(d * (x + bias)) - std::tanh(d * bias)) / d;
}
static inline float dbToGain(float db) { return std::pow(10.f, db / 20.f); }

// a slow envelope of the input: the noises (hum, hiss, crackle) follow the music and go quiet in silence
struct Presence {
    float env = 0, a = 0, r = 0;
    void prepare(double sr) { a = float(1 - std::exp(-1 / (0.01 * sr))); r = float(1 - std::exp(-1 / (0.6 * sr))); }
    float run(float x) {
        float v = std::fabs(x) > 1e-4f ? 1.f : 0.f;
        env += (v > env ? a : r) * (v - env);
        return env;
    }
};

// ------------------------------------------------------------------ TV speakers
struct TVSpec {
    float hp; int hpN; float lp; int lpN;
    float pf[3], pg[3], pq[3];
    float drive, bias, width;          // width: 0 = one speaker (mono), 1 = full stereo
    float humDb, hissDb, whineDb;      // relative to full scale, while sound plays
    float combMs, combFb;              // the box ringing (0 = none)
    float compThrDb, compRatio;        // the TV's own squash (ratio 1 = none)
    const char *eq = nullptr;          // a Frost EQ starting point by name: its bands replace hp / peaks / lp, after the drive
};
static const TVSpec kTVSpecs[kTVs] = {
    // hp  n   lp   n   peaks (Hz)              gains (dB)       Q              drive bias width hum  hiss whine comb fb   comp
    {300, 4, 3600, 4, {650, 1250, 2400}, {4, 6, -3}, {3.0f, 1.4f, 1.2f}, 2.6f, 0.15f, 0.0f, -46, -60, -200, 1.1f, 0.30f, -20, 2.5f},  // black & white
    {85, 2, 5600, 2, {160, 700, 2600}, {5, 1.5f, -3}, {1.2f, 1.0f, 1.0f}, 1.6f, 0.08f, 0.0f, -58, -66, -200, 2.3f, 0.22f, -14, 1.6f},  // wood TV
    {120, 2, 7200, 2, {380, 2800, 5200}, {2, 6, 2}, {2.0f, 1.0f, 2.0f}, 2.2f, 0.0f, 0.0f, -56, -62, -200, 1.6f, 0.35f, -16, 3.0f},   // arcade
    {140, 2, 7600, 2, {260, 1800, 4500}, {3, 4, -2}, {2.0f, 1.2f, 1.5f}, 1.25f, 0.05f, 0.0f, -64, -68, -52, 0.9f, 0.18f, -18, 2.0f}, // CRT tube
    {165, 4, 12500, 2, {1100, 4200, 9000}, {-5, 3, -2}, {0.8f, 1.0f, 1.5f}, 1.0f, 0.0f, 0.75f, -200, -80, -200, 0.55f, -0.4f, -20, 2.5f}, // flat screen
    {380, 4, 15500, 2, {900, 3400, 7000}, {-4, 6, 2}, {1.0f, 1.4f, 2.0f}, 1.15f, 0.0f, 0.35f, -200, -76, -200, 0.0f, 0.0f, -24, 4.0f}, // laptop
    // the tone is Frost EQ's (the hp / lp / peaks here are not used); one small speaker each, a line's hiss, a squash
    {20, 2, 18000, 2, {1000, 1000, 1000}, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, 1.3f, 0.0f, 0.0f, -200, -64, -200, 0.0f, 0.0f, -18, 3.0f, "OLD TELEPHONE"}, // old telephone
    {20, 2, 18000, 2, {1000, 1000, 1000}, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, 1.2f, 0.05f, 0.0f, -62, -60, -200, 0.0f, 0.0f, -16, 3.0f, "RADIO"},          // radio
};

struct TV {
    int kind = 3; double sr = 48000;
    frost::BiquadF hp[2][2], lp[2][2], pk[2][3];
    Delay comb[2]; int combD = 0;
    float compEnv = 0, compA = 0, compR = 0;
    float humPh = 0, whinePh = 0, humInc = 0, whineInc = 0;
    OnePole hissLp[2], hissHp[2];
    Rng rng{11};
    frosteq::BandDesign eqD[frosteq::kMaxStartBands]; frosteq::SvfState eqS[2][frosteq::kMaxStartBands][4]; int eqN = 0;
    void prepare(double s, int k) {
        sr = s; kind = k; const TVSpec &t = kTVSpecs[k];
        for (int c = 0; c < 2; c++) {
            if (t.hpN == 4) { hp[c][0].highpass(t.hp, 0.5412, sr, 5); hp[c][1].highpass(t.hp, 1.3066, sr, 5); } else { hp[c][0].highpass(t.hp, 0.7071, sr, 5); hp[c][1].identity(); }
            if (t.lpN == 4) { lp[c][0].lowpass(t.lp, 0.5412, sr, 5); lp[c][1].lowpass(t.lp, 1.3066, sr, 5); } else { lp[c][0].lowpass(t.lp, 0.7071, sr, 5); lp[c][1].identity(); }
            for (int i = 0; i < 3; i++) pk[c][i].peak(t.pf[i], t.pq[i], t.pg[i], sr, 5);
            comb[c].alloc((int)(sr * 0.01) + 8);
            hissLp[c].lp(sr, 7000); hissHp[c].lp(sr, 900);
        }
        eqN = 0;
        if (t.eq) {   // Frost EQ's own bands, designed by Frost EQ's own code
            int st = frosteq::startNamed(t.eq);
            if (st >= 0) for (int b = 0; b < frosteq::kStarts[st].n; b++) {
                const frosteq::BandSet &x = frosteq::kStarts[st].bands[b];
                if (x.used && x.on) eqD[eqN++] = frosteq::designBand(x.type, x.slope, x.freq, x.q, x.gain, sr);
            }
        }
        combD = std::max(1, (int)std::lround(t.combMs * 0.001 * sr));
        compA = float(1 - std::exp(-1 / (0.004 * sr))); compR = float(1 - std::exp(-1 / (0.12 * sr)));
        humInc = float(60.0 / sr); whineInc = float(15734.0 / sr);
        clear();
    }
    void clear() {
        for (int c = 0; c < 2; c++) {
            for (auto &b : hp[c]) b.reset(); for (auto &b : lp[c]) b.reset(); for (auto &b : pk[c]) b.reset();
            comb[c].clear(); hissLp[c].clear(); hissHp[c].clear();
            for (auto &b : eqS[c]) for (auto &st : b) st = frosteq::SvfState();
        }
        compEnv = 0;
    }
    void run(float &L, float &R, float presence) {
        const TVSpec &t = kTVSpecs[kind];
        float m = 0.5f * (L + R), s = 0.5f * (L - R) * t.width;
        float x[2] = {m + s, m - s};
        for (int c = 0; c < 2; c++) {
            float v;
            if (eqN > 0) {   // the speaker's crunch, then Frost EQ's curve (the phone line / the radio's band)
                double d = softSat(x[c], t.drive, t.bias);
                for (int b = 0; b < eqN; b++) for (int k = 0; k < eqD[b].n; k++) d = frosteq::tick(eqD[b].st[k], eqS[c][b][k], d);
                v = (float)d;
            } else {
                v = hp[c][1].run(hp[c][0].run(x[c]));
                for (auto &b : pk[c]) v = b.run(v);
                v = softSat(v, t.drive, t.bias);
                v = lp[c][1].run(lp[c][0].run(v));
            }
            if (t.combMs > 0) { float y = v + t.combFb * comb[c].at(combD - 1); comb[c].push(y); v = y * (1 - std::fabs(t.combFb) * 0.5f); }
            x[c] = v;
        }
        if (t.compRatio > 1.01f) {   // the TV's own squash, both sides together
            float lvl = std::max(std::fabs(x[0]), std::fabs(x[1]));
            compEnv += (lvl > compEnv ? compA : compR) * (lvl - compEnv);
            float thr = dbToGain(t.compThrDb);
            if (compEnv > thr) { float g = std::pow(compEnv / thr, 1.f / t.compRatio - 1.f); x[0] *= g; x[1] *= g; }
        }
        // the noises: mains hum (and its buzz), hiss, a CRT's 15.7 kHz whine; all while sound plays
        if (presence > 0.001f) {
            humPh += humInc; if (humPh >= 1) humPh -= 1;
            float hum = 0;
            if (t.humDb > -150) {
                float a = std::sin(float(2 * kPi) * humPh), b = std::sin(float(4 * kPi) * humPh), c3 = std::sin(float(6 * kPi) * humPh);
                hum = dbToGain(t.humDb) * (0.6f * a + 0.3f * b + 0.25f * c3);
            }
            float wh = 0;
            if (t.whineDb > -150 && 15734.0 < sr * 0.45) { whinePh += whineInc; if (whinePh >= 1) whinePh -= 1; wh = dbToGain(t.whineDb) * std::sin(float(2 * kPi) * whinePh); }
            for (int c = 0; c < 2; c++) {
                float n = rng.bi();
                float hiss = hissLp[c].run(n); hiss = hiss - hissHp[c].run(hiss);
                x[c] += presence * (hum + wh + dbToGain(t.hissDb) * 3.f * hiss);
            }
        }
        L = x[0]; R = x[1];
    }
};

// ------------------------------------------------------------------ game consoles
enum Coder { kNone, kDpcm1, kLinear4, kBrr, kVag, kVadpcm, kDspAdpcm, kIma };
enum Interp { kHold, kLinear, kGauss, kCubic };
struct ConsoleSpec {
    float rate; Coder coder; int block; Interp interp; bool normalize;
    float hp1, hp2, lpPost;            // output filters (one-pole), 0 = none
    float echoMs, echoFb, echoMix;     // the SNES's echo
    float verbMix, verbSize;           // PS1 / N64 reverb
};
static const ConsoleSpec kConsoleSpecs[kConsoles] = {
    // rate     coder      block interp  norm   hp1   hp2   lp      echo ms fb   mix    verb mix size
    {16884.6f, kDpcm1, 1, kHold, true, 90, 440, 14000, 0, 0, 0, 0, 0},           // NES: the DMC's 1-bit delta at 16.9 kHz
    {8192.f, kLinear4, 1, kHold, true, 160, 0, 0, 0, 0, 0, 0, 0},                // Game Boy: 4-bit wave at 8 kHz, raw steps
    {32000.f, kBrr, 16, kGauss, false, 20, 0, 0, 112, 0.42f, 0.24f, 0, 0},       // SNES: BRR, gaussian, echo
    {37800.f, kVag, 28, kGauss, false, 20, 0, 15000, 0, 0, 0, 0.18f, 1.0f},      // PS1: XA/VAG ADPCM, SPU reverb
    {22050.f, kVadpcm, 16, kCubic, false, 25, 0, 9000, 0, 0, 0, 0.12f, 0.6f},    // N64: VADPCM at 22 kHz, muffled, reverb
    {32000.f, kDspAdpcm, 14, kCubic, false, 15, 0, 15000, 0, 0, 0, 0, 0},        // GameCube: DSP-ADPCM at 32 kHz
    {48000.f, kIma, 1, kLinear, false, 10, 0, 0, 0, 0, 0, 0, 0},                 // Xbox: IMA ADPCM at 48 kHz
    {192000.f, kNone, 1, kLinear, false, 0, 0, 0, 0, 0, 0, 0, 0},                // Xbox Series X: clean (the host's own rate)
};

// two-tap prediction filters the coders choose from per block
struct Pred { float a1, a2; };
static const Pred kBrrPred[4] = {{0, 0}, {15.f / 16, 0}, {61.f / 32, -15.f / 16}, {115.f / 64, -13.f / 16}};
static const Pred kVagPred[5] = {{0, 0}, {60.f / 64, 0}, {115.f / 64, -52.f / 64}, {98.f / 64, -55.f / 64}, {122.f / 64, -60.f / 64}};
static const Pred kVadPred[4] = {{0, 0}, {0.9f, 0}, {1.8f, -0.85f}, {1.5f, -0.6f}};
static const Pred kDspPred[8] = {{0, 0}, {1, 0}, {1.9f, -0.92f}, {1.75f, -0.78f}, {1.6f, -0.65f}, {1.4f, -0.48f}, {1.2f, -0.3f}, {0.5f, 0}};
static const int kImaIndex[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
static const int kImaStep[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
    88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

// a small reverb: four feedback delay lines with damping (PS1 SPU / N64 style rooms)
struct SmallVerb {
    Delay d[4]; int len[4] = {1, 1, 1, 1}; OnePole damp[4]; float fb = 0.7f;
    void prepare(double sr, float size) {
        static const float ms[4] = {29.7f, 37.1f, 41.1f, 43.7f};
        for (int i = 0; i < 4; i++) { len[i] = std::max(8, (int)(ms[i] * size * 1.6f * 0.001 * sr)); d[i].alloc(len[i] + 4); damp[i].lp(sr, 5200); }
        fb = 0.62f + 0.12f * size;
    }
    void clear() { for (int i = 0; i < 4; i++) { d[i].clear(); damp[i].clear(); } }
    void run(float inL, float inR, float &oL, float &oR) {
        float o[4]; for (int i = 0; i < 4; i++) o[i] = damp[i].run(d[i].at(len[i] - 1));
        float h0 = o[0] + o[1], h1 = o[0] - o[1], h2 = o[2] + o[3], h3 = o[2] - o[3];   // Hadamard mix
        float m[4] = {(h0 + h2) * 0.5f, (h1 + h3) * 0.5f, (h0 - h2) * 0.5f, (h1 - h3) * 0.5f};
        d[0].push(inL + fb * m[0]); d[1].push(inR + fb * m[1]); d[2].push(inL + fb * m[2]); d[3].push(inR + fb * m[3]);
        oL = o[0] + o[2]; oR = o[1] + o[3];
    }
};

struct Console {
    int kind = 5; double sr = 48000; float low = 32000, r = 1; bool decimate = true;
    int lookahead = 0;                  // host samples, the same for every console (set by the engine)
    static constexpr int kRing = 256;   // decoded low-rate samples kept
    struct Chan {
        frost::BiquadF aa[4]; float prevIn = 0;
        float fifo[32]; int nf = 0;
        float out[kRing]; int64_t decoded = -1;        // index of the newest decoded low-rate sample
        float p1 = 0, p2 = 0;                          // the coder's last two decoded samples
        int dpcm = 64; int imaIdx = 0; float imaPred = 0;
        float env = 0.01f;                             // NES / Game Boy: the level the 1- and 4-bit steps follow
        float envRing[32];
        OnePole hp1, hp2, lpo;
    } ch[2];
    double t = 0; int64_t n = -1;       // low-rate time and the newest low-rate input index
    Delay echo[2]; int echoD = 1; OnePole echoLp[2];
    SmallVerb verb;
    float envRel = 0;

    void prepare(double s, int k, int look) {
        sr = s; kind = k; lookahead = look; const ConsoleSpec &c = kConsoleSpecs[k];
        low = (float)std::min<double>(c.rate, sr); r = float(low / sr); decimate = low < sr * 0.999;
        for (auto &h : ch) {
            for (int i = 0; i < 4; i++) { static const double q[4] = {0.5098, 0.6013, 0.9000, 2.5629};   // 8th-order Butterworth
                if (decimate) h.aa[i].lowpass(low * 0.45, q[i], sr, 5); else h.aa[i].identity(); }
            if (c.hp1 > 0) h.hp1.lp(sr, c.hp1); if (c.hp2 > 0) h.hp2.lp(sr, c.hp2); if (c.lpPost > 0) h.lpo.lp(sr, c.lpPost);
        }
        if (c.echoMs > 0) { echoD = (int)(c.echoMs * 0.001 * sr); for (auto &e : echo) e.alloc(echoD + 4); for (auto &e : echoLp) e.lp(sr, 3500); }
        if (c.verbMix > 0) verb.prepare(sr, c.verbSize);
        envRel = float(std::exp(-1 / (0.35 * low)));
        clear();
    }
    void clear() {
        for (auto &h : ch) {
            for (auto &b : h.aa) b.reset();
            h.prevIn = 0; h.nf = 0; std::fill(std::begin(h.out), std::end(h.out), 0.f); h.decoded = -1;
            h.p1 = h.p2 = 0; h.dpcm = 64; h.imaIdx = 0; h.imaPred = 0; h.env = 0.01f;
            h.hp1.clear(); h.hp2.clear(); h.lpo.clear();
        }
        t = -r; n = -1;   // the first host sample lands on low-rate index 0, at time 0
        const ConsoleSpec &c = kConsoleSpecs[kind];
        if (c.echoMs > 0) for (int i = 0; i < 2; i++) { echo[i].clear(); echoLp[i].clear(); }
        if (c.verbMix > 0) verb.clear();
    }

    // block coders: pick the prediction filter and step size with the least error, then write what the chip would decode
    template <int N>
    static void codeBlock(Chan &h, const float *x, int len, const Pred (&pred)[N], int maxShift) {
        int bestF = 0, bestS = 0; double bestE = 1e300;
        for (int f = 0; f < N; f++) for (int s = 0; s <= maxShift; s++) {
            float p1 = h.p1, p2 = h.p2, step = float(1 << s) * 0.5f; double e = 0;
            for (int i = 0; i < len; i++) {
                float pr = pred[f].a1 * p1 + pred[f].a2 * p2;
                float q = std::round((x[i] - pr) / step); q = std::min(7.f, std::max(-8.f, q));
                float d = std::min(32767.f, std::max(-32768.f, q * step + pr));
                e += double(x[i] - d) * (x[i] - d); p2 = p1; p1 = d;
                if (e >= bestE) break;
            }
            if (e < bestE) { bestE = e; bestF = f; bestS = s; }
        }
        float step = float(1 << bestS) * 0.5f;
        for (int i = 0; i < len; i++) {
            float pr = pred[bestF].a1 * h.p1 + pred[bestF].a2 * h.p2;
            float q = std::round((x[i] - pr) / step); q = std::min(7.f, std::max(-8.f, q));
            float d = std::min(32767.f, std::max(-32768.f, q * step + pr));
            h.p2 = h.p1; h.p1 = d;
            h.out[(h.decoded + 1 + i) & (kRing - 1)] = d * (1.f / 32768.f);
        }
        h.decoded += len;
    }

    // one low-rate sample into the chip
    void feed(Chan &h, float x) {
        const ConsoleSpec &c = kConsoleSpecs[kind];
        if (c.normalize) {   // the 1- and 4-bit steps follow the sound's own level, so a quiet track crunches instead of vanishing
            float a = std::fabs(x); h.env = std::max(a, h.env * envRel); h.env = std::max(h.env, 0.003f);
            x = x / (h.env * 1.05f);
        }
        float y;
        switch (c.coder) {
        case kDpcm1: {   // NES DMC: one bit a sample, the counter steps 2 up or 2 down
            // driven at about a quarter of its range, as NES samples were, so the 2-step slope does not swallow the highs
            float target = 64 + x * 16;
            if (target > h.dpcm + 1) { if (h.dpcm <= 125) h.dpcm += 2; } else if (target < h.dpcm - 1) { if (h.dpcm >= 2) h.dpcm -= 2; }
            y = (h.dpcm - 64) / 16.f; break; }
        case kLinear4: {   // Game Boy wave: 16 steps
            float q = std::round(x * 7.5f + 7.5f); q = std::min(15.f, std::max(0.f, q));
            y = (q - 7.5f) / 7.5f; break; }
        case kIma: {
            int v = (int)std::lround(std::min(1.f, std::max(-1.f, x)) * 32767.f);
            int step = kImaStep[h.imaIdx], diff = v - (int)h.imaPred, code = 0;
            if (diff < 0) { code = 8; diff = -diff; }
            int dq = step >> 3;
            if (diff >= step) { code |= 4; diff -= step; dq += step; }
            if (diff >= step >> 1) { code |= 2; diff -= step >> 1; dq += step >> 1; }
            if (diff >= step >> 2) { code |= 1; dq += step >> 2; }
            h.imaPred = std::min(32767.f, std::max(-32768.f, h.imaPred + ((code & 8) ? -dq : dq)));
            h.imaIdx = std::min(88, std::max(0, h.imaIdx + kImaIndex[code]));
            y = h.imaPred / 32768.f; break; }
        case kNone: y = x; break;
        default: {   // block coders
            h.fifo[h.nf] = std::min(1.f, std::max(-1.f, x)) * 32767.f;
            h.envRing[h.nf] = h.env; h.nf++;
            if (h.nf == c.block) {
                if (c.coder == kBrr) codeBlock(h, h.fifo, c.block, kBrrPred, 12);
                else if (c.coder == kVag) codeBlock(h, h.fifo, c.block, kVagPred, 12);
                else if (c.coder == kVadpcm) codeBlock(h, h.fifo, c.block, kVadPred, 12);
                else codeBlock(h, h.fifo, c.block, kDspPred, 11);
                h.nf = 0;
            }
            return; }
        }
        if (c.normalize) y *= h.env * 1.05f;
        h.decoded++; h.out[h.decoded & (kRing - 1)] = y;
    }

    float readAt(const Chan &h, double pos) const {
        const ConsoleSpec &c = kConsoleSpecs[kind];
        int64_t i = (int64_t)std::floor(pos); float f = float(pos - i);
        auto s = [&](int64_t k) { return (k < 0 || k > h.decoded) ? 0.f : h.out[k & (kRing - 1)]; };
        switch (c.interp) {
        case kHold: return s(i);
        case kLinear: return s(i) + f * (s(i + 1) - s(i));
        case kGauss: {   // the SNES / PS1 gaussian: four taps, soft
            float w[4], sum = 0; const float k2 = 1.f / (2 * 0.62f * 0.62f);
            for (int j = 0; j < 4; j++) { float d = (j - 1) - f; w[j] = std::exp(-d * d * k2); sum += w[j]; }
            return (w[0] * s(i - 1) + w[1] * s(i) + w[2] * s(i + 1) + w[3] * s(i + 2)) / sum; }
        default: {
            float y0 = s(i - 1), y1 = s(i), y2 = s(i + 1), y3 = s(i + 2);
            float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1; }
        }
    }

    void run(float &L, float &R) {
        const ConsoleSpec &c = kConsoleSpecs[kind];
        float in[2] = {L, R}, o[2];
        double tPrev = t; t += r;
        bool tick = std::floor(t) > std::floor(tPrev);
        for (int k = 0; k < 2; k++) {
            Chan &h = ch[k];
            float x = in[k];
            for (auto &b : h.aa) x = b.run(x);
            if (tick) {
                double alpha = (t - std::floor(t)) / r;            // how far back from this host sample the low sample sits
                float v = float(x + (h.prevIn - x) * std::min(1.0, alpha));
                feed(h, v);
            }
            h.prevIn = x;
        }
        if (tick) n = (int64_t)std::floor(t);
        double pos = t - lookahead * (double)r;
        for (int k = 0; k < 2; k++) {
            Chan &h = ch[k];
            float y = readAt(h, pos);
            if (c.hp1 > 0) y = h.hp1.hp(y);
            if (c.hp2 > 0) y = h.hp2.hp(y);
            if (c.lpPost > 0) y = h.lpo.run(y);
            o[k] = y;
        }
        if (c.echoMs > 0) {   // the SNES echo: a dark repeat that feeds back
            for (int k = 0; k < 2; k++) {
                float e = echoLp[k].run(echo[k].at(echoD - 1));
                echo[k].push(o[k] + c.echoFb * e);
                o[k] += c.echoMix * e;
            }
        }
        if (c.verbMix > 0) { float vl, vr; verb.run(o[0], o[1], vl, vr); o[0] += c.verbMix * vl; o[1] += c.verbMix * vr; }
        L = o[0]; R = o[1];
    }
    // the look-ahead this console needs, in host samples
    static int needs(int k, double sr) {
        const ConsoleSpec &c = kConsoleSpecs[k];
        double low = std::min<double>(c.rate, sr);
        return (int)std::ceil((c.block + 4) * sr / low) + 1;
    }
};

// ------------------------------------------------------------------ players
struct Player {
    int kind = 0; double sr = 48000; int center = 1;
    Delay line[2];
    float wear = 0.4f;
    double ph1 = 0, ph2 = 0, rot = 0; float drift = 0, driftT = 0;
    Rng rng{29};
    frost::BiquadF side, lp[2], hpf[2], bump[2], lp2[2];
    OnePole hissLp[2], hissHp[2];
    float click[2] = {0, 0}, pop[2] = {0, 0}; OnePole popLp[2], clickHp[2];
    float drop = 1, dropT = 1; int dropLeft = 0; float dropA = 0;
    // CD skips
    int skips = 0, clicks = 0, drops = 0;   // counted for tools/frtest
    Delay hist[2]; bool skipping = false; int64_t segStart = 0, k = 0, now = 0; int segLen = 1, repeats = 0, xf = 0, holdLeft = 0; float hold[2] = {0, 0};
    void prepare(double s, int kd) {
        sr = s; kind = kd; center = (int)std::lround(kPlayerMs * 0.001 * sr);
        for (int c = 0; c < 2; c++) {
            line[c].alloc(center * 2 + 8); hist[c].alloc((int)(sr * 1.5));
            hissLp[c].lp(sr, kind == 1 ? 9000 : 6000); hissHp[c].lp(sr, kind == 1 ? 2500 : 800);
            popLp[c].lp(sr, 600); clickHp[c].lp(sr, 1800);
            hpf[c].highpass(kind == 1 ? 35 : 22, 0.7071, sr, 5); bump[c].peak(85, 1.0, kind == 1 ? 3 : 0, sr, 5);
        }
        side.highpass(140, 0.7071, sr, 5);
        setWear(wear, true);
        clear();
    }
    void setWear(float w, bool force = false) {
        if (!force && std::fabs(w - wear) < 0.01f) return;
        wear = w;
        for (int c = 0; c < 2; c++) {
            if (kind == 0) { lp[c].lowpass(16000 - 6000 * w, 0.6, sr, 5); lp2[c].identity(); }
            else if (kind == 1) { lp[c].lowpass(13500 - 8000 * w, 0.75, sr, 5); lp2[c].lowpass(15000 - 7000 * w, 0.6, sr, 5); }
            else { lp[c].lowpass(20000, 0.7071, sr, 5); lp2[c].identity(); }
        }
    }
    void clear() {
        for (int c = 0; c < 2; c++) {
            line[c].clear(); hist[c].clear(); lp[c].reset(); lp2[c].reset(); hpf[c].reset(); bump[c].reset();
            hissLp[c].clear(); hissHp[c].clear(); popLp[c].clear(); clickHp[c].clear(); click[c] = pop[c] = 0;
        }
        side.reset(); drop = dropT = 1; dropLeft = 0; skipping = false; xf = 0; holdLeft = 0; now = 0;
    }
    void run(float &L, float &R, float presence) {
        float in[2] = {L, R}, o[2];
        const float w = wear;
        if (kind == 2) {   // CD: 16 bits, and with wear it skips (repeats a bit, then catches up) and glitches
            for (int c = 0; c < 2; c++) hist[c].push(in[c]);
            now++;
            if (!skipping && presence > 0.5f && rng.uni() < w * w * 0.6f / sr) {
                skipping = true; segLen = (int)(sr * (0.05 + 0.12 * rng.uni())); repeats = 2 + (int)(rng.uni() * 3.f * w + 0.5f);
                segStart = now - center - segLen; k = 0; skips++;
            }
            if (!holdLeft && presence > 0.5f && rng.uni() < w * 1.5f / sr) { holdLeft = (int)(sr * (0.001 + 0.003 * rng.uni())); hold[0] = hold[1] = 2; }
            for (int c = 0; c < 2; c++) {
                float live = hist[c].at(center);
                float y = live;
                if (skipping) {
                    int64_t pos = segStart + (k % segLen);
                    float rep = hist[c].at((int)(now - 1 - pos));
                    int inSeg = (int)(k % segLen), fx = (int)(0.003 * sr);
                    float g = std::min(1.f, std::min(inSeg / (float)fx, (segLen - inSeg) / (float)fx));   // each repeat fades in and out
                    y = rep * g;
                }
                if (holdLeft) { if (hold[c] > 1.5f) hold[c] = y; y = hold[c]; }
                // 16 bits with a little dither
                y = std::round(y * 32767.f + (presence > 0.01f ? rng.uni() - rng.uni() : 0.f)) / 32767.f;   // no dither in silence
                o[c] = lp[c].run(y);
            }
            if (holdLeft) holdLeft--;
            if (skipping && ++k >= (int64_t)segLen * repeats) skipping = false;
            L = o[0]; R = o[1]; return;
        }
        // wow and flutter: the read point moves; vinyl turns at 33 1/3, a tape wobbles faster and drifts
        double f1 = kind == 0 ? 0.555 : 0.9, f2 = kind == 0 ? 0.0 : 6.5;
        float dev1 = kind == 0 ? 0.0006f + 0.0024f * w : 0.0008f + 0.0040f * w;
        float dev2 = kind == 0 ? 0.f : 0.0003f + 0.0012f * w;
        ph1 += f1 / sr; if (ph1 >= 1) ph1 -= 1; ph2 += f2 / sr; if (ph2 >= 1) ph2 -= 1;
        rot = ph1;
        if (--driftT <= 0) { driftT = float(sr * 0.25); drift = rng.bi(); }
        float d = float(dev1 / (2 * kPi * f1) * sr * std::sin(2 * kPi * ph1) * (1 + 0.25f * drift))
                + (f2 > 0 ? float(dev2 / (2 * kPi * f2) * sr * std::sin(2 * kPi * ph2)) : 0.f);
        d = std::min((float)center - 2, std::max(-(float)center + 2, d));
        for (int c = 0; c < 2; c++) { line[c].push(in[c]); o[c] = line[c].frac(center + d); }
        if (kind == 0) {   // vinyl: bass in the middle, a soft top, a little groove grit
            float m = 0.5f * (o[0] + o[1]), s = side.run(0.5f * (o[0] - o[1]));
            o[0] = m + s; o[1] = m - s;
            for (int c = 0; c < 2; c++) o[c] = lp[c].run(hpf[c].run(softSat(o[c], 1.05f + 0.6f * w)));
        } else {           // mixtape: head bump, tape squash, the top end going with age, dropouts
            for (int c = 0; c < 2; c++) o[c] = lp2[c].run(lp[c].run(softSat(bump[c].run(hpf[c].run(o[c])), 1.3f + 1.6f * w, 0.04f)));
            if (dropLeft <= 0 && presence > 0.5f && rng.uni() < w * 0.3f / sr) { dropLeft = (int)(sr * (0.04 + 0.16 * rng.uni())); dropT = 0.25f + 0.4f * rng.uni(); drops++; }
            float target = dropLeft > 0 ? dropT : 1.f; if (dropLeft > 0) dropLeft--;
            drop += (target - drop) * float(1 - std::exp(-1 / (0.006 * sr)));
            o[0] *= drop; o[1] *= drop;
        }
        if (presence > 0.001f) {
            float hissDb = kind == 0 ? -66 + 14 * w : -58 + 12 * w;
            float hg = dbToGain(hissDb) * 3.f * presence;
            // crackle: little clicks, more of them with wear, bunching up once a turn
            float rate = kind == 0 ? (2 + 70 * w) * float(1 + 0.6 * std::sin(2 * kPi * rot)) : 0.f;
            float popRate = kind == 0 ? 0.7f * w : 0.f;
            for (int c = 0; c < 2; c++) {
                float n = hissLp[c].run(rng.bi()); n = n - hissHp[c].run(n);
                o[c] += hg * n;
                if (kind == 0) {
                    if (rng.uni() < rate / sr) click[c] = (rng.bi() > 0 ? 1 : -1) * (0.004f + 0.05f * w) * (0.3f + 2.f * rng.uni() * rng.uni()), clicks++;
                    if (rng.uni() < popRate / sr) pop[c] = (0.03f + 0.12f * w) * (0.5f + rng.uni());
                    float cl = click[c]; click[c] *= -0.55f;
                    float pp = popLp[c].run(pop[c]); pop[c] *= 0.92f;
                    o[c] += presence * (clickHp[c].hp(cl) + pp - popLp[c].y * 0.5f);
                }
            }
        }
        L = o[0]; R = o[1];
    }
};

// ------------------------------------------------------------------ the make-up gains (tools/frtest --calibrate writes them)
#include "frost_room_gains.h"

// ------------------------------------------------------------------ one row: PLAYER -> CONSOLE -> TV
struct Engine {
    Params p;
    double sr = 48000; int nCh = 2, nIn = 2;
    int consoleLook = 0, playerLook = 0;
    TV tv[kTVs]; Console con[kConsoles]; Player pl[kPlayers];
    Delay dryD[2], conByp[2], plByp[2];
    Presence pres;
    // each stage: what plays now, what is fading out, and how far the fade has gone
    struct Slot { int cur = -1, prev = -1; float fade = 1; float amt = 1; };
    Slot sTV, sCon, sPl;
    float fadeStep = 0, smooth = 0;
    float mixS = 1, outS = 1;
    // for the window
    std::atomic<float> level{0.f};
    static constexpr int kScopeN = 512;
    float scope[kScopeN]; std::atomic<int> scopeW{0};
    float lvlAcc = 0; int lvlN = 0;

    static int latencyFor(double sr) {
        int look = 0; for (int k = 0; k < kConsoles; k++) look = std::max(look, Console::needs(k, sr));
        return look + (int)std::lround(kPlayerMs * 0.001 * sr);
    }
    int latency() const { return consoleLook + playerLook; }

    void prepare(double s, int channels) {
        sr = s; nCh = channels;
        consoleLook = 0; for (int k = 0; k < kConsoles; k++) consoleLook = std::max(consoleLook, Console::needs(k, sr));
        playerLook = (int)std::lround(kPlayerMs * 0.001 * sr);
        for (int k = 0; k < kTVs; k++) tv[k].prepare(sr, k);
        for (int k = 0; k < kConsoles; k++) con[k].prepare(sr, k, consoleLook);
        for (int k = 0; k < kPlayers; k++) pl[k].prepare(sr, k);
        for (int c = 0; c < 2; c++) { dryD[c].alloc(latency() + 8); conByp[c].alloc(consoleLook + 8); plByp[c].alloc(playerLook + 8); }
        pres.prepare(sr);
        fadeStep = float(1.0 / (kFadeMs * 0.001 * sr));
        smooth = float(1 - std::exp(-1 / (0.02 * sr)));
        std::fill(std::begin(scope), std::end(scope), 0.f);
        clear(); snap();
    }
    void setInputChannels(int n) { nIn = n; }
    void clear() {
        for (auto &t : tv) t.clear(); for (auto &c : con) c.clear(); for (auto &q : pl) q.clear();
        for (int c = 0; c < 2; c++) { dryD[c].clear(); conByp[c].clear(); plByp[c].clear(); }
        pres.env = 0;
    }
    void snap() {   // jump straight to the controls (no fades), after a reset
        sTV = {p.tvOn ? p.tv : -1, -1, 1, p.tvAmt}; sCon = {p.consoleOn ? p.console : -1, -1, 1, p.chipAmt};
        sPl = {p.playerOn ? p.player : -1, -1, 1, 1};
        mixS = p.mix; outS = dbToGain(p.outDb);
    }

    // a control moved: start a fade if what plays changed; the new one starts from silence
    template <class T, int N>
    void follow(Slot &s, int want, T (&arr)[N]) {
        if (want == s.cur) return;
        if (s.fade < 1 && want == s.prev) { std::swap(s.cur, s.prev); s.fade = 1 - s.fade; return; }
        s.prev = s.cur; s.cur = want; s.fade = 0;
        if (want >= 0) arr[want].clear();
    }

    template <class F>
    static void blendStage(Slot &s, float fadeStep, float &L, float &R, float bL, float bR, F &&runOne) {
        // runs the stage's current (and fading-out) type; -1 = off (the bypass, already in line with it)
        float cL = bL, cR = bR, pL = bL, pR = bR;
        if (s.cur >= 0) runOne(s.cur, cL, cR);
        if (s.fade < 1) {
            if (s.prev >= 0) runOne(s.prev, pL, pR);
            float g = s.fade, a = std::sin(float(kPi / 2) * g), b = std::cos(float(kPi / 2) * g);
            cL = cL * a + pL * b; cR = cR * a + pR * b;
            s.fade = std::min(1.f, s.fade + fadeStep);
            if (s.fade >= 1) s.prev = -1;
        }
        L = bL + s.amt * (cL - bL); R = bR + s.amt * (cR - bR);
    }

    void process(const float *const *in, float *const *out, int frames) {
        follow(sTV, p.tvOn ? p.tv : -1, tv);
        follow(sCon, p.consoleOn ? p.console : -1, con);
        follow(sPl, p.playerOn ? p.player : -1, pl);
        for (auto &q : pl) q.setWear(p.wear);
        const float outT = dbToGain(p.outDb);
        for (int i = 0; i < frames; i++) {
            float L = in[0][i], R = nIn > 1 ? in[1][i] : L;
            sTV.amt += smooth * (p.tvAmt - sTV.amt); sCon.amt += smooth * (p.chipAmt - sCon.amt);
            mixS += smooth * (p.mix - mixS); outS += smooth * (outT - outS);
            float pr = pres.run(0.5f * (L + R));
            dryD[0].push(L); dryD[1].push(R);
            float dL = dryD[0].at(latency()), dR = dryD[1].at(latency());
            // the player
            plByp[0].push(L); plByp[1].push(R);
            float bL = plByp[0].at(playerLook), bR = plByp[1].at(playerLook);
            blendStage(sPl, fadeStep, L, R, bL, bR, [&](int k, float &a, float &b) {
                float x = L, y = R; pl[k].run(x, y, pr); float g = kPlayerGain[k]; a = x * g; b = y * g; });
            // the console
            conByp[0].push(L); conByp[1].push(R);
            bL = conByp[0].at(consoleLook); bR = conByp[1].at(consoleLook);
            float cinL = L, cinR = R;
            blendStage(sCon, fadeStep, L, R, bL, bR, [&](int k, float &a, float &b) {
                float x = cinL, y = cinR; con[k].run(x, y); float g = kConsoleGain[k]; a = x * g; b = y * g; });
            // the TV
            float tinL = L, tinR = R;
            blendStage(sTV, fadeStep, L, R, tinL, tinR, [&](int k, float &a, float &b) {
                float x = tinL, y = tinR; tv[k].run(x, y, pr); float g = kTVGain[k]; a = x * g; b = y * g; });
            float oL = (dL + mixS * (L - dL)) * outS, oR = (dR + mixS * (R - dR)) * outS;
            if (!std::isfinite(oL) || !std::isfinite(oR)) { oL = oR = 0; clear(); }
            out[0][i] = oL; if (nCh > 1) out[1][i] = oR;
            float m = 0.5f * (oL + oR);
            int w = scopeW.load(std::memory_order_relaxed); scope[w] = m; scopeW.store((w + 1) % kScopeN, std::memory_order_relaxed);
            lvlAcc += m * m; if (++lvlN >= 512) { float rms = std::sqrt(lvlAcc / lvlN); level.store(std::min(1.f, rms * 4.f), std::memory_order_relaxed); lvlAcc = 0; lvlN = 0; }
        }
    }
    void copyScope(float *dst, int n) const {   // the newest n samples, oldest first
        int w = scopeW.load(std::memory_order_relaxed);
        for (int i = 0; i < n; i++) dst[i] = scope[(w - n + i + kScopeN * 4) % kScopeN];
    }
};

} // namespace froom
