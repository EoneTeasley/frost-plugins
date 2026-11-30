// FROST WATER HARP's sound: a bowed WATERPHONE (the "water harp"), made in code, no samples.
//
// A waterphone is a steel bowl with a ring of tall metal rods round its rim and a little water inside. A bow drawn
// across a rod makes it sing; the water, sloshing as the bowl moves, bends every rod's pitch up and down -- the wail
// from a hundred horror films. Here:
//   RODS   37 of them round the rim, one per key from C3 to C6, low to high going round. Each rod is a BOWED BAR made
//          as MODES (one resonator per way the rod can ring: its fundamental, a twin 2 cents above it
//          because no rod is perfectly round (the slow shimmer), and the clamped bar's overtones at 6.27x and 17.55x).
//          The bow is a friction curve: the slower the bow slips against the rod, the harder it grips (stick-slip),
//          which is what keeps a bowed rod singing. A key held = the bow on that rod; velocity = how hard it presses.
//   ANGLE  how the bow is tilted on the rod (the MOD WHEEL tilts it; the Angle setting parks it): straight = the singing
//          rod, then FOGHORN, GROAN, GHOST and SQUEAL as it tilts further (see bowTone).
//   WATER  a 2-D sloshing level (a damped spring, kicked at random by SLOSH, by every new note and by
//          SPINNING the harp in the window). Where the water leans, the rods on that side bend; WATER is how much
//          water is in the bowl (how far they bend, and how low the bowl itself rings).
//   BOWL   the steel/ice bowl rings along with the rods: six inharmonic bowl modes, driven by what the rods play.
//   SPACE  a long icy room (the DJ booth's own reverb engine, ~/RiderProjects/FrostBoothFX/src/boothfx.hpp).
//   TURN   which way the harp faces (the window sets it when you spin it): every rod is panned by where it stands.
// Every control is 0..1. New controls are only ever APPENDED (saved FL projects keep their values by index).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <array>
#include <memory>
#include <vector>
#include "../../FrostBoothFX/src/boothfx.hpp"

