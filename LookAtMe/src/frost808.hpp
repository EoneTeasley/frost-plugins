// FROST 808: the 808 of LOOK AT ME, and of every Frost plugin that needs one (the trap drum plugin, the main synth).
// Header-only C++17, no plugin SDK. One file so there is one 808 in the suite, not copies.
//
// HOW TO USE IT
//     #include "frost808.hpp"
//     f808::Engine e;  e.prepare(48000);
//     f808::presetValues(3, e.p);            // or set e.p[f808::kDrive] = 0.6f ... (values in the units of kParams)
//     e.noteOn(36, 1.0f);  e.noteOff(36);    // MIDI note, velocity 0..1
//     float x = e.next();                    // one mono sample; or e.render(buf, n) to ADD a block into buf
//     e.setBend(semitones);                  // pitch wheel, already scaled by the host's range
// Changing a value in e.p takes effect at the next sample; no allocation happens after prepare().
//
// HOW ONE 808 NOTE IS MADE (his picks, 2026-11-20: "all 3 should be diff variations"; slides "different variations")
//   PITCH  the note, plus a DROP that starts DROP semitones high and falls away over DROP TIME, plus the slide
//   BODY   REAL: a sine.  LAYERED: the sine plus a TOP LAYER (CHIP pulse, GROWL saws or GRIT, an octave up).
//          CHIP: Frost Chip's 32-step triangle, its pitch and volume moving in steps as CRUNCH rises
//          KICK: Frost Trap's kick on the key you press (his ask, 2026-11-20: "the kick from the trap plugin is a good 808"):
//          the drop falls in Hz, not semitones (so the pitch keeps settling longer), its click is a burst of bright noise
//          and its drive is always fully on. DROP = how far above the note it starts, CLICK = the noise burst.
//   CLICK  a 1-6 ms knock at the front (a falling tone plus a little noise)
//   DRIVE  SOFT (tanh), HARD (clip), FOLD (wave folding) or WARM (tanh pushed off centre, so the even harmonics come
//          too: DRIVE 0.12 gives the 2nd harmonic -26 dB and the 3rd -30 dB, as measured on Look At Me!'s 808) or
//          HARD WARM (a hard clip pushed off centre: the clipped 808 of Yeern 101, whose odd harmonics have a clip's
//          pattern, 3rd -17 dB, 5th nearly gone, 7th -35 dB, with a faint 2nd at -32 dB; DRIVE 0.22 gives those);
//          GROWL wobbles drive, tone and a detuned twin
//   TONE   a 12 dB low-pass, then VOLUME
//   SLIDE  OVERLAP: one 808; a key pressed while another is held bends to it (no new hit), a gap plays a new hit.
//          ALWAYS: one 808; every note bends from the last pitch, a gap also re-hits.  CHORDS: 8 separate 808s, no bend.
// The whole voice runs at 4x the output rate and is filtered down (a Kaiser FIR, the way Frost Chip does it), so
// heavy drive on a high note does not fold whistles back into the sound.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include "../../FrostSuite/kit/fir.hpp"   // frost::kaiserLowpassFIR, the decimator FIR (SUITE.md rule 1)

