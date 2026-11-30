// FROST STRINGS: the string sections it can be. Data only: one row per sound, read by src/strings.hpp.
// His ask, 2026-11-25: "start a diff session working on making the strings a synth too" (the strings of Jamiroquai's
// Canned Heat: "you know this boogie is for real song").
// A NEW SOUND IS ONE ROW, appended (a saved project keeps its sound by id; never move or rename one).
// Every number in a row is either measured from a record (README.md says which stretch and with which tool) or marked
// as a guess in the comment beside it.
#pragma once
#include <algorithm>
#include <cmath>

namespace fstr {

constexpr int kBands = 10;   // the body's tone bands, an octave apart or closer (kBandHz)
inline constexpr float kBandHz[kBands] = {200, 315, 500, 800, 1250, 2000, 3150, 5000, 8000, 12500};

struct Sound {
    const char *id;        // never change it
    const char *name;      // what the window calls it
    const char *about;     // one short line
    // ---- the section: every key is played by several players, each a sawtooth of its own (a bowed string's wave)
    int players;           // how many play the note itself, 1..kDesk
    int upPlayers;         // ... and how many play it an octave up when the Octave knob brings that desk in, 0..kDesk
                           // (how loud it plays is the knob's alone: README "The octave" found none on the record)
    int downPlayers;       // ... and an octave under (the cellos), 0..kDesk
    float downDb;
    float spreadCents;     // how far out of tune with each other they sit: the widest player is this far from the note
    float driftCents;      // how far each player's pitch wanders while a note is held
    float driftHz;         // ... and how fast
    // ---- vibrato: each player's own
    float vibHz;           // its speed
    float vibCents;        // how far it swings either way
    float vibDelayMs;      // a note starts straight and the vibrato comes in after this long
    float vibRiseMs;       // ... taking this long to reach full swing
    float vibTogether;     // 0 every player's vibrato on its own clock (a section) ... 1 all in step (one player)
    // ---- the bow
    float onSoftMs;        // how long a softly played note takes to come on (a held line)
    float onHardMs;        // ... and a hard one (a stab)
    float staggerMs;       // the players do not start together: the last one starts this long after the first
    float offMs;           // how fast a HELD note goes when the key is let go (the Release knob starts here)
    float offShortMs;      // ... and a short one, a stab (a short stroke stops on the string; a held one lifts off):
                           // a note held kShortS or less lets go in offShortMs, kLongS or more in offMs, between them blended
    float scoopCents;      // a note starts this far flat and comes up to pitch (a section finding the note)
    float scoopMs;         // ... in this long
    float scratch;         // the bow's noise as a note starts, against the note, 0 none ... 1
    float scratchMs;       // how long it lasts
    float hiss;            // the rosin's noise that stays under a held note, 0 none ... 1
    // ---- tone
    float darkHz;          // a low-pass on every note: where it sits on a soft note (on the key kTrackKey)
    float brightHz;        // ... and on a hard one
    float follow;          // how far that follows the keyboard: 0 stays put ... 1 an octave per octave
    float touch;           // how much softer a soft key plays, dB at the softest
    float band[kBands];    // the body and the microphones: dB at each of kBandHz
    float lowCutHz;        // nothing under this
    // ---- the room
    float width;           // how far across the players sit, 0 one spot ... 1 wall to wall; over 1 the sides are lifted too
    float room;            // how much room is mixed in, 0 none ... 1 as much room as strings
    float roomSize;        // the booth reverb's own ROOM SIZE, 0..1
    float roomDecay;       // ... and its DECAY, 0..1
    float roomDamp;        // ... and its HIGH DAMP, 0..1
    float trimDb;          // so every sound is as loud as the others with Volume at 0
    float tuneCents;       // where the record sits against concert pitch (the Tune knob at this plays along with it)
    // ---- the bow arm (added 2026-11-25; 0 skips each, and a row with all four 0 renders byte for byte as before): a real
    // player's bow pressure and speed never hold still, so each player's level, and each key's brightness, wander
    float swellDb = 0;     // how far each player's level wanders either way, dB
    float swellHz = 0;     // ... and how fast (new targets this often a second, each player its own)
    float shadeOct = 0;    // how far each key's low-pass wanders either way, octaves
    float shadeHz = 0;     // ... and how fast
};

constexpr int kDesk = 8;        // the most players one desk can have
constexpr int kTrackKey = 72;   // the key darkHz and brightHz are written for: the C above middle C
// how long a note was held before it was let go, s, for its let-go (offShortMs .. offMs): the record's stabs are held
// about 0.2 s and cut short, its held chords 0.79 and 2.47 s and let go slowly
constexpr float kShortS = 0.25f, kLongS = 0.8f;

// ---- CANNED HEAT (Jamiroquai, 1999), measured from the strings' run and held chord at 137.2-141.4 s of the record
// (README.md "The record" has every reading, its tool and its control). M = measured, G = a guess nothing here measured.
inline constexpr Sound kSounds[] = {
    {"canned-heat", "Canned Heat", "The record's disco strings",
     5, 4, 0, -60.0f,          // G players a desk; M no octave desk (the Octave knob adds one); no cellos
     24.0f, 5.0f, 0.7f,        // M spread (held D5 D6 F6 read 20-21 cents wide, the record 18.7-28.6); G drift
     5.8f, 14.0f, 180.0f, 250.0f, 0.0f,   // M rate (sway 4.1-6.0 Hz); G depth; G delay and rise (the reading failed its control)
     260.0f, 36.0f, 10.0f, 110.0f, 25.0f, // M bow-on soft and hard (10-90%: chord 70 ms, stabs 14-152 ms), stagger;
                                          // M let-go held and short (the record falls 179-182 dB/s after a held chord, 769-833 after a stab)
     12.0f, 60.0f, 0.25f, 60.0f, 0.03f,   // G scoop, scratch and hiss
     3500.0f, 9000.0f, 0.5f, 30.0f,       // G low-pass; M touch (the run plays about 7 dB over the held chord)
     {0, 0, 7.2f, 1.7f, -1.3f, 4.7f, 10.0f, 2.0f, -6.5f, -1.7f}, 150.0f,   // M tone bands (tools/fit.py --bands); G low cut
     1.3f, 0.25f, 0.6f, 0.55f, 0.6f,      // M width (sides -9.4..-9.7 dB; the record's run -11.2, hook -9.9, long chord -7.1); M room (the fall after a cut)
     -22.0f, 0.0f,                        // trim (eight keys at full velocity stay under full scale); M tune (concert pitch)
     0.0f, 0.0f, 0.0f, 0.0f},             // M no bow-arm wander (tools/fit.py over five seatings, README "Steadier than the
                                          // record"): a level and brightness wander strong enough to reach the record's
                                          // movement made the outro's and hook's match worse; the mildest that cost nothing
                                          // (brightness 0.4 octave at 1.5 Hz) made a held note let go in 50 ms, not 78
};
inline constexpr int kNumSounds = (int)(sizeof kSounds / sizeof *kSounds);

constexpr float kOctaveOff = -36;   // the Octave knob all the way down: no desk an octave up at all
// THE KNOBS, as the engine takes them (au/fs_params.h names them and gives each its range)
struct Knobs {
    float volumeDb = 0;   // -36..+12
    float section = 1;    // 0 one player a desk ... 1 the sound's own ... 2 full desks
    float spread = 1;     // 0..3 x how far out of tune with each other the players sit
    float vibrato = 1;    // 0..3 x the swing of the vibrato
    float attack = 0;     // octaves of time either side of the sound's own bow-on, -3..+3
    float release = 0;    // octaves of time either side of the sound's own let-go, -2..+4
    float bright = 0;     // octaves either side of where the low-pass sits, -2..+2
    float octave = kOctaveOff;   // the desk an octave up, dB against the note, kOctaveOff (none) .. 0 (as loud)
    float bow = 1;        // 0..3 x the bow's noise
    float body = 1;       // 0 no body (plain sawtooths) ... 1 the sound's own ... 2 twice over
    float width = 1;      // 0 one spot ... 1 the sound's own ... 2 twice as wide (held to wall to wall)
    float room = 1;       // 0 dry ... 1 the sound's own room ... 2 twice as much
    float tune = 0;       // cents, -100..+100
};

// WHAT A KNOB MEANS, each in one place: the engine reads these, and so does the window.
inline float held(float v, float lo, float hi) { return std::min(hi, std::max(lo, v)); }
// Section -> how many players a desk of `own` players has: the knob at 0 is one player, at 1 the sound's own, at 2 the
// whole desk of kDesk
inline int playersOf(int own, float knob) {
    if (own <= 0) return 0;
    knob = held(knob, 0, 2);
    const float n = knob <= 1 ? 1 + (own - 1) * knob : own + (kDesk - own) * (knob - 1);
    return std::min(kDesk, std::max(1, (int)std::lround(n)));
}
// Attack, Release -> a time: the knob is in octaves either side of the sound's own (each step up doubles it)
inline double timesOf(float knob, float lo, float hi) { return std::pow(2.0, (double)held(knob, lo, hi)); }
// Bright -> the low-pass on a note, Hz: `hard` 0 a soft note ... 1 a hard one, on `key`, the knob in octaves either side
inline double toneHz(const Sound &s, float knob, float hard, double key) {
    const double base = (double)s.darkHz * std::pow((double)s.brightHz / s.darkHz, (double)held(hard, 0, 1));
    return base * std::pow(2.0, (double)held(knob, -2, 2) + s.follow * (key - kTrackKey) / 12.0);
}

}  // namespace fstr