namespace fwh {

constexpr double kPi = 3.14159265358979323846;
// RIM, WOBBLE, STROKES, GRIT: added 2026-11-21 on his word ("there needs to be a way for me to control it ... the pacing it
// which the automatic midi bow goes is too fast i need to be able to control that"). Appended, so older songs keep theirs.
//   RIM      how much the other rods ring along with the one bowed: 0 = one clean rod, 0.5 = as built, 1 = twice that
//   WOBBLE   how far and how fast the water's ripples wobble the pitch: 0 = only the slow lean, 0.5 = as built
//   STROKES  the pace of a held key's bow: 0 = one endless steady bow, then strokes of 12 s (slow) down to 1 s (fast)
//   GRIT     the bow's scrape and hiss: 0 = glassy and clean, 0.5 = as built, 1 = scratchy
#ifndef SWELL_DB
#define SWELL_DB 12.0
#endif
enum { kBow = 0, kPressure, kWater, kSlosh, kSpace, kVolume, kTurn, kRing, kRim, kWobble, kStrokes, kGrit, kAngle, kNumParams };
enum { kRods = 37, kLowNote = 48, kVoices = 14 };

struct Spec { const char *name; float min, max, def; };
inline Spec spec(int i) {
    static const Spec s[kNumParams] = {
        {"Bow", 0, 1, 0.55f}, {"Pressure", 0, 1, 0.5f}, {"Water", 0, 1, 0.7f}, {"Slosh", 0, 1, 0.45f},
        {"Space", 0, 1, 0.5f}, {"Volume", 0, 1, 0.75f}, {"Turn", 0, 1, 0.0f}, {"Ring", 0, 1, 0.55f},
        {"Rim", 0, 1, 0.5f}, {"Wobble", 0, 1, 0.5f}, {"Pace", 0, 1, 0.3f}, {"Grit", 0, 1, 0.5f},
        {"Angle", 0, 1, 0.0f}};
    return s[std::max(0, std::min(kNumParams - 1, i))];
}
inline void defaults(float *v) { for (int i = 0; i < kNumParams; i++) v[i] = spec(i).def; }
// seconds one stroke of the bow lasts at STROKES s (0 = never turns: returns 0)
// PACE, slow to fast (2026-11-22, "it should go from slow to fast"): one stroke of the bow lasts 8 s just above the
// bottom and 0.14 s at the top (about 7 saws a second); it was 12 s to 1 s, 5.7 s as shipped, and nobody could hear it move
inline float strokeSeconds(float s) { return s <= 0.005f ? 0.0f : 8.0f * std::pow(0.14f / 8.0f, (s - 0.005f) / 0.995f); }

// ---- the six starting points (the moons down the right of the window). TURN is never touched by one.
struct Preset { const char *name, *line; float bow, pressure, water, slosh, space, volume, ring, rim, wobble, strokes, grit; };
enum { kNumPresets = 6 };
inline const Preset &preset(int i) {
    static const Preset p[kNumPresets] = {
        {"THE WAIL", "the horror-film waterphone: bowed, water rolling", 0.55f, 0.5f, 0.7f, 0.45f, 0.5f, 0.75f, 0.55f, 0.5f, 0.5f, 0.3f, 0.5f},
        {"STILL ICE", "no water: pure singing rods", 0.45f, 0.3f, 0.0f, 0.0f, 0.35f, 0.62f, 0.5f, 0.3f, 0.0f, 0.2f, 0.25f},
        {"DEEP BOWL", "a full bowl: deep, slow bends", 0.5f, 0.6f, 1.0f, 0.25f, 0.45f, 0.75f, 0.8f, 0.6f, 0.35f, 0.2f, 0.45f},
        {"STORM", "hard bow, water thrown about", 0.85f, 0.8f, 0.85f, 0.9f, 0.55f, 0.7f, 0.45f, 0.8f, 0.8f, 0.6f, 0.85f},
        {"WHISPER", "the lightest bow, far away", 0.22f, 0.15f, 0.5f, 0.3f, 0.75f, 0.85f, 0.6f, 0.4f, 0.3f, 0.15f, 0.2f},
        {"GLASS NIGHT", "long rings in a huge cold room", 0.4f, 0.35f, 0.4f, 0.2f, 0.9f, 0.66f, 1.0f, 0.7f, 0.25f, 0.12f, 0.3f}};
    return p[std::max(0, std::min(kNumPresets - 1, i))];
}
inline const char *presetName(int i) { return preset(i).name; }
inline void applyPreset(int i, float *v) {
    const Preset &p = preset(i);
    v[kBow] = p.bow; v[kPressure] = p.pressure; v[kWater] = p.water; v[kSlosh] = p.slosh;
    v[kSpace] = p.space; v[kVolume] = p.volume; v[kRing] = p.ring;
    v[kRim] = p.rim; v[kWobble] = p.wobble; v[kStrokes] = p.strokes; v[kGrit] = p.grit;
}
// which starting point the knobs match exactly, -1 none (the window marks that moon)
inline int matchingPreset(const float *v) {
    for (int i = 0; i < kNumPresets; i++) {
        float w[kNumParams]; std::memcpy(w, v, sizeof w); applyPreset(i, w);
        bool same = true; for (int k = 0; k < kNumParams; k++) if (std::fabs(w[k] - v[k]) > 0.002f) same = false;
        if (same) return i;
    }
    return -1;
}

inline double noteHz(double n) { return 440.0 * std::pow(2.0, (n - 69.0) / 12.0); }
// the rod a key plays: keys outside C3..C6 land on the rod of the same note an octave or more in
inline int rodOf(int note) {
    while (note < kLowNote) note += 12;
    while (note >= kLowNote + kRods) note -= 12;
    return note - kLowNote;
}
inline double rodAngle(int r) { return 2 * kPi * r / kRods; }           // round the rim, low to high, from the front

// ---------------------------------------------------------------- parts
struct Reso {                    // two-pole resonator, zeros at DC and Nyquist, gain 1 at its centre
    float b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void set(double hz, double r, double fs) {
        double w = 2 * kPi * std::min(hz, fs * 0.49) / fs;
        b0 = (float)(0.5 * (1 - r * r)); a1 = (float)(-2 * r * std::cos(w)); a2 = (float)(r * r);
    }
    inline float run(float x) { float y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    void clear() { x1 = x2 = y1 = y2 = 0; }
};

// One way a rod rings (a MODE): a resonator whose ring lasts T60 seconds and whose answer to a push at its own pitch
// is A times the push (how easily the rod moves there: the bow can only keep a mode going whose A is big enough).
// (A first try built these as delay loops through narrow bands; a narrow band is slow to answer, so the loops barely
// grew under the bow and barely died after it -- measured, 2026-11-21. A mode answers at once.)
struct Mode {
    float b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0; bool on = false;
    void set(double hz, double T60, double A, double fs) {
        double w = 2 * kPi * std::min(hz, fs * 0.45) / fs, r = std::exp(-6.9078 / (T60 * fs));
        b0 = (float)(0.5 * (1 - r * r) * A); a1 = (float)(-2 * r * std::cos(w)); a2 = (float)(r * r);
    }
    inline float run(float x) { float y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    void clear() { x1 = x2 = y1 = y2 = 0; }
};

// The bow's grip against the rod: strong while the two move together, slipping once they part.
inline float bowGrip(float dv, float slope) {
    float g = std::fabs(dv * slope) + 0.75f;
    g = 1.0f / (g * g * g * g);
    return std::min(0.98f, std::max(0.01f, g));
}

enum { kModes = 5 };             // fundamental, its twin 2 cents up, the clamped bar's 6.27x and 17.55x, the twin's 6.27x
static const float kRatio[kModes] = {1.0f, 1.0012f, 6.2669f, 17.5475f, 6.2745f};
static const float kExc[kModes] = {1.0f, 0.8f, 0.4f, 0.18f, 0.28f};     // where the bow sits on each mode's shape
static const float kOut[kModes] = {1.0f, 0.85f, 0.55f, 0.3f, 0.4f};     // how much of each the bowl and air hear

struct Voice {
    Mode mode[kModes];
    int note = -1, rod = 0; bool active = false, bowing = false, mouse = false, bitten = false;
    float vel = 0, bowV = 0, bowTarget = 0, press = 0.5f, level = 0, quiet = 0, age = 0, hissLp = 0, hissLp2 = 0, scr = 0;
    float stroke = 0.15f, strokeLen = 2.0f;           // where the hand is in this stroke of the bow (0..1), and how long it lasts
    float strokeJit = 1.0f;                          // this stroke's length against what STROKES says (0.8-1.2: never two alike)
    float turnG = 1.0f, turnT = 1.0f, swellG = 1.0f, swellT = 1.0f;                // the hand slowing to turn round: applied to the bow at once (8 ms), not
    int strokeDir = 1;                               // through the note's slow attack, so quick strokes still dip
    float fLp = 0, subPh = 0;                        // ANGLE: the darkened grab-and-slip buzz, and the octave-down catch's clock
    uint32_t noise = 1;
};

// each rod's own small flaw: how far its twin (the same mode, the other way round the rod) sits above it, in cents.
// Real rods come in close pairs that beat against each other (his waterphone samples: 1764/1799 Hz, 1893/1916 Hz).
inline float twinCents(int r) { uint32_t h = (uint32_t)(r + 7) * 2654435761u; h ^= h >> 13; return 4.0f + 9.0f * ((h >> 8) & 255) / 255.0f; }
// how far a rod that is RINGING ALONG strays from its key, 25-45 cents sharp or flat. A real waterphone's rods are not in
// tune with each other; ours, ringing along exactly in tune, sat on the bowed rod's overtones (the rod an octave up rang
// louder than the one being bowed, measured 2026-11-21). Strayed, they make the sour cluster round the note instead.
inline float strayRaw(int r) { uint32_t h = (uint32_t)(r + 101) * 2246822519u; h ^= h >> 15; float u = ((h >> 8) & 255) / 255.0f; return ((h >> 3) & 1 ? 1.0f : -1.0f) * (25.0f + 20.0f * u); }
// ...but never INTO the rod next door: strayed opposite ways two neighbours sat 15 cents apart (rods 27/28: 637 and 643 Hz)
// and beat 5 times a second on every key, a flutter no knob could slow ("the speed control thing does not work",
// 2026-11-21). Walking up the rods, a rod may sit at most 30 cents lower than the rod below it does (70+ cents apart), so a
// run of sharp rods drifts flat over a few rods instead of jumping (and they stay out of tune with each other).
inline float strayCents(int r) {
    static const std::array<float, kRods> t = [] {
        std::array<float, kRods> a{};
        for (int i = 0; i < kRods; i++) { a[i] = strayRaw(i); if (i > 0) a[i] = std::max(a[i], a[i - 1] - 30.0f); }
        return a;
    }();
    return t[r];
}

// ---- ANGLE: what the bow's tilt does to the sound (owner, 2026-11-22: "you should be able to angle the bow and depending
// on the angle makes different sounds like the squeal the foghorn and others", on the mod wheel). Five ways of bowing, at
// angle 0, 1/4, 1/2, 3/4 and 1, blended in between:
//   SING     the bow straight across: the sound it always had (every number below 1 or 0, so angle 0 is unchanged)
//   FOGHORN  flat and heavy: the bow's grab-and-slip buzz, darkened, and the rod's lowest modes; the bowl booms along
//   GROAN    heavier still and sticky: the slip catches every other cycle, an octave-down growl
//   GHOST    light, near the rod's tip: the hollow 6.27x overtone pair and breath, the note itself faint
//   SQUEAL   tilted hard along the rod: the 17.5x mode screams, the fundamental almost gone
struct BowTone { float exc[5], harm, dark, slope, speed, sub, breath, bowl, rosin, ringUp, gain, rim; };
enum { kTones = 5 };
inline const char *toneName(int i) { static const char *n[kTones] = {"SING", "FOGHORN", "GROAN", "GHOST", "SQUEAL"}; return n[i < 0 ? 0 : i >= kTones ? kTones - 1 : i]; }
inline BowTone bowTone(float a) {
    static const BowTone t[kTones] = {
        // To lock the bow onto a mode, push THERE (exc: its gain round the bow-and-rod loop goes as exc squared, and must beat
// the fundamental's 1.0), keep the grip (slope) near 1: a steeper grip put the bow so far past its peak that it held
// nothing and SQUEAL was hiss at -44 dBFS (measured 2026-11-22). ringUp: how much longer the upper modes ring. gain: each
// way of bowing as loud as SING on the bowed rod alone (they measured 5.5-10.4 dB under it). rim: how hard
// it shakes the rim (the other rods): a light high bow barely does, and the low rods drowned SQUEAL on key 60.
        //  exc (modes 1, twin, 6.27x, 17.5x, 6.27x twin)  harm  dark  slope speed  sub  breath bowl rosin ringUp gain  rim
        {{1.00f, 1.00f, 1.00f, 1.00f, 1.00f},            1.0f, 0.0f, 1.00f, 1.00f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},  // SING
        {{1.60f, 1.30f, 0.25f, 0.05f, 0.25f},            3.0f, 0.8f, 0.60f, 0.85f, 0.0f, 0.0f, 2.5f, 0.7f, 1.0f, 2.0f, 1.2f},  // FOGHORN
        {{1.30f, 1.10f, 0.50f, 0.20f, 0.50f},            2.0f, 0.6f, 0.80f, 0.90f, 0.7f, 0.0f, 1.8f, 1.2f, 1.0f, 2.3f, 1.2f},  // GROAN
        {{0.25f, 0.20f, 2.60f, 0.30f, 2.60f},            0.15f, 0.0f, 1.00f, 0.90f, 0.0f, 1.0f, 0.6f, 0.6f, 1.5f, 1.9f, 0.5f}, // GHOST
        {{0.30f, 0.25f, 0.50f, 6.00f, 0.50f},            0.3f, 0.0f, 1.00f, 1.10f, 0.0f, 0.2f, 0.4f, 1.0f, 2.0f, 3.3f, 0.35f}}; // SQUEAL
    a = std::max(0.0f, std::min(1.0f, a)) * (kTones - 1);
    const int i = std::min(kTones - 2, (int)a); const float f = a - i;
    const BowTone &x = t[i], &y = t[i + 1]; BowTone r;
    auto mix = [f](float p, float q) { return p + (q - p) * f; };
    for (int k = 0; k < 5; k++) r.exc[k] = mix(x.exc[k], y.exc[k]);
    r.harm = mix(x.harm, y.harm); r.dark = mix(x.dark, y.dark); r.slope = mix(x.slope, y.slope); r.speed = mix(x.speed, y.speed);
    r.sub = mix(x.sub, y.sub); r.breath = mix(x.breath, y.breath); r.bowl = mix(x.bowl, y.bowl); r.rosin = mix(x.rosin, y.rosin);
    r.ringUp = mix(x.ringUp, y.ringUp); r.gain = mix(x.gain, y.gain); r.rim = mix(x.rim, y.rim);
    return r;
}
// which of the five the bow is nearest at angle a
inline int toneAt(float a) { return (int)std::lround(std::max(0.0f, std::min(1.0f, a)) * (kTones - 1)); }

// ---------------------------------------------------------------- the instrument
class Instrument {
public:
    float p[kNumParams];
    // what the window reads (the audio thread writes them)
    float rodLevel[kRods] = {};
    int bowRod = -1;                   // the rod the bow is on now (-1 resting)
    float bowSpeed = 0, sloshX = 0, sloshY = 0;
    float bowHand = 0; bool bowHandOn = false;
    float forestSwell = 1.0f;      // where a held key's hand is along the bow (-1..1), for the window to draw
    uint64_t ceilingHits = 0;          // samples the ceiling had to bend (the checks keep this near zero)
    bool forestOn = true;              // the other rods ringing along (the checks switch it off to read the bowed rod alone)