namespace f808 {

static const double kPi = 3.14159265358979323846;
static const int kVoices = 8;
static const double kWarmBias = 0.35;   // WARM's offset, fitted to Look At Me!'s 808 (tools/harmonics.py)
static const double kClipBias = 0.075;   // HARD WARM's offset, fitted to Yeern 101's 808 (tools/yeern_fit.cpp)

// ---- the controls. New ones go at the END (saved projects keep their numbers). ----
enum Param {
    kMode = 0,      // 0 REAL, 1 LAYERED, 2 CHIP, 3 KICK (Frost Trap's kick, played on the key)
    kSlideMode,     // 0 OVERLAP, 1 ALWAYS, 2 CHORDS
    kTune,          // semitones
    kDrop,          // semitones the hit starts above the note
    kDropTime,      // ms (time constant of the fall)
    kLength,        // s, the tail's fall to -60 dB while the key is held (up to 100 s: Look At Me!'s 808 barely falls at all)
    kRelease,       // ms, the fall to -60 dB after the key lets go
    kAttack,        // ms
    kClick,         // 0..1
    kDrive,         // 0..1
    kDriveShape,    // 0 SOFT, 1 HARD, 2 FOLD, 3 WARM (lopsided: adds the even harmonics a tube or a blown speaker gives),
                    // 4 HARD WARM (a hard clip pushed off centre; added 2026-11-25, new choices go at the end)
    kTone,          // Hz, low-pass
    kLayer,         // 0..1 top layer (LAYERED)
    kLayerWave,     // 0 CHIP, 1 GROWL, 2 GRIT
    kGrowl,         // 0..1
    kGrowlRate,     // Hz
    kSlideTime,     // ms
    kBendRange,     // semitones the pitch wheel reaches
    kCrunch,        // 0..1 (CHIP): pitch and volume in steps
    kVelocity,      // 0..1 how much key velocity changes loudness
    kVolume,        // dB
    kNumParams
};
enum { pkKnob = 0, pkChoice };
struct ParamSpec { const char *name; float min, max, def; int kind; const char *unit; const char *choices[5]; };
static const ParamSpec kParams[kNumParams] = {
    {"How it is made", 0, 3, 0, pkChoice, "", {"REAL", "LAYERED", "CHIP", "KICK"}},
    {"Slide", 0, 2, 0, pkChoice, "", {"OVERLAP", "ALWAYS", "CHORDS"}},
    {"Tune", -24, 24, 0, pkKnob, "st", {}},
    {"Drop", 0, 48, 14, pkKnob, "st", {}},
    {"Drop time", 2, 400, 40, pkKnob, "ms", {}},
    {"Length", 0.05f, 100, 2.5f, pkKnob, "s", {}},
    {"Release", 5, 2000, 60, pkKnob, "ms", {}},
    {"Attack", 0, 50, 0.5f, pkKnob, "ms", {}},
    {"Click", 0, 1, 0.3f, pkKnob, "", {}},
    {"Drive", 0, 1, 0.2f, pkKnob, "", {}},
    {"Drive shape", 0, 4, 0, pkChoice, "", {"SOFT", "HARD", "FOLD", "WARM", "HARD WARM"}},
    {"Tone", 60, 18000, 6000, pkKnob, "Hz", {}},
    {"Layer", 0, 1, 0, pkKnob, "", {}},
    {"Layer wave", 0, 2, 0, pkChoice, "", {"CHIP", "GROWL", "GRIT"}},
    {"Growl", 0, 1, 0, pkKnob, "", {}},
    {"Growl rate", 0.1f, 16, 3, pkKnob, "Hz", {}},
    {"Slide time", 5, 1000, 90, pkKnob, "ms", {}},
    {"Bend range", 1, 24, 12, pkKnob, "st", {}},
    {"Crunch", 0, 1, 0.6f, pkKnob, "", {}},
    {"Velocity", 0, 1, 0.5f, pkKnob, "", {}},
    {"Volume", -36, 6, -3, pkKnob, "dB", {}},
};
static inline void defaults(float out[kNumParams]) { for (int i = 0; i < kNumParams; i++) out[i] = kParams[i].def; }

// ---- the library (his picks: long boomy, short punchy, distorted, growl / reese / sub-only; each in the 3 ways) ----
enum Group { gLong = 0, gShort, gDistorted, gGrowlSub, gKicks, kNumGroups };
static const char *const kGroupNames[kNumGroups] = {"LONG", "SHORT", "DISTORTED", "GROWL / SUB", "KICKS"};
struct Set { int id; float v; };
// New sounds go at the END: Frost Trap saves its 808 sound as a position in this list (au/trap_params.h tp808Sound).
struct Preset { const char *name; int group; Set s[14]; };
#define F808_END {-1, 0}
static const Preset kPresets[] = {
    // LONG: deep ringing tails that hold the bass line
    {"LONG NIGHT",   gLong, {{kLength, 4.5f}, {kDrop, 12}, {kDropTime, 45}, {kDrive, 0.25f}, {kClick, 0.25f}, {kTone, 5000}, F808_END}},
    {"SLOW MOTION",  gLong, {{kLength, 7.0f}, {kDrop, 7}, {kDropTime, 90}, {kDrive, 0.15f}, {kClick, 0.1f}, {kTone, 3000}, {kSlideTime, 160}, F808_END}},
    {"DEEP END",     gLong, {{kLength, 5.5f}, {kTune, -2}, {kDrop, 18}, {kDropTime, 30}, {kDrive, 0.35f}, {kClick, 0.35f}, {kTone, 4200}, F808_END}},
    {"MOON BOUNCE",  gLong, {{kMode, 1}, {kLayerWave, 0}, {kLayer, 0.35f}, {kLength, 4.0f}, {kDrop, 12}, {kDropTime, 35}, {kDrive, 0.2f}, {kTone, 7000}, F808_END}},
    {"OLD CONSOLE LONG", gLong, {{kMode, 2}, {kCrunch, 0.5f}, {kLength, 4.0f}, {kDrop, 12}, {kDropTime, 50}, {kDrive, 0.1f}, {kTone, 4500}, F808_END}},
    {"SLIDE CITY",   gLong, {{kSlideMode, 1}, {kSlideTime, 140}, {kLength, 5.0f}, {kDrop, 10}, {kDropTime, 40}, {kDrive, 0.3f}, {kTone, 4800}, F808_END}},
    // SHORT: tight hits with a hard click, for bouncy patterns and drill
    {"KNOCK",        gShort, {{kLength, 0.55f}, {kRelease, 40}, {kDrop, 24}, {kDropTime, 18}, {kClick, 0.8f}, {kDrive, 0.45f}, {kTone, 9000}, F808_END}},
    {"BOUNCE",       gShort, {{kLength, 0.9f}, {kDrop, 16}, {kDropTime, 25}, {kClick, 0.55f}, {kDrive, 0.35f}, {kTone, 7000}, F808_END}},
    {"TIGHT",        gShort, {{kLength, 0.35f}, {kRelease, 25}, {kDrop, 30}, {kDropTime, 12}, {kClick, 1.0f}, {kDrive, 0.5f}, {kDriveShape, 1}, {kTone, 10000}, F808_END}},
    {"SLIDING DRILL", gShort, {{kSlideMode, 0}, {kSlideTime, 60}, {kLength, 1.4f}, {kDrop, 20}, {kDropTime, 20}, {kClick, 0.6f}, {kDrive, 0.55f}, {kTone, 8000}, F808_END}},
    {"PLUCKED",      gShort, {{kMode, 1}, {kLayerWave, 2}, {kLayer, 0.4f}, {kLength, 0.6f}, {kDrop, 20}, {kDropTime, 15}, {kClick, 0.7f}, {kDrive, 0.3f}, {kVolume, -4}, F808_END}},
    {"CHIP KNOCK",   gShort, {{kMode, 2}, {kCrunch, 1.0f}, {kLength, 0.5f}, {kDrop, 24}, {kDropTime, 25}, {kClick, 0.6f}, {kTone, 9000}, F808_END}},
    // DISTORTED: clipped, gritty, loud on small speakers
    {"CLIP CITY",    gDistorted, {{kLength, 3.0f}, {kDrop, 14}, {kDropTime, 35}, {kDrive, 0.75f}, {kDriveShape, 1}, {kClick, 0.4f}, {kTone, 7000}, {kVolume, -6}, F808_END}},
    {"GRAVEL",       gDistorted, {{kLength, 2.5f}, {kDrop, 12}, {kDropTime, 40}, {kDrive, 0.85f}, {kDriveShape, 0}, {kClick, 0.3f}, {kTone, 5000}, {kVolume, -6}, F808_END}},
    {"BLOWN",        gDistorted, {{kLength, 2.0f}, {kDrop, 19}, {kDropTime, 30}, {kDrive, 1.0f}, {kDriveShape, 2}, {kClick, 0.5f}, {kTone, 6500}, {kVolume, -7}, F808_END}},
    {"LOUD CAR",     gDistorted, {{kMode, 1}, {kLayerWave, 2}, {kLayer, 0.6f}, {kLength, 3.0f}, {kDrop, 12}, {kDropTime, 35}, {kDrive, 0.7f}, {kTone, 8000}, {kVolume, -7}, F808_END}},
    {"BROKEN CHIP",  gDistorted, {{kMode, 2}, {kCrunch, 0.8f}, {kLength, 2.5f}, {kDrop, 12}, {kDropTime, 40}, {kDrive, 0.8f}, {kDriveShape, 1}, {kTone, 7000}, {kVolume, -7}, F808_END}},
    {"RAGE",         gDistorted, {{kSlideMode, 1}, {kSlideTime, 70}, {kLength, 2.2f}, {kDrop, 24}, {kDropTime, 22}, {kDrive, 0.95f}, {kDriveShape, 1}, {kClick, 0.6f}, {kTone, 9000}, {kVolume, -8}, F808_END}},
    // GROWL / REESE / SUB-ONLY
    {"GROWLER",      gGrowlSub, {{kMode, 1}, {kLayerWave, 1}, {kLayer, 0.45f}, {kGrowl, 0.6f}, {kGrowlRate, 3}, {kLength, 4.0f}, {kDrop, 10}, {kDrive, 0.45f}, {kTone, 3500}, {kVolume, -8}, F808_END}},
    {"REESE",        gGrowlSub, {{kMode, 1}, {kLayerWave, 1}, {kLayer, 0.6f}, {kGrowl, 0.8f}, {kGrowlRate, 0.7f}, {kLength, 6.0f}, {kDrop, 5}, {kDrive, 0.35f}, {kTone, 2500}, {kVolume, -8}, F808_END}},
    {"WOBBLE",       gGrowlSub, {{kGrowl, 1.0f}, {kGrowlRate, 6}, {kLength, 3.5f}, {kDrop, 12}, {kDrive, 0.6f}, {kTone, 3000}, F808_END}},
    {"UNDERWATER",   gGrowlSub, {{kLength, 4.0f}, {kDrop, 8}, {kDropTime, 60}, {kDrive, 0.1f}, {kClick, 0}, {kTone, 400}, {kGrowl, 0.3f}, {kGrowlRate, 0.5f}, F808_END}},
    {"SUB ONLY",     gGrowlSub, {{kLength, 5.0f}, {kDrop, 0}, {kClick, 0}, {kDrive, 0}, {kTone, 250}, {kAttack, 3}, F808_END}},
    {"CHIP GROWL",   gGrowlSub, {{kMode, 2}, {kCrunch, 0.7f}, {kGrowl, 0.7f}, {kGrowlRate, 4}, {kLength, 3.0f}, {kDrop, 10}, {kDrive, 0.4f}, {kTone, 4000}, F808_END}},
    // LOOK AT ME: the 808 of the song he named the plugin after, measured off its bass stem (2026-11-20, tools/harmonics.py,
    // onset_shape.py, bass_notes.py): a held sine that barely falls (0.4 dB a second), starts 9 st high, falling over
    // 20 ms, swells in over ~70 ms, a lopsided drive (2nd harmonic -26 dB, 3rd -30 dB), cut short when the key lets go.
    {"LOOK AT ME",   gLong, {{kLength, 100}, {kDrop, 9}, {kDropTime, 20}, {kAttack, 70}, {kRelease, 15}, {kClick, 0}, {kDrive, 0.12f}, {kDriveShape, 3}, {kTone, 2000}, {kVolume, 0}, F808_END}},
    // KICKS: Frost Trap's four kicks (~/RiderProjects/FrostTrap/src/trap_kit.hpp, kKick) played on the key, in KICK mode.
    // Its numbers turned into these controls: DROP = 12*log2(1 + sweep/base), DROP TIME = the sweep's time, LENGTH = 6.9 x
    // the body's time (its fall to -60 dB), DRIVE = sqrt((drive-1)/24); VOLUME 3 dB under the kit's (its kick reaches
    // full scale at full velocity; these sit at the level of the other 808s). Play F#1 (BOOM), G#1 (PUNCH), G1 (HARD), E1 (SUB)
    // to hear the kit's own pitch.
    {"KICK BOOM",    gKicks, {{kMode, 3}, {kDrop, 28.3f}, {kDropTime, 28}, {kLength, 2.9f}, {kAttack, 0.6f}, {kClick, 0.5f}, {kDrive, 0.183f}, {kTone, 18000}, {kRelease, 120}, {kVolume, -3}, F808_END}},
    {"KICK PUNCH",   gKicks, {{kMode, 3}, {kDrop, 31.0f}, {kDropTime, 16}, {kLength, 1.1f}, {kAttack, 0.4f}, {kClick, 0.9f}, {kDrive, 0.2415f}, {kTone, 18000}, {kRelease, 120}, {kVolume, -3}, F808_END}},
    {"KICK HARD",    gKicks, {{kMode, 3}, {kDrop, 29.75f}, {kDropTime, 22}, {kLength, 2.42f}, {kAttack, 0.5f}, {kClick, 0.6f}, {kDrive, 0.408f}, {kTone, 18000}, {kRelease, 120}, {kVolume, -3.97f}, F808_END}},
    {"KICK SUB",     gKicks, {{kMode, 3}, {kDrop, 20.1f}, {kDropTime, 40}, {kLength, 6.2f}, {kAttack, 2}, {kClick, 0}, {kDrive, 0.0913f}, {kTone, 18000}, {kRelease, 120}, {kVolume, -3}, F808_END}},
    // the kick and the song's 808 in one hit: BOOM's front, then LOOK AT ME's held, warm sub
    {"LOOK AT ME + KICK", gKicks, {{kMode, 3}, {kDrop, 28.3f}, {kDropTime, 28}, {kLength, 100}, {kAttack, 0.6f}, {kClick, 0.5f}, {kDrive, 0.12f}, {kDriveShape, 3}, {kTone, 2000}, {kRelease, 15}, {kVolume, -3}, F808_END}},
    // YEERN 101: the 808 of ScHoolboy Q's Yeern 101, measured off its bass stem (2026-11-25, tools/yeern_*.py, README):
    // every hit has a hard knock and falls onto the note in ~70 ms (DROP 28 gives the measured +7 st at 14-35 ms), a sine hard-clipped a little
    // off centre (3rd harmonic -17 dB, 5th nearly gone, 7th -35 dB, 2nd -32 dB); it holds its level for ~0.4 s, then fades
    // (-2 dB at 0.8 s, -8 dB at 1.1 s on the record's long notes), and is cut dead when the key lets go.
    {"YEERN 101",    gDistorted, {{kLength, 6.5f}, {kDrop, 28}, {kDropTime, 18}, {kAttack, 0}, {kRelease, 70}, {kClick, 1.0f}, {kDrive, 0.22f}, {kDriveShape, 4}, {kTone, 1200}, {kVolume, -2}, F808_END}},
};
static const int kNumPresets = (int)(sizeof(kPresets) / sizeof(kPresets[0]));
static inline void presetValues(int i, float out[kNumParams]) {
    defaults(out);
    if (i < 0 || i >= kNumPresets) return;
    for (const Set &s : kPresets[i].s) { if (s.id < 0) break; out[s.id] = s.v; }
}

// ---- pieces ----
// Frost Chip's 32-step triangle (each sample is the wave's exact average over the slice, so no aliasing from its steps)
struct Tri32 {
    double tab[32], cum[33];
    Tri32() { for (int k = 0; k < 32; k++) { int s = k < 16 ? 15 - k : k - 16; tab[k] = (s - 7.5) / 7.5; }
              cum[0] = 0; for (int k = 0; k < 32; k++) cum[k + 1] = cum[k] + tab[k] / 32.0; }
    double area(double p) const { double x = p * 32; int k = (int)x; if (k > 31) k = 31; return cum[k] + tab[k] * (x - k) / 32.0; }
};
static inline const Tri32 &tri32() { static Tri32 t; return t; }
static inline double areaPulse(double p, double d) { double hi = 2 * (1 - d), lo = -2 * d; return p < d ? hi * p : hi * d + lo * (p - d); }
static inline double areaSaw(double p) { return p * p - p; }
// average of a wave over the slice [ph, ph+inc) from its area function (inc < 1)
template <class A> static inline double avg(double ph, double inc, A area) {
    double p1 = ph + inc; double a0 = area(ph), a1;
    if (p1 >= 1) { p1 -= 1; a1 = area(p1); return (a1 - a0) / inc; }   // every wave here has zero mean, so a wrap adds nothing
    a1 = area(p1); return (a1 - a0) / inc;
}

struct Voice {
    bool on = false, gate = false;
    int note = 36;                 // the key it sounds (the target)
    float vel = 1;
    double t = 0;                  // seconds since the hit
    double pitch = 36;             // semitones played now (glide included, drop and bend not)
    double glideFrom = 36, glideT = 1e9; bool gliding = false;
    double env = 0, envStart = 0, rel = 1;   // the hit's envelope, where a re-hit starts it, the release multiplier
    double ph = 0, ph2 = 0, phL = 0, phL2 = 0;   // body, growl twin, layer, layer twin (cycles)
    double stepPitch = 36; double stepT = 0;     // CHIP: the pitch held between its steps
    uint32_t noise = 22222;
    double lp1 = 0, lp2 = 0;       // tone filter state
    double llp = 0, lhp = 0;       // layer filter state
    double kc1 = 0, kc2 = 0;       // KICK: the click's high-pass state
    uint64_t age = 0;
};

class Engine {
public:
    float p[kNumParams];
    double bend = 0;               // semitones
    int oversample = 4;            // 1 = off (the checks use it as the control); set before prepare()

