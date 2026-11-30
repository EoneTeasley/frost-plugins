// FROST SYNTH BASS: its knobs, and what its window and its audio side tell each other (private Audio Unit properties).
// A saved project keeps each knob by its place in this list: only ever add to the end (FrostSuite SUITE.md rule 4).
// WHICH SOUND is not a knob: a project keeps it by the sound's id (src/sounds.hpp).
#pragma once
#include <cstdint>

enum SbParam : uint32_t { kSbVolume = 0, kSbGlide, kSbCutoff, kSbPeak, kSbSweep, kSbFall, kSbUnder, kSbApart, kSbDrive, kSbWeight, kSbRelease, kSbTune, kSbNumParams };
enum SbUnit { kSbPlain = 0, kSbDb, kSbSeconds, kSbCents };
struct SbParamSpec { const char *name; float min, max, def; SbUnit unit; };
inline constexpr SbParamSpec kSbParams[kSbNumParams] = {
    {"Volume", -36, 12, 0, kSbDb},
    {"Glide", 0, 1, 0, kSbSeconds},      // the slide from one note to the next, added to the sound's own
    {"Cutoff", -2, 2, 0, kSbPlain},      // where the filter rests, in octaves either side of the sound's own
    {"Peak", 0, 2, 1, kSbPlain},         // the filter's resonance: 0 none, 1 the sound's own, 2 just short of whistling
    {"Sweep", 0, 3, 1, kSbPlain},        // how far a new note throws the filter open, x the sound's own
    {"Fall", -2, 2, 0, kSbPlain},        // how long it takes to fall back, in octaves of time either side of the sound's own
    {"Under", -24, 12, 0, kSbDb},        // the oscillator an octave under the note
    {"Apart", 0, 40, 0, kSbCents},       // more detune between the two oscillators
    {"Drive", 0, 2, 1, kSbPlain},
    {"Weight", 0, 1, 0, kSbPlain},       // 0 the low end as thin as the record's ... 1 all of it
    {"Release", -2, 4, 0, kSbPlain},     // how long a let-go note takes to go, in octaves of time either side of the sound's own
    {"Tune", -100, 100, 0, kSbCents},    // the record sits 31 cents above concert pitch
};

constexpr uint32_t kSbSoundProperty = 70500;   // the sound's place in the list, a UInt32 (read and written by the window)
constexpr uint32_t kSbLookProperty = 70501;    // what the window draws, read about 30 times a second
struct SbLook {
    float key[128];                  // each key's light, 0..1
    float cutoffHz, restHz, openHz;  // where the filter stands, where it rests, where a new note throws it
    float pitchKey;                  // the key the pitch is on now, with fractions while it slides (-1 before any note)
    float level;                     // how loud it is right now, 0..1
};

// STARTING POINTS: knob settings a click away, each a change from where the knobs start (every knob not named goes back
// to its start). They are settings of the measured sound, not other records: only "As the record" is the record.
struct SbStart { const char *name; struct { int param; float value; } set[4]; };   // param -1 ends the list
inline constexpr SbStart kSbStarts[] = {
    {"As the record", {{-1, 0}}},
    {"Full low end", {{kSbWeight, 1.0f}, {-1, 0}}},
    {"Slide", {{kSbGlide, 0.09f}, {kSbWeight, 1.0f}, {-1, 0}}},
    {"Squelch", {{kSbPeak, 1.75f}, {kSbSweep, 1.6f}, {kSbFall, -0.75f}, {-1, 0}}},
    {"Round and deep", {{kSbCutoff, -0.85f}, {kSbSweep, 0.5f}, {kSbWeight, 1.0f}, {-1, 0}}},
    {"Thick", {{kSbApart, 14.0f}, {kSbUnder, 4.0f}, {kSbWeight, 0.5f}, {-1, 0}}},
};
inline constexpr int kSbNumStarts = (int)(sizeof kSbStarts / sizeof *kSbStarts);
// what a starting point sets knob p to
inline float sbStartValue(const SbStart &st, int p) { for (auto &one : st.set) { if (one.param < 0) break; if (one.param == p) return one.value; } return kSbParams[p].def; }

#define kSbViewFactoryClass "FrostSynthBassViewFactory_1"