    Instrument() { defaults(p); }
    ~Instrument() { rev.dropAll(); }

    void prepare(double rate, int maxFrames) {
        fs = rate; maxN = std::max(64, maxFrames);
        for (auto &v : vc) { v.active = false; }
        dryL.assign(maxN, 0); dryR.assign(maxN, 0); send.assign(maxN, 0); wetL.assign(maxN, 0); wetR.assign(maxN, 0); excite.assign(maxN, 0);
        rev.dropAll(); rev.setup(fs, maxN);
        boothfx::ReverbKnobs rk; rk.pre = 0.06; rk.size = 0.85; rk.diff = 1; rk.decay = 0.62; rk.damp = 0.55; rk.er = 0.25; rk.sep = 1;
        rev.set(rk, true); rev.take(boothfx::buildRoom(fs, rk).release());
        levAtk = 1.0f - (float)std::exp(-1.0 / (fs * 0.002)); levRel = 1.0f - (float)std::exp(-1.0 / (fs * 0.4));
        knobs(); clear();
    }
    void clear() {
        for (auto &v : vc) { for (auto &md : v.mode) md.clear(); v.active = false; v.bowing = false; v.level = 0; }
        for (auto &b : bowl) b.clear(); for (auto &rr : sym) for (auto &md : rr) md.clear(); symLive = 0; rippleAmt = 0; levEnv = 0;
        sx = sy = vx = vy = 0; rev.clear(); std::fill(rodLevel, rodLevel + kRods, 0.0f); bowRod = -1; forestSwell = 1.0f;
    }
    void knobs() {
        for (int i = 0; i < kNumParams; i++) p[i] = std::max(0.0f, std::min(1.0f, p[i]));
        ring = 1.5f * std::pow(9.0f, p[kRing]);                        // seconds a rod rings once the bow lifts: 1.5..13.5
    }