    Engine() { defaults(p); }
    void prepare(double sampleRate) {
        fs = sampleRate; os = std::max(1, oversample); fi = fs * os;
        design();
        clear();
    }
    void clear() {
        for (auto &v : voice) v = Voice();
        std::fill(hist.begin(), hist.end(), 0.0); histW = 0; phase = 0;
        nHeld = 0; lastPitch = -1; dcX = dcY = 0; counter = 0; lfo = 0;
    }
    bool silent() const { for (auto &v : voice) if (v.on) return false; return true; }
    void setBend(double semis) { bend = semis; }
    // the newest sounding 808's pitch in Hz (0 = none), and its level: for the window
    double nowHz() const { const Voice *b = newest(); return b ? 440.0 * std::pow(2.0, (b->pitch + p[kTune] + bend - 69) / 12.0) : 0; }
    double nowLevel() const { const Voice *b = newest(); return b ? b->env * b->rel : 0; }

    void noteOn(int note, float velocity) {
        velocity = std::max(0.0f, std::min(1.0f, velocity));
        const int mode = slideMode();
        if (mode == 2) {             // CHORDS: a voice per key
            Voice &v = freeVoice();
            hit(v, note, velocity, -1);
            return;
        }
        push(note);
        Voice &v = voice[0];
        const bool keyWasDown = nHeld > 1 && v.on && v.gate;
        if (keyWasDown) { glide(v, note); return; }                    // OVERLAP and ALWAYS: bend, no new hit
        hit(v, note, velocity, mode == 1 && lastPitch >= 0 ? lastPitch : -1);   // ALWAYS: a new hit that bends from the last pitch
    }
    void noteOff(int note) {
        if (slideMode() == 2) { for (auto &v : voice) if (v.on && v.gate && v.note == note) v.gate = false; return; }
        pop(note);
        Voice &v = voice[0];
        if (!v.on || !v.gate) return;
        if (nHeld > 0) { if (v.note != held[nHeld - 1]) glide(v, held[nHeld - 1]); }   // back to the key still down
        else v.gate = false;
    }
    void allOff() { for (auto &v : voice) v.gate = false; nHeld = 0; }

