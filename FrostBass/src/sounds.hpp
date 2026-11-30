// FROST FUNK BASS: the sounds it can be. Data only: one row per sound, read by src/bass.hpp.
// His ask, 2026-11-24: "can you make a synth that does what thunder cats bass does in his hit? i think its a synth not an
// actual bass". It is a real six-string bass through a Moogerfooger envelope filter, by Thundercat's own account (Song
// Exploder's transcript of its episode on the song; README), a pedal he says is like playing a synth, which is why it is
// taken for one. The sound is a plucked low string into a resonant low-pass that every pluck throws open and
// that then sweeps shut. A NEW SOUND IS ONE ROW, appended (a saved project keeps its sound by id; never move or rename one).
#pragma once
#include <algorithm>
#include <cmath>

namespace fbass {

struct Sound {
    const char *id;       // never change it
    const char *name;     // what the window calls it
    const char *about;    // one line: what it is and what it was measured from
    // ---- the string
    float bright;         // 0 a dull thumb ... 1 a hard bright pluck
    float pluckAt;        // where along the string it is plucked (0.18 = near the neck pickup)
    float ring;           // seconds for a held low E to fall 60 dB
    float subDb;          // a pure tone at the note itself under the string, dB re the string (-60 = none)
    float octaveDb;       // the same string an octave up, dB re the string (-60 = none)
    // ---- the envelope filter (a four-pole resonant low-pass; every pluck throws it open, then it sweeps shut)
    float shutHz, openHz; // where it rests and how far a full-force pluck opens it
    float quack;          // its resonance, 0 none ... 1 just short of whistling
    float openMs, shutMs; // how fast it opens on a pluck and how slowly it falls shut
    float under;          // how much of the unfiltered string's low end (under 150 Hz) stays under the filter, 0..1
    // ---- after the filter
    float drive;          // 0 clean ... 1 pushed
    float squeeze;        // 0 none ... 1 held as level as a finished record (the suite's compressor)
    float trimDb;         // so every sound is as loud as the others with Volume at 0
    float filter = 1;     // how much of it goes through the envelope filter: 1 all, 0 the bare string ("effects off")
    // ---- how it is PLAYED (2026-11-24, his "sounds like a synth"): 0 everywhere is a machine, every strike the same
    float life = 0;       // 0 every strike alike ... 1 as uneven as the record's (about 2 dB and 3 semitones of brightness, note to note)
    float lateMs = 0;     // each strike lands up to this many ms after its note, at random (the record's land 0-40 ms late of the grid)
    float finger = 0;     // the finger's own noise at the strike, 0 none ... 1 plain
    // ---- 2026-11-25, his "too synthy too rough needs to soften up" (of Changes): the HIT
    float thumbMs = 0;    // 0 the old sharp push (a triangle under 1 ms); above 0 a round thumb: a raised-cosine push at least this long
    float middleDb = 0;   // 0 none; below 0 the middle (a bell on 250 Hz-1 kHz, after everything else) taken down this many dB at its centre
};

// ---- CHANGES: measured from the bass of the record he meant (README.md says which and how; the record's bass, split
// out, is reference/record-bass-stem.flac, for checking only and never to ship):
//   notes   three bass parts (README): roots from 62 Hz down to 39, the main part's chords up to A#3, at 81.7 a minute
//   level   flat through the beat (about 4 dB of movement), so held level by a squeeze
//   sweep   read the same way on the record and on this synth (README "The sweep", tools/sweep_read.py): the record's
//           brightest region swells to about 480 Hz at 60-100 ms after a pluck (the middle of the tab's 58 strikes; the
//           upper quarter reach 620-820 Hz) and is shut by 300 ms. The row he picked by ear opens to about 1.1 kHz.
// Not measured: the string's own brightness before the filter, the drive. They are first guesses.
// HIS EAR, 2026-11-24, two reels: of five versions on my own reading of the notes he said "octave above closest but i
// think you got the midi wrong there is two basses playing at the same time"; he was right (a full tab has THREE bass
// tracks: roots and an octave line through the effect, a main six-string part with chords clean; the record's low and
// middle bands agree). With the three parts played, he picked "4": this sound with more quack and a wider sweep, which is
// what the row now is (quack 0.97, open to 2 kHz).
inline constexpr Sound kSounds[] = {
    {"changes", "Changes", "Quacks open, sweeps shut",
     0.75f, 0.18f, 5.0f, -8.0f, -60.0f,
     // open 2018.3 Hz and quack 0.97 ARE his pick, not a rounding of it: reel choice 4 was the row as it then stood
     // (300-1300 Hz, quack 0.90) with Sweep at 1.3 and Quack at 1.08: 300 x (1300/300)^1.3 = 2018.3 Hz, and 0.90 x 1.08
     // against the engine's ceiling of that day, 0.97. Rendered so, it nulls against the reel's own file to -94 dB.
     300.0f, 2018.3f, 0.97f, 30.0f, 110.0f, 0.4f,
     0.3f, 0.4f, -3.0f},
    // the same string with the effect off: the record's main part (its chords) is played on this
    {"bare", "Bare String", "Filter off: the chords, clean",
     0.75f, 0.18f, 5.0f, -8.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 30.0f, 110.0f, 0.4f,
     0.3f, 0.4f, -3.0f, 0.0f},
    // ---- RECORD MATCH, 2026-11-24 evening. His word on Changes after hearing it: "the synth still sounds very far off".
    // Measured against the bass Demucs split out of the record (reference/record-bass-stem.flac; a split later found
    // to read darker than the record, see README "Record Match"), level-matched at 40-250 Hz, Changes
    // with Bare String on the three parts was 7-13 dB short under 63 Hz and 10-22 dB too loud above 250 Hz, and its
    // brightness (spectral centre 40 Hz-4 kHz) sat at 300 Hz against the record's 96: a bright spiky pluck where the
    // record is a dark round one. These two rows are the settings a search found closest to the record over the whole
    // song (third-octave shape 30 Hz-2.5 kHz within about 3 dB, the centre within 2 semitones; it was fitted on
    // 5.9-96 s first and held on 96-180 s, which it was not fitted on; that half fit's settings were not kept). The
    // search: FrostBass README "Record Match".
    // Still off: the record's notes swell 1 to 2.5 dB in the 30-200 ms after the strike; these stay level.
    {"record", "Record Match", "Dark and round, a low filter",
     0.0f, 0.49f, 8.3f, -0.6f, -60.0f,
     171.0f, 770.0f, 0.41f, 11.0f, 181.0f, 0.69f,
     0.56f, 0.1f, -3.9f},
    // the same string with the filter off: for the main part (its chords), as Bare String is to Changes
    {"recordclean", "Record Clean", "Record Match, filter off",
     0.0f, 0.49f, 8.3f, -0.6f, -60.0f,
     171.0f, 770.0f, 0.41f, 11.0f, 181.0f, 0.69f,
     0.56f, 0.1f, -3.9f, 0.0f},
    // ---- PLAYED, 2026-11-24 night. His word on Changes and Record Match: "sounds like a synth". Measured note by note
    // (tools/record_fit/played.py, on the record with its other instruments and on the bass split out of it, against the
    // roots' note list): from one strike to the next of the same note the record's bass moves 1.6-4.4 dB in level and
    // 2.8-3.6 semitones in brightness, and lands 15-19 ms late of the grid with 16 ms of spread; this synth moved 0.00,
    // 0.00 and 0.1 ms, every strike a copy. These two rows are Changes (his pick, "4") played by a hand: Life, Late and Finger.
    {"played", "Played", "Changes, played by a hand",
     0.75f, 0.18f, 5.0f, 6.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 6.0f, 110.0f, 0.4f,
     0.3f, 0.4f, -3.6f, 1.0f,
     1.0f, 45.0f, 1.0f},
    {"playedclean", "Played Clean", "Bare String, played by a hand",
     0.75f, 0.18f, 5.0f, 6.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 6.0f, 110.0f, 0.4f,
     0.3f, 0.4f, -3.8f, 0.0f,
     1.0f, 45.0f, 1.0f},
    // ---- SOFT, 2026-11-25. His word on Changes against Played: "the first one was way better but still too synthy to
    // rough needs to soften up". Of four softer versions (FrostBass/renders/9) he picked "4", heard it in the song in
    // place of the record's bass (renders/11), and picked "Version 4, less middle". That is these two rows: Changes with
    // a round thumb (thumbMs 0.8: the strike's push a raised cosine, so it has no corner; chord fizz above 6 kHz 667
    // bursts against Changes' 14,742), no drive, and the middle (250 Hz-1 kHz, where it stood 13 dB over the record's
    // split-out bass) down 9 dB at 500 Hz. The clean row is for the main part's chords, as Bare String is to Changes.
    {"soft", "Soft", "Rounder, less middle",
     0.75f, 0.18f, 5.0f, -8.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 30.0f, 110.0f, 0.4f,
     0.0f, 0.4f, -3.0f, 1.0f,
     0.0f, 0.0f, 0.0f, 0.8f, -9.0f},
    {"softclean", "Soft Clean", "Soft, filter off",
     0.75f, 0.18f, 5.0f, -8.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 30.0f, 110.0f, 0.4f,
     0.0f, 0.4f, -3.0f, 0.0f,
     0.0f, 0.0f, 0.0f, 0.8f, -9.0f},
    // ---- SOFT DEEP, 2026-11-25. Measured on the whole song (FrostBass README "Our roots sound an octave up"): Soft's root notes
    // carried more of the octave above than of the note itself (2nd/3rd/4th harmonic +7.1 / +6.6 / +3.0 dB against the written
    // note; the record's bass -2.6 / -8.3 / -14.1). No knob reached it: it is the string. This is Soft with the pluck dark
    // (bright 0), struck nearer the middle of the string (pluckAt 0.28, from 0.18: 0.22-0.36 were tried) and the sub 15 dB
    // up (subDb +7): -1.5 / -8.7 / -12.8. Made for his "the octaves need to sound right"; heard in reels 14 and 15.
    {"softdeep", "Soft Deep", "Soft, the note itself up front",
     0.0f, 0.28f, 5.0f, 7.0f, -60.0f,
     300.0f, 2018.3f, 0.97f, 30.0f, 110.0f, 0.4f,
     0.0f, 0.4f, -3.0f, 1.0f,
     0.0f, 0.0f, 0.0f, 0.8f, -9.0f},
};
inline constexpr int kNumSounds = (int)(sizeof kSounds / sizeof *kSounds);

// WHAT A KNOB MEANS, each in one place: the engine reads all three, and the window's picture of the filter reads
// resonanceOf (a second review found the picture still drawing an older Quack than the engine played).
// Quack -> the filter's resonance, 0 none .. 1 whistling: the knob at 0 is none, at 1 the sound's own, at 2 just short of whistling
inline float resonanceOf(const Sound &s, float knob) { return std::min(0.9985f, 1 - std::pow(1 - s.quack, std::min(2.0f, std::max(0.0f, knob)))); }
// ... and above the sound's own the soft ceiling on the resonant peak lets go as well (0.6 down to 0.25)
inline float ceilingOf(float knob) { return 0.6f - 0.35f * std::max(0.0f, std::min(2.0f, knob) - 1.0f); }
// Drive -> how hard the drive is pushed, 0..: the knob is "x the sound's own", 0..2. A sound with no drive of its own (Soft,
// his "too rough") would leave the whole knob dead that way, so on it the knob's top half adds drive back: 100% none, the
// sound as he picked it, 200% as much as Changes has at 100% (0.3). (The reviewer of 2026-11-25 found it dead and "100%".)
inline constexpr float kDriveBack = 0.3f;
inline float driveOf(const Sound &s, float knob) { knob = std::min(2.0f, std::max(0.0f, knob)); return s.drive > 0 ? s.drive * knob : kDriveBack * std::max(0.0f, knob - 1); }
// Bright -> the pluck's brightness 0..1: the knob at 0 is the sound's own, +1 reaches all the way to 1, -1 takes
// half off (or all the sound has). Until 2026-11-24 it was "own + half the knob", clamped: on a sound of 0.75 the
// knob's top quarter rendered the same samples while the window read +100.
inline float brightnessOf(const Sound &s, float knob) {
    knob = std::min(1.0f, std::max(-1.0f, knob));
#ifdef FB_BRIGHT_CONTROL   // the quarter-by-quarter knob check's failing control: Bright as it was, dead over its top quarter
    return std::min(1.0f, std::max(0.0f, s.bright + 0.5f * knob));
#endif
    return knob >= 0 ? s.bright + (1 - s.bright) * knob : s.bright + knob * std::min(0.5f, s.bright);
}

}  // namespace fbass