    // ---- keys
    void noteOn(int note, float velocity) {
        Voice *v = nullptr;
        for (auto &x : vc) if (x.active && x.note == note && !x.mouse) { v = &x; break; }   // the same rod: bow it again
        if (!v) v = grab();
        bool fresh = !(v->active && v->note == note);
        start(*v, note, velocity, false, fresh);
        kick(0.18f + 0.25f * velocity);
    }
    void noteOff(int note) { for (auto &v : vc) if (v.active && v.note == note && !v.mouse) v.bowing = false; }
    void wheel(double w) { bend = (float)std::max(-1.0, std::min(1.0, w)) * 2.0f; }            // +-2 semitones
    void modWheel(float m) { wheelAng = std::max(0.0f, std::min(1.0f, m)); }                 // tilts the bow (ANGLE); it used to tip the water
    float angleNow() const { return angNow; }                                                 // the bow's tilt now: the Angle setting or the wheel, whichever is further
    void allOff() { for (auto &v : vc) v.bowing = false; }
    // the window's bow: on a rod (0..36) drawn at a speed 0..1, or lifted (rod -1)
    void mouseBow(int rod, float speed) { mRod = rod; mSpeed = std::max(0.0f, std::min(1.0f, speed)); }

    void process(float *L, float *R, int n) {
        for (int off = 0; off < n; off += maxN) { int k = std::min(maxN, n - off); block(L + off, R + off, k); }
    }

private:
    Voice *grab() {
        for (auto &v : vc) if (!v.active) return &v;
        Voice *best = nullptr;                          // all busy: the quietest whose bow has lifted, else the oldest
        for (auto &v : vc) if (!v.bowing && (!best || v.level < best->level)) best = &v;
        if (best) return best;
        for (auto &v : vc) if (!best || v.age > best->age) best = &v;
        return best;
    }
    void start(Voice &v, int note, float vel, bool mouse, bool fresh) {
        if (fresh) for (auto &md : v.mode) md.clear();
        v.note = note; v.rod = rodOf(note); v.active = true; v.bowing = true; v.mouse = mouse; v.vel = vel; v.age = 0; v.quiet = 0;
        v.noise = 0x9E3779B9u ^ (uint32_t)(note * 2654435761u);
        if (fresh) { v.bowV = 0; v.stroke = 0.15f; v.strokeJit = strokeJitter(); v.turnG = v.turnT = v.swellG = v.swellT = 1.0f; v.strokeDir = 1; }
        tune(v, true);
        v.bitten = !fresh;
        if (fresh && !mouse) bite(v);
    }
    void bite(Voice &v) {                            // the bow catching the rod: start the two lowest modes ringing
        float b = 0.03f * (0.3f + v.vel);
        for (int k = 0; k < 2; k++) { Mode &md = v.mode[k]; float c2 = md.a1 * md.a1 / (4 * md.a2); md.y1 += b * (k ? 0.8f : 1.0f) * std::sqrt(std::max(0.0f, 1 - c2)); }
        v.bitten = true;
    }
    // the rod's pitch now: the key, the wheel, and where the water leans
    // how far the water bends rod r now, in cents. Two parts, both measured off a real waterphone (the Waters-Hubbert demo
    // bends 300-470 cents and wobbles 26-185 cents a second; his sample of a still one wanders 4-5 cents):
    //   the LEAN: where the water has run to, the rods on that side drop (and any lean drops them all a little);
    //   the RIPPLES: waves running round the rim, so each rod wobbles a few times a second, each a little after its neighbour.
    float rodCents(int r) const {
        if (p[kWater] <= 0) return 0;
        double a = rodAngle(r) + 2 * kPi * turnNow;
        float proj = (float)(sx * std::cos(a) + sy * std::sin(a));
        float slant = std::sqrt(sx * sx + sy * sy);
        float th = (float)rodAngle(r);
        float ripple = rippleAmt * (std::sin(rph1 + 2 * th) + 0.6f * std::sin(rph2 - 3 * th + 1.3f));
        return p[kWater] * (260.0f * proj - 140.0f * slant + ripple);
    }
    void tune(Voice &v, bool /*now*/) {
        float cents = rodCents(v.rod);
        double hz = noteHz(v.note + bend + cents / 100.0);
        double T60 = bowlT60(v);
        const double th = twinHz(v.rod) / hz;                 // the twins beat so many times a second (STROKES), not so many cents
        const double ratio[kModes] = {1.0, 1.0 + th, kRatio[2], kRatio[3], kRatio[2] + 2.0 * th};
        for (int k = 0; k < kModes; k++) {
            Mode &m = v.mode[k];
            double f = hz * ratio[k];
            m.on = f < fs * 0.42;
            if (!m.on) continue;
            double t = T60 / (1.0 + (k >= 2 ? 1.6 * (k == 3 ? 2 : 1) : 0)) * (k >= 2 ? toneRing : 1.0f);
            m.set(f, t, kAdmit, fs);
        }
    }
    double bowlT60(const Voice &v) const { return v.bowing ? std::max(ring, 3.0f) : ring; }
    // a hand drawing the bow one way and back: each stroke as long as PACE says (8 s down to 0.14 s), never two alike;
    // 0 when STROKES is all the way down (one endless bow)
    float strokeJitter() {
        uint32_t &s = seed; s = s * 1664525u + 1013904223u;
        return 0.8f + 0.4f * ((s >> 8) * (1.0f / 16777216.0f));
    }
    // STROKES is the PACE of a held key (he calls it the speed control): how fast the bow goes back and forth AND how fast
    // each rod's twin tones beat against each other. The beats were fixed in cents, so the high rods beat 3-7 times a second
    // on every key whatever the knob said (measured 2026-11-21: rod 30's 3.19/s and rod 29's 4.73/s were the pulse of a
    // held low note). Now a beat is so many per second: 0.05-0.2 all the way down, 0.1-0.4 as shipped, 0.25-0.9 at the top.
    // the stroke swell's own loss made back up: over a stroke it averages this much under the steady bow (power)
    static float swellMakeup() {
        static const float k = [] { double a = 0; const int N = 256; for (int i = 0; i < N; i++) { double e = (i + 0.5) / N * (0.5 / 0.3), g = std::exp(-SWELL_DB / 8.686 * std::exp(-e * e)); a += g * g; } return (float)(1.0 / std::sqrt(a / N)); }();
        return k;
    }
    float pace() const { return 0.35f + 1.3f * p[kStrokes]; }
    float twinHz(int r) const { return (0.12f + 0.4f * (twinCents(r) - 4.0f) / 9.0f) * pace(); }