    // one mono output sample
    float next() {
        const double lfoInc = p[kGrowlRate] / fs;
        double sum = 0;
        for (int k = 0; k < os; k++) {
            double s = 0;
            for (auto &v : voice) if (v.on) s += voiceSample(v);
            hist[histW] = hist[histW + taps] = s; histW = (histW + 1) % taps;
        }
        lfo += lfoInc; if (lfo >= 1) lfo -= 1;
        if (os == 1) sum = hist[(histW + taps - 1) % taps];
        else { const double *h = &hist[histW]; for (int i = 0; i < taps; i++) sum += fir[i] * h[i]; }
        // DC blocker (asymmetric drive can push the wave off centre)
        double y = sum - dcX + dcR * dcY; dcX = sum; dcY = y;
        const double vol = std::pow(10.0, p[kVolume] / 20.0);
        counter++;
        return (float)(y * vol);
    }
    void render(float *out, int n) { for (int i = 0; i < n; i++) out[i] += next(); }

private:
    int slideMode() const { return std::min(2, std::max(0, (int)std::lround(p[kSlideMode]))); }
    void push(int note) { pop(note); if (nHeld < 32) held[nHeld++] = note; }
    void pop(int note) { int j = 0; for (int i = 0; i < nHeld; i++) if (held[i] != note) held[j++] = held[i]; nHeld = j; }
    const Voice *newest() const { const Voice *b = nullptr; for (auto &v : voice) if (v.on && (!b || v.age > b->age)) b = &v; return b; }
    Voice &freeVoice() {
        for (auto &v : voice) if (!v.on) return v;
        Voice *q = &voice[0]; for (auto &v : voice) if (v.age < q->age) q = &v; return *q;   // steal the oldest
    }
    void hit(Voice &v, int note, float vel, double fromPitch) {
        const bool wasOn = v.on;
        double keepPh = v.ph;
        v.on = true; v.gate = true; v.note = note; v.vel = vel; v.t = 0; v.rel = 1;
        v.age = ++ageCount;
        if (fromPitch >= 0 && fromPitch != note) { v.glideFrom = fromPitch; v.glideT = 0; v.gliding = true; v.pitch = fromPitch; }
        else { v.gliding = false; v.pitch = note; }
        v.stepPitch = v.pitch; v.stepT = 0;
        // a fresh hit starts its wave at zero (the 808's knock comes from the CLICK, not a jump); a re-hit of a still-ringing
        // 808 keeps its phase so the cut is smooth
        // (the layer runs an octave up: twice the phase, wrapped back into one cycle -- unwrapped it left the cycle and the
        // exact-average waves read past their end, 20x full scale on a quick re-hit of REESE)
        v.ph = wasOn ? keepPh : 0; v.ph2 = v.ph; v.phL = 2 * v.ph - std::floor(2 * v.ph); v.phL2 = v.phL;
        v.envStart = wasOn ? std::min(1.0, v.env * v.rel) : 0.0; v.env = v.envStart;
        if (!wasOn) { v.lp1 = v.lp2 = v.llp = v.lhp = v.kc1 = v.kc2 = 0; }
        lastPitch = note;
    }
    void glide(Voice &v, int note) {
        v.glideFrom = v.pitch; v.glideT = 0; v.gliding = true; v.note = note; lastPitch = note;
    }