    void kick(float amount) {                        // something jostled the bowl: the water starts to roll
        uint32_t &s = seed; s = s * 1664525u + 1013904223u;
        double ang = (s >> 8) * (2 * kPi / 16777216.0);
        float g = 6.0f * amount * (0.25f + 0.75f * p[kSlosh]);
        vx += g * (float)std::cos(ang); vy += g * (float)std::sin(ang);
    }
    void water(float dt) {
        // a damped spring: SLOSH quickens it and kicks it at random, the mod wheel leans it to the front
        float w = 2 * (float)kPi * (0.45f + 1.1f * p[kSlosh]);
        float damp = 0.55f - 0.35f * p[kSlosh];
        float ax = -w * w * sx - 2 * damp * w * vx;
        float ay = -w * w * (sy - 0.8f * tilt) - 2 * damp * w * vy;
        vx += ax * dt; vy += ay * dt; sx += vx * dt; sy += vy * dt;
        float m = std::sqrt(sx * sx + sy * sy); if (m > 1.2f) { sx *= 1.2f / m; sy *= 1.2f / m; }
        // the ripples: always a little while there is water and any slosh, more while the water is moving
        float speed = std::sqrt(vx * vx + vy * vy);
        float want = 2.0f * p[kWobble] * 85.0f * std::sqrt(p[kSlosh]) * (0.35f + 0.65f * std::min(1.0f, speed * 0.8f));
        rippleAmt += (want - rippleAmt) * std::min(1.0f, dt * 3.0f);
        // how fast the ripples run is the PACE knob (kStrokes), how deep they go is WOBBLE. Fixed at 2-5 a second they were
        // the quick pulse of every held key that turning the pace down could not slow (2026-11-21)
        const float wr = 0.15f + 0.95f * p[kStrokes];
        rph1 += 2 * (float)kPi * (2.1f + 2.4f * p[kSlosh]) * wr * dt; if (rph1 > 2 * kPi) rph1 -= 2 * (float)kPi;
        rph2 += 2 * (float)kPi * (3.3f + 3.1f * p[kSlosh]) * wr * dt; if (rph2 > 2 * kPi) rph2 -= 2 * (float)kPi;
        uint32_t &s = seed; s = s * 1664525u + 1013904223u;
        if ((s >> 8) * (1.0f / 16777216.0f) < dt * (0.15f + 2.2f * p[kSlosh] * p[kSlosh])) kick(0.35f + 0.6f * p[kSlosh]);
    }

    void block(float *outL, float *outR, int n) {
        // which way the harp faces: spinning it sloshes the water too
        float tdiff = p[kTurn] - turnNow; if (tdiff > 0.5f) tdiff -= 1; if (tdiff < -0.5f) tdiff += 1;
        float step = std::max(-0.02f, std::min(0.02f, tdiff));
        turnNow += step; if (turnNow < 0) turnNow += 1; if (turnNow >= 1) turnNow -= 1;
        if (std::fabs(step) > 0.0005f) { vx += -step * 14.0f * (float)std::sin(2 * kPi * turnNow); vy += step * 14.0f * (float)std::cos(2 * kPi * turnNow); }
        for (int r = 0; r < kRods; r++) {                  // where each rod stands, for the rods ringing along
            float pan = 0.82f * (float)std::sin(rodAngle(r) + 2 * kPi * turnNow);
            symGL[r] = std::sqrt(0.5f * (1 - pan)); symGR[r] = std::sqrt(0.5f * (1 + pan));
        }

        // the window's bow
        if (mRod != mRodNow) {
            for (auto &v : vc) if (v.active && v.mouse) v.bowing = false;
            mRodNow = mRod;
            if (mRodNow >= 0 && mRodNow < kRods) { Voice *v = grab(); start(*v, kLowNote + mRodNow, 0.7f, true, true); kick(0.25f); }
        }
        const float bowK = 0.35f + 1.3f * p[kBow];
        for (auto &v : vc) {
            if (!v.active) continue;
            float pr = std::max(0.0f, std::min(1.0f, p[kPressure] + (v.mouse ? 0.0f : (v.vel - 0.6f) * 0.6f)));
            v.press = pr;
            if (v.mouse) { v.bowTarget = v.bowing ? (mSpeed > 0.02f ? (0.03f + 0.13f * mSpeed) * bowK : 0.0f) : 0.0f; if (v.bowTarget > 0 && !v.bitten) bite(v); }
            else v.bowTarget = v.bowing ? (0.03f + 0.1f * v.vel) * bowK : 0.0f;
        }

        std::fill(dryL.begin(), dryL.begin() + n, 0.0f); std::fill(dryR.begin(), dryR.begin() + n, 0.0f);
        float lvl[kRods] = {}; int lastBow = -1; float lastAge = 1e9f;
        const float attack = 1.0f - std::exp(-1.0f / (float)(fs * (0.06 + 0.5 * (1 - p[kBow]) * (1 - p[kBow])))),
                    lift = 1.0f - std::exp(-1.0f / (float)(fs * 0.03)), turnRate = 1.0f - std::exp(-1.0f / (float)(fs * 0.008));
        const float body = 0.12f + 0.3f * p[kWater];
        float *mono = send.data(), *ex = excite.data();
        std::fill(mono, mono + n, 0.0f); std::fill(ex, ex + n, 0.0f);
        const float harmG = 0.3f + 1.0f * p[kPressure];
        // GRIT to the 4th: the middle (the sound as he first liked it) adds only a breath of scrape; the top is rough
        const float g2 = p[kGrit] * p[kGrit], scrapeG = 0.12f * g2 * g2 * (0.5f + p[kPressure]);

        for (int i0 = 0; i0 < n; i0 += kTick) {
            const int m = std::min((int)kTick, n - i0);
            water((float)m / (float)fs);
            setBowl();
            angNow += (std::max(p[kAngle], wheelAng) - angNow) * (1.0f - std::exp(-(float)m / (float)(fs * 0.04)));   // 40 ms: no clicks
            const BowTone tn = bowTone(angNow); toneBowl = tn.bowl; toneRing = tn.ringUp;
            float swSum = 0; int swN = 0;                // the held keys' stroke swells, for the rods ringing along
            for (auto &v : vc) if (v.active) tune(v, false);
            for (auto &v : vc) {
                if (!v.active) continue;
                // the hand's strokes: the bow slows to turn round at each end, so a held note swells and sinks
                // (his waterphone sample swings 11-14 dB while bowed; a steady bow swung 3)
                float target = v.bowTarget;
                v.turnT = 1.0f; v.swellT = 1.0f;
                if (!v.mouse && v.bowing && p[kStrokes] > 0.005f) {         // STROKES all the way down: one endless steady bow
                    // the length follows the knob NOW, mid-stroke (it used to keep the old length till the stroke ended:
                    // up to 14 s of a held key not answering the knob)
                    v.strokeLen = strokeSeconds(p[kStrokes]) * v.strokeJit;
                    v.stroke += (float)m / (float)fs / v.strokeLen;
                    if (v.stroke >= 1) { v.stroke -= 1; v.strokeJit = strokeJitter(); v.strokeDir = -v.strokeDir; }
                    // a quick turn at each end: a seventh of a second on a long stroke, a third of the stroke on a quick one
                    { const float edge = std::min(v.stroke, 1 - v.stroke) * v.strokeLen, d = edge / std::min(0.13f, 0.3f * v.strokeLen); const float fl = 0.06f + 0.6f * std::max(0.0f, std::min(1.0f, (1.0f - v.strokeLen) / 0.86f)); v.turnT = fl + (1 - fl) * (1 - std::exp(-d * d));
                      // and each stroke is a swell: in from the turn, out to the next, SWELL_DB deep at any pace (the rod rang
                      // straight through the turns, so the strokes could not be heard: 1 dB at a quick pace, 2026-11-22)
                      const float e = edge / (0.3f * v.strokeLen); v.swellT = swellMakeup() * (float)std::exp(-SWELL_DB / 8.686 * std::exp(-e * e)); }
                }
                target *= tn.speed;
                const float exM[kModes] = {kExc[0] * tn.exc[0], kExc[1] * tn.exc[1], kExc[2] * tn.exc[2], kExc[3] * tn.exc[3], kExc[4] * tn.exc[4]};
                const double vHz = noteHz(v.note + bend);
                const float cLp = 1.0f - std::exp(-2.0f * (float)kPi * 6.0f * (float)vHz / (float)fs), subStep = (float)(vHz / (2.0 * fs));
                double a = rodAngle(v.rod) + 2 * kPi * turnNow;
                float pan = 0.82f * (float)std::sin(a), gl = std::sqrt(0.5f * (1 - pan)), gr = std::sqrt(0.5f * (1 + pan));
                float damp = 1.0f - 0.22f * p[kWater] * std::min(1.0f, std::sqrt(sx * sx + sy * sy));
                const float slope = (16.0f - 10.0f * v.press) * tn.slope,   // the grip peaks at a slip of 0.25/slope: every bow from 0.016 up catches
                            grit = (0.04f + 0.5f * v.press * v.press) * 2.0f * p[kGrit] * tn.rosin;   // GRIT: the rosin's roughness
                const float upper = 0.45f + 1.0f * v.press, hiss = 1.4f * v.press * v.press * v.press * 2.0f * p[kGrit];           // a harder bow catches the rod's upper modes (rasp, then squeal)
                float lvlAcc = 0;
                for (int i = 0; i < m; i++) {
                    v.bowV += (target - v.bowV) * (target > v.bowV ? attack : lift);
                    float rel = 0; for (int k = 0; k < kModes; k++) if (v.mode[k].on) rel += exM[k] * v.mode[k].y1;
                    float input = 0, scrape = 0, air = 0;
                    v.turnG += (v.turnT - v.turnG) * turnRate; v.swellG += (v.swellT - v.swellG) * turnRate;
                    const float bv = v.bowV * v.turnG;
                    if (bv > 1e-5f) {
                        v.noise = v.noise * 1664525u + 1013904223u;
                        const float rnd = (v.noise >> 9) * (2.0f / 8388608.0f) - 1.0f;
                        float rosin = rnd * grit;
                        float catchG = 1.0f;                                         // GROAN: the bow catches harder every other cycle
                        if (tn.sub > 0) { v.subPh += subStep; if (v.subPh >= 1) v.subPh -= 1; catchG = 1.0f + 0.6f * tn.sub * (v.subPh < 0.5f ? 1.0f : -1.0f); }
                        float dv = bv * (1 + rosin) * catchG - rel;
                        input = dv * bowGrip(dv, slope) * 0.25f;
                        // GRIT: the hair scraping the rod, a hiss as loud as the bow is fast (none at GRIT 0)
                        v.scr += (rnd - v.scr) * 0.25f;
                        scrape = (rnd - v.scr) * bv * scrapeG;
                        air = (rnd - v.scr) * bv * 0.6f * tn.breath;          // GHOST: breath along the hair
                    }
                    float out = 0;
                    for (int k = 0; k < kModes; k++) { Mode &md = v.mode[k]; if (md.on) out += kOut[k] * md.run(input * exM[k] * (k >= 2 ? upper : 1.0f)); }
                    v.hissLp += (input - v.hissLp) * 0.08f;                    // the bow's own scratch, heard more the harder it presses
                    out += (input - v.hissLp) * hiss;
                    // the bow's stick-slip force itself shakes the rim: every whole-number overtone of the note, through the bowl
                    v.hissLp2 += (input - v.hissLp2) * 0.004f;
                    float force = input - v.hissLp2;
                    v.fLp += (force - v.fLp) * cLp;
                    force += tn.dark * (v.fLp - force);                         // FOGHORN/GROAN: the buzz darkened to a horn
                    if (tn.sub > 0) force *= 1.0f + 0.9f * tn.sub * (v.subPh < 0.5f ? 1.0f : -1.0f);
                    out += force * harmG * tn.harm + scrape + air;
                    ex[i0 + i] += (force + 0.3f * scrape) * tn.rim;
                    out *= 2.0f * damp * tn.gain * v.swellG;
                    dryL[i0 + i] += out * gl; dryR[i0 + i] += out * gr; mono[i0 + i] += out;
                    lvlAcc += std::fabs(out);
                }
                if (v.turnT < 1.0f || v.swellT < 1.0f || (!v.mouse && v.bowing && p[kStrokes] > 0.005f)) { swSum += v.swellG; swN++; }
                float lv = lvlAcc / m; v.level = v.level * 0.9f + lv * 0.1f; v.age += m;
                if (!std::isfinite(v.level)) { for (auto &md : v.mode) md.clear(); v.active = false; v.level = 0; continue; }
                lvl[v.rod] = std::max(lvl[v.rod], v.level);
                if (v.bowing && v.bowV > 0.004f && v.age < lastAge) { lastAge = v.age; lastBow = v.rod; }
                if (!v.bowing && v.level < 2e-5f) { if ((v.quiet += m) > fs * 0.1) { v.active = false; for (auto &md : v.mode) md.clear(); } }
                else v.quiet = 0;
            }
            // every other rod rings along: they all stand in the same rim, so the bow's scrape reaches each one and it
            // answers at its own pitch, bent by the water where it stands. This is the forest of lines a real waterphone
            // shows (his sample: ten peaks within 24 dB of the loudest; ours had one).
            // the rods ringing along are ~11 dB louder than the bowed rod itself (2026-11-22), so a stroke's swell that
            // reached only the bowed rod was buried: the whole harp eases as the hand slows to turn
            forestSwell += ((swN ? swSum / swN : 1.0f) - forestSwell) * (1.0f - std::exp(-(float)m / (float)(fs * 0.02)));
            float exE = 0; for (int i = 0; i < m; i++) exE += std::fabs(ex[i0 + i]);
            if (forestOn && (exE > 1e-7f || symLive > 0)) {
                symLive = exE > 1e-7f ? (int)(fs * 6) : symLive - m;
                bool own[kRods] = {}; for (auto &v : vc) if (v.active) own[v.rod] = true;   // a rod being bowed does not also ring along with itself
                const double T = std::min(5.0, std::max(1.2, (double)ring * 0.6));
                for (int r = 0; r < kRods; r++) {
                    double hz = noteHz(kLowNote + r + bend + (rodCents(r) + strayCents(r)) / 100.0);
                    const float tw = twinCents(r);
                    const double ratio[kSym] = {1.0, 1.0 + twinHz(r) / hz, kRatio[2] * std::pow(2.0, 0.8 * tw / 1200.0)};
                    for (int k = 0; k < kSym; k++) { double f = hz * ratio[k]; symOn[r][k] = f < fs * 0.42; if (symOn[r][k]) sym[r][k].set(f, k == 2 ? T * 0.5 : T, kSymA, fs); }
                }
                for (int i = 0; i < m; i++) {
                    const float x = ex[i0 + i] * symDrive * 2.0f * p[kRim];   // RIM: how hard the rim drives the other rods
                    float l = 0, rr = 0;
                    for (int r = 0; r < kRods; r++) {
                        float o = 0;
                        const float xr = own[r] ? 0.0f : x;
                        for (int k = 0; k < kSym; k++) if (symOn[r][k]) o += sym[r][k].run(xr) * kSymOut[k];
                        l += o * symGL[r]; rr += o * symGR[r];
                    }
                    l *= forestSwell; rr *= forestSwell;
                    dryL[i0 + i] += l; dryR[i0 + i] += rr; mono[i0 + i] += 0.5f * (l + rr);
                }
            }
        }
        // the bowl rings with whatever the rods play
        for (int i = 0; i < n; i++) {
            float x = mono[i] * 0.03f, b = 0;
            for (int k = 0; k < kBowl; k++) b += bowl[k].run(x) * kBowlAmp[k];
            b *= body * 6.0f * toneBowl;
            dryL[i] += b; dryR[i] += b;
            mono[i] = 0.5f * (dryL[i] + dryR[i]);
        }
        // the room
        const float wet = p[kSpace] * p[kSpace] * 1.6f, gain = 0.68f * p[kVolume] * p[kVolume] * 1.6f;
        for (int i = 0; i < n; i++) mono[i] *= wet;
        rev.process(mono, wetL.data(), wetR.data(), n);
        delete rev.takeRetired();
        const float dry = 1.0f - 0.45f * p[kSpace];
        for (int i = 0; i < n; i++) {
            float l = (dryL[i] * dry + wetL[i]) * gain, r = (dryR[i] * dry + wetR[i]) * gain;
            // a leveller ahead of the ceiling: a held chord now rings the whole rim, so six rods at once would sit on the
            // ceiling; it holds the peaks near 0.5 and leaves one bowed rod alone
            float pk = std::max(std::fabs(l), std::fabs(r));
            levEnv += (pk - levEnv) * (pk > levEnv ? levAtk : levRel);
            float g = levEnv > 0.5f ? 0.5f / levEnv : 1.0f; l *= g; r *= g;
            if (std::fabs(l) > 0.7f || std::fabs(r) > 0.7f) ceilingHits++;
            outL[i] = soft(l); outR[i] = soft(r);
        }
        for (int r = 0; r < kRods; r++) rodLevel[r] = lvl[r];
        bowRod = lastBow; sloshX = sx; sloshY = sy;
        bowSpeed = 0; bowHandOn = false;
        for (auto &v : vc) if (v.active && v.rod == lastBow && v.bowing) {
            bowSpeed = std::max(bowSpeed, v.bowV / (0.17f * bowK));
            if (!v.mouse && p[kStrokes] > 0.005f) { bowHandOn = true; bowHand = v.strokeDir * (2 * v.stroke - 1); }
        }
    }
    static inline float soft(float x) {               // a ceiling, not a sound: nothing above 1, untouched below 0.7
        float a = std::fabs(x); if (a < 0.7f) return x;
        float y = 0.7f + 0.3f * std::tanh((a - 0.7f) / 0.3f); return x < 0 ? -y : y;
    }
    void setBowl() {
        float base = 112.0f * (1.0f - 0.14f * p[kWater]) * (1.0f + 0.012f * p[kWater] * sx);
        for (int k = 0; k < kBowl; k++) {
            double r = std::exp(-6.9078 / (kBowlT60[k] * fs));
            bowl[k].set(base * kBowlRatio[k], r, fs);
        }
    }