    double voiceSample(Voice &v) {
        const double dt = 1.0 / fi;
        const int mode = std::min(3, std::max(0, (int)std::lround(p[kMode])));
        // --- pitch ---
        if (v.gliding) {
            const double T = std::max(0.001, p[kSlideTime] / 1000.0);
            v.glideT += dt;
            double u = std::min(1.0, v.glideT / T);
            u = u * u * (3 - 2 * u);                       // eased: leaves and lands smoothly
            v.pitch = v.glideFrom + (v.note - v.glideFrom) * u;
            if (v.glideT >= T) { v.gliding = false; v.pitch = v.note; }
        } else v.pitch = v.note;
        const double dropT = std::max(0.0005, p[kDropTime] / 1000.0);
        // KICK: the drop falls in Hz (Frost Trap's kick: base + sweep * e^-t/T), so it is added after the note's Hz below
        double semis = v.pitch + (mode == 3 ? 0.0 : p[kDrop] * std::exp(-v.t / dropT));
        if (mode == 2 && p[kCrunch] > 0.001) {             // CHIP: the pitch moves in steps, 60 a second at full CRUNCH
            const double rate = 60.0 + (1.0 - p[kCrunch]) * 900.0;
            v.stepT += dt;
            if (v.stepT >= 1.0 / rate || v.t == 0) { v.stepT = 0; v.stepPitch = semis; }
            semis = v.stepPitch;
        }
        semis += p[kTune] + bend;
        double hz = 440.0 * std::pow(2.0, (semis - 69) / 12.0);
        if (mode == 3) hz *= 1.0 + (std::pow(2.0, p[kDrop] / 12.0) - 1.0) * std::exp(-v.t / dropT);
        const double inc = std::min(0.45, hz / fi);
        // --- envelope ---
        const double att = p[kAttack] / 1000.0;
        const double a = att > 0 ? (mode == 3 ? 1.0 - std::exp(-v.t / att) : std::min(1.0, v.t / att)) : 1.0;
        const double len = std::max(0.02, (double)p[kLength]);
        // a re-hit of a still-ringing 808 rises from where it is, never dips to zero first
        v.env = (v.envStart + (1.0 - v.envStart) * a) * std::exp(-6.907755 * v.t / len);
        if (!v.gate) { const double r = std::max(0.003, p[kRelease] / 1000.0); v.rel *= std::exp(-6.907755 * dt / r); }
        double amp = v.env * v.rel * (1.0 - p[kVelocity] * (1.0 - v.vel));
        if (mode == 2 && p[kCrunch] > 0.001) {             // CHIP: 16 volume steps at full CRUNCH
            const double levels = 16 + (1.0 - p[kCrunch]) * 240;
            amp = std::round(amp * levels) / levels;
        }
        // --- growl ---
        const double lf = std::sin(2 * kPi * lfo);
        const double gr = p[kGrowl];
        // --- body ---
        double body;
        if (mode == 2) body = avg(v.ph, inc, [](double q) { return tri32().area(q); });
        else body = std::sin(2 * kPi * v.ph);
        if (gr > 0) {                                      // a detuned twin: beats against the body, faster as GROWL rises
            const double inc2 = inc * std::pow(2.0, (0.08 + 0.25 * gr) * (0.5 + 0.5 * lf) / 12.0);
            double twin = mode == 2 ? avg(v.ph2, inc2, [](double q) { return tri32().area(q); }) : std::sin(2 * kPi * v.ph2);
            body = body * (1 - 0.5 * gr) + twin * 0.5 * gr;
            v.ph2 += inc2; if (v.ph2 >= 1) v.ph2 -= 1;
        }
        v.ph += inc; if (v.ph >= 1) v.ph -= 1;
        double x = body * amp;
        // --- click ---
        const double clk = p[kClick];
        if (mode == 3 && clk > 0 && v.t < 0.03) {           // KICK: Frost Trap's click, white noise through a 2.5 kHz high-pass
            v.noise ^= v.noise << 13; v.noise ^= v.noise >> 17; v.noise ^= v.noise << 5;
            const double n0 = (int32_t)v.noise * (1.0 / 2147483648.0) * std::sqrt((double)os);   // same level in the heard band at 4x
            const double v3 = n0 - v.kc2, v1 = ka1 * v.kc1 + ka2 * v3, v2 = v.kc2 + ka2 * v.kc1 + ka3 * v3;
            v.kc1 = 2 * v1 - v.kc1; v.kc2 = 2 * v2 - v.kc2;
            const double hp = n0 - kk * v1 - v2;
            x += clk * hp * std::exp(-v.t / 0.0025) * (1.0 - p[kVelocity] * (1.0 - v.vel));
        } else if (clk > 0 && v.t < 0.012) {
            const double ce = std::exp(-v.t / 0.0016);
            const double cf = 1200.0 + 2800.0 * std::exp(-v.t / 0.0009);   // a falling knock
            v.noise = v.noise * 1664525u + 1013904223u;
            const double nz = ((v.noise >> 9) / 8388607.5 - 1.0);
            x += clk * ce * (0.75 * std::sin(2 * kPi * cf * v.t) + 0.25 * nz) * (1.0 - p[kVelocity] * (1.0 - v.vel));
        }
        // --- drive ---
        const double drv = std::min(1.0, p[kDrive] + gr * 0.25 * lf);
        if (drv > 0) {
            const double g = 1.0 + 24.0 * drv * drv;
            double y;
            switch ((int)std::lround(p[kDriveShape])) {
                case 1: y = std::max(-1.0, std::min(1.0, g * x)) * 0.9; break;
                case 2: y = std::sin(0.5 * kPi * g * x) * 0.85; break;
                case 3: y = (std::tanh(g * x + kWarmBias) - std::tanh(kWarmBias)) * 0.95 / (1.0 + std::tanh(kWarmBias)); break;   // WARM
                case 4: y = (std::max(-1.0, std::min(1.0, g * x + kClipBias)) - kClipBias) * 0.9; break;   // HARD WARM
                default: y = std::tanh(g * x) * 0.95; break;
            }
            const double wet = mode == 3 ? 1.0 : std::min(1.0, drv * 4.0);   // KICK: always fully driven, as the kit's is
            x = x + (y - x) * wet;
        }
        // --- layer (LAYERED) ---
        if (mode == 1 && p[kLayer] > 0) {
            const double incL = std::min(0.45, 2 * inc);
            double l;
            switch ((int)std::lround(p[kLayerWave])) {
                case 1: {      // GROWL: two detuned saws, darkened
                    const double incL2 = incL * std::pow(2.0, (0.12 + 0.2 * gr) / 12.0);
                    l = 0.5 * (avg(v.phL, incL, areaSaw) + avg(v.phL2, incL2, areaSaw));
                    v.phL2 += incL2; if (v.phL2 >= 1) v.phL2 -= 1;
                    const double fc = std::min(0.45 * fi, 500.0 * std::pow(2.0, 1.0 + 1.5 * gr * lf));
                    const double k = 1 - std::exp(-2 * kPi * fc / fi);
                    v.llp += k * (l - v.llp); l = v.llp * 1.6;
                    break;
                }
                case 2: l = std::max(-1.0, std::min(1.0, 5.0 * std::sin(2 * kPi * v.phL))) * 0.7; break;   // GRIT
                default: l = 0.7 * avg(v.phL, incL, [](double q) { return areaPulse(q, 0.25); }); break;   // CHIP: 25% pulse
            }
            v.phL += incL; if (v.phL >= 1) v.phL -= 1;
            // keep the layer off the sub: a gentle high-pass round 120 Hz
            const double kh = 1 - std::exp(-2 * kPi * 120.0 / fi);
            v.lhp += kh * (l - v.lhp); l -= v.lhp;
            x += l * p[kLayer] * amp;
        }
        // --- tone: 12 dB low-pass (two one-pole stages, sweeping with GROWL) ---
        double fc = p[kTone] * std::pow(2.0, gr * 1.2 * lf);
        fc = std::max(30.0, std::min(0.45 * fi, fc));
        const double k = 1 - std::exp(-2 * kPi * fc / fi);
        v.lp1 += k * (x - v.lp1); v.lp2 += k * (v.lp1 - v.lp2);
        double out = v.lp2;
        v.t += dt;
        if ((!v.gate && v.rel < 1e-4) || (v.env < 1e-5 && v.t > 0.05 && v.t > 1.0)) v.on = false;
        return out;
    }