    enum { kTick = 16, kBowl = 6, kSym = 3 };
    static constexpr float kBowlRatio[kBowl] = {1.0f, 2.71f, 5.13f, 8.33f, 12.3f, 17.0f};
    static constexpr float kBowlT60[kBowl] = {3.0f, 2.6f, 2.2f, 1.8f, 1.4f, 1.0f};
    static constexpr double kAdmit = 150.0;          // how easily a rod moves at its own pitch (see Mode)
    static constexpr float kBowlAmp[kBowl] = {0.5f, 1.0f, 0.8f, 0.6f, 0.4f, 0.25f};

    double fs = 48000; int maxN = 512;
    Voice vc[kVoices];
    Reso bowl[kBowl];
    float ring = 4, bend = 0, tilt = 0, turnNow = 0, wheelAng = 0, angNow = 0;
    float sx = 0, sy = 0, vx = 0, vy = 0; uint32_t seed = 12345;
    float rippleAmt = 0, rph1 = 0, rph2 = 1.7f, levEnv = 0, levAtk = 0.01f, levRel = 0.0001f;
    Mode sym[kRods][kSym]; bool symOn[kRods][kSym] = {}; int symLive = 0; float symGL[kRods] = {}, symGR[kRods] = {};
    static constexpr double kSymA = 3500.0;            // how easily the rods that are not bowed answer the rim (see Mode)
    static constexpr float symDrive = 0.5f;
    static constexpr float kSymOut[kSym] = {1.0f, 0.8f, 0.5f};   // a rod ringing along: its note, its twin, its 6.27x overtone
    int mRod = -1, mRodNow = -1; float mSpeed = 0;
    float toneBowl = 1, toneRing = 1;
    std::vector<float> dryL, dryR, send, wetL, wetR, excite;
    boothfx::Reverb rev;
};

} // namespace fwh