    void design() {            // Kaiser low-pass FIR for the 4x -> 1x step (Frost Chip's filter)
        dcR = 1.0 - 2 * kPi * 10.0 / fs;
        { const double g = std::tan(kPi * std::min(2500.0, 0.45 * fi) / fi); kk = 1.0 / 0.7; ka1 = 1.0 / (1.0 + g * (g + kk)); ka2 = g * ka1; ka3 = g * ka2; }
        if (os == 1) { taps = 1; fir.assign(1, 1.0); hist.assign(2, 0.0); histW = 0; return; }
        taps = 24 * os; hist.assign(2 * taps, 0.0); histW = 0;
        frost::kaiserLowpassFIR(fir, os, 24, 8.0);     // the suite's one decimator FIR (FrostSuite/kit/fir.hpp), Frost Chip's filter
    }

    double fs = 48000, fi = 192000; int os = 4, taps = 96;
    Voice voice[kVoices];
    std::vector<double> fir, hist; int histW = 0;
    double phase = 0, lfo = 0, dcX = 0, dcY = 0, dcR = 0.999;
    double ka1 = 0, ka2 = 0, ka3 = 0, kk = 1;   // KICK click high-pass (Simper SVF, 2.5 kHz)
    int held[32]; int nHeld = 0; double lastPitch = -1;
    uint64_t ageCount = 0, counter = 0;
};

} // namespace f808
