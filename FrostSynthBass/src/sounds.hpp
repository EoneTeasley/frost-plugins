// FROST SYNTH BASS: the sounds it can be. Data only: one row per sound, read by src/synth.hpp.
// His ask, 2026-11-24: "can you make a synth that sounds like the bass in holy ghost by the bar-kays".
// A NEW SOUND IS ONE ROW, appended (a saved project keeps its sound by id; never move or rename one).
// Every number in a row is either measured from a record (README.md says which stretch and with which tool) or
// marked as a guess in the comment beside it.
#pragma once
#include <algorithm>
#include <cmath>

namespace fsyn {

struct Sound {
    const char *id;       // never change it
    const char *name;     // what the window calls it
    const char *about;    // one short line
    // ---- the two oscillators: the note's own, and one an octave under it
    float saw;            // the note's oscillator: how much sawtooth (every harmonic), 0..1
    float pulse;          // ... and how much pulse wave (hollow), 0..1
    float width;          // the pulse's width, 0.5 = a square
    float underDb;        // the oscillator an octave under, dB against the note's own (-60 = none)
    float underSquare;    // its shape: 0 a sawtooth ... 1 a square
    float apartCents;     // how far the lower one sits flat of a true octave under (they beat slowly, as two real oscillators do)
    // ---- the filter: a four-pole resonant low-pass. Every new note sweeps it from START up to OPEN, then it falls back to REST
    float startHz;        // where it stands as a note starts (at or under where it rests: on the record a note begins dark)
    float restHz;         // where it rests under a held note (on the key kTrackKey)
    float openHz;         // where a new note throws it, on the way from start to rest
    float peak;           // its resonance, 0 none ... 1 just short of whistling
    float riseMs;         // how long it takes to open, in a straight climb
    float fallMs;         // how fast it falls back to rest
    float follow;         // how far it follows the keyboard: 0 stays put ... 1 an octave per octave
    float bassLoss;       // how much of the low end the resonance takes away, as a real ladder filter does: 0 none ... 1 all of it
    // ---- the note's loudness
    float onMs;           // how fast a note comes on
    float offMs;          // how fast it goes when the key is let go (the Release knob starts here)
    float sag;            // how far a held note sinks, dB (0 = it holds level)
    float sagMs;          // ... and how fast
    // ---- how it is played
    float glideMs;        // the slide from one note to the next (the Glide knob starts here)
    float fresh;          // a note played while another is still held: 1 strikes afresh, 0 only moves the pitch (a smooth run)
    float touch;          // how much a harder key opens the filter further and plays louder, 0 none ... 1
    // ---- after the filter
    float drive;          // 0 clean ... 1 pushed
    float thinHz;         // the record's thin low end: everything under this is rolled away (the Weight knob gives it back)
    float trimDb;         // so every sound is as loud as the others with Volume at 0
    // ---- added for Maybe Your Baby (2026-11-25); a row that leaves them out plays exactly as before
    float glideHeld = 0;  // 1: the pitch slides only from a key that is STILL HELD when the next is pressed (played
                          // joined-up); a note played after a gap starts on its own pitch. 0: every note slides from the last
    float bandLow = 0;    // a HIGH-pass that travels with the filter, kept at this many times the low-pass's own place (0 = none):
                          // the two together are a band that sweeps, as a Moog's coupled low- and high-pass filters make.
                          // Four poles. On the record the note's lowest tone is 28 dB under its octave while the filter is
                          // open and only 10 dB under once it has closed, which no fixed low cut does
    float glideRate = 0;  // the slide at a STEADY speed, keys a second (0 = the eased slide of glideMs, quick then slowing). On
                          // the record the long slides are straight lines, 35 to 60 keys a second. The Glide knob adds its
                          // seconds to the time an octave takes
    float bendKeys = 2;   // how far the pitch wheel moves the note at full throw, keys either way
    // ---- added the same night after a review (2026-11-25 03:xx); a row that leaves them out plays exactly as before
    float glideTouch = 0; // 1: a joined-up note's VELOCITY sets its slide's speed (velocity 96 = glideRate, every 32 up
                          // doubles it, every 32 down halves it); 0: every slide at glideRate. On the record one slide
                          // runs at 20 keys a second and the next at 80: a player riding the glide, written per note
    float sinkOct = 0;    // a held note's filter keeps sinking under REST, by this many octaves at most (0 = it stays at rest)
    float sinkMs = 1000;  // ... and how slowly (the time to get two thirds of the way)
    // ---- added for PANIC!!! (2026-11-25); a row that leaves them out plays exactly as before
    float dipHz = 0;      // a fixed cut in the middle, after the drive (0 = none): where
    float dipDb = 0;      // ... how deep, dB (negative cuts)
    float dipQ = 0.7f;    // ... how narrow
};

constexpr int kTrackKey = 34;   // the key the filter's two places are written for: the B-flat the record's break sits on

// ---- HOLY GHOST: measured from the record's two stretches of drums and bass alone (3:06-4:12 and 5:48-7:00 of the
// nine-minute version), where nothing covers the synth and there is no bass guitar. README.md "The record" has every
// reading with its tool and its control. In short, on the long B-flat the break is built on (29 plays averaged):
//   oscillators   every harmonic of 29.66 Hz is there, the even ones about 6.5 dB over their odd neighbours: two
//                 sawtooths an octave apart, about equally loud. They are two free oscillators, not one divided down:
//                 where both sound a harmonic its level differs from note to note (4-7 dB) and the upper one reads
//                 3.7 cents sharp of a true octave (tools/apart.py, tools/apart_cents.py)
//   filter        a note starts dark; its top (475-830 Hz) is strongest 180-220 ms in and then falls away, its middle
//                 (208-445 Hz) keeps rising to about 0.4 s; settled, the top falls away above about 450 Hz at four
//                 poles' slope, with little resonance
//   loudness      a note swells on (about 60 ms) and dies in 25 ms when let go (tools/letgo.py); no slide between notes
//   low end       nothing under 60 Hz: the record's own, four poles' worth below about 78 Hz (Weight gives it back)
// The numbers are the row a search found closest to those tables (tools/fit.py): 2.0 dB from the record's first break
// and 2.3 from its second, where the record's second break is 1.4 dB from its first (the same measure). This is the
// BREAKDOWN's bass. In the main riff the record's bass is a bass guitar with this synth under it (README "The main riff").
// GUESSES, not measured: follow (the record never plays the same sound far enough up the keyboard to tell), touch (a
// 1970s synth has none; this is for a keyboard that does), glideMs 0 (no slide longer than about 40 ms could be seen).
inline constexpr Sound kSounds[] = {
    {"holyghost", "Holy Ghost", "The record's synth bass",
     1.0f, 0.0f, 0.5f, 1.1f, 0.0f, 3.7f,
     280.0f, 400.0f, 1700.0f, 0.27f, 136.0f, 180.0f, 0.3f, 0.0f,
     60.0f, 25.0f, 0.0f, 300.0f,
     0.0f, 1.0f, 0.3f,
     0.36f, 78.0f, -2.5f},
    // ---- MAYBE YOUR BABY (Stevie Wonder, Talking Book, 1972): the record's Moog bass. His ask, 2026-11-25: "can you
    // model the bass and the piano in a seperate session in our plugins". Measured from the official audio's split-out
    // bass (README.md "Maybe Your Baby" has every reading with its tool and control). In short:
    //   the notes     the riff sits on a low C-sharp (35 Hz) and F-sharp (46 Hz): the LOWER oscillator is the note, so the
    //                 line is played on C-sharp 2 and F-sharp 2 (keys 37 and 42), as Holy Ghost's is on its B-flat
    //   oscillators   every harmonic of the low tone is there; the search settled on a lower oscillator that is mostly
    //                 square (odd harmonics) 7.6 dB over a sawtooth an octave up. Whether they drift apart could not be
    //                 read (the filter hides the harmonics where it would show): apartCents 0 is NOT MEASURED
    //   filter        a note starts OPEN (about 330 Hz on the low C-sharp) and closes over a second: its 3rd harmonic is
    //                 loudest 150-200 ms in, its 2nd at 300 ms, and the low tone itself keeps GROWING to 0.8 s (28 dB
    //                 under the 2nd early, 10 dB late). A high-pass travelling with the low-pass (bandLow) was added for
    //                 that; the search kept only a little of it (0.106, worth 0.14 dB of the score: 5.97 with, 6.11
    //                 without). Most of the growth is the filter closing over the octave. It follows the keyboard: the
    //                 F-sharp's table is the C-sharp's a fourth up (follow stopped at the search's limit, 1.2).
    //                 A held note's filter also sinks slowly under rest (sinkOct 0.22 octaves, sinkMs 648): the search
    //                 kept a little of it (5.90 with, 5.97 without). STILL OFF: after 0.65 s the record's 2nd and 4th
    //                 harmonics are 3-6 dB under the synth's and its 3rd 3 dB. Those are the upper oscillator's (the 2nd
    //                 and 4th of the low tone are its 1st and 2nd), so the record's upper oscillator fades against the
    //                 lower one on a long note. A filter that sinks further does not fix that
    //   the "creep"   a held note reads 10 cents flat at first and 30-40 cents sharper by 0.8 s. The filter closing across
    //                 the harmonics does that by itself (the synth's render reads +4 to +28 on the same tool), so no
    //                 pitch envelope was added
    //   loudness      a note swells on over about 0.2 s, sags as the filter closes, and stops in about 40 ms
    //   slides        the long slides are straight lines, played by hand: 20 keys a second on the slow fall at 5.2 s,
    //                 55 on the big climb at 4.6 s. Only notes played joined-up slide (glideHeld), at a steady speed
    //                 (glideRate 50 = velocity 96), and a joined-up note's VELOCITY sets that slide's speed (glideTouch:
    //                 every 32 up doubles it). tools/slide_notes.py writes each slide's velocity from the record
    //   tuning        the bass sits 30 cents ABOVE the record's own clavinets (which are at concert pitch): the row is in
    //                 tune, and Tune at +30 plays along with the record
    // The numbers are the row tools/fit_long.py found closest to the record's long C-sharp and F-sharp (29 and 8 notes):
    // 5.90 dB by its measure, where the record's odd notes are 5.66 from its even ones and the Holy Ghost row is 10.50.
    // The intro's whole line played on it (tools/passage_bands.py, 29 notes, note by note): 10.5 dB from the record,
    // where Holy Ghost on the same notes is 15.7 and this sound half a beat late is 22.2; within HALF a key of the
    // record's pitch 92% of the time (tools/pitch_vs_record.py; half a beat late 58%, one key up 4%).
    // Velocity does not change loudness or brightness (touch 0: a Moog has none); it is the slide's speed.
    // GUESSES, not measured: apartCents, bendKeys (a full pitch wheel = an octave).
    {"maybeyourbaby", "Maybe Your Baby", "A sliding Moog bass",
     1.0f, 0.0f, 0.5f, 7.54f, 0.851f, 0.0f,
     59.7f, 59.7f, 288.7f, 0.321f, 18.6f, 280.8f, 1.2f, 0.0f,
     123.8f, 30.0f, 2.98f, 976.0f,
     0.0f, 0.0f, 0.0f,
     1.0f, 70.3f, 1.0f,
     1.0f, 0.106f, 50.0f, 12.0f,
     1.0f, 0.217f, 648.0f},
    // ---- PANIC!!! (Paris Texas, MID AIR, 2023): the buzzing synth the song opens on, alone for its first three bars.
    // His ask, 2026-11-25: "can yoiu make this plugin for this synth" ... "The intro sound". Measured from YouTube's
    // official audio ("Paris Texas - Topic"; README.md "PANIC!!!" has every reading with its tool and control). In short:
    //   the riff      one bar at 120 BPM, eight steps: D, D#, F, D, D#, F, G, D (keys 38, 39, 41, 38, 39, 41, 43, 38),
    //                 the 2nd step 30 ms late, the 5th 30 ms early and the 7th 53 ms early, the same in every bar (within
    //                 11 ms). In tune: tools/panic_tuning.py reads the record 4 cents ABOVE this row played with Tune at 0
    //                 (-4 against -8; the reader's own lean, from the oscillators standing apart), and Tune -20 reads 20 lower
    //   oscillators   every harmonic of the low tone, the even ones strong: the LOWER oscillator is the note (as on the
    //                 other two rows), a buzzy sawtooth with a quarter square in it; the one an octave up is a pulse
    //                 (about 25% wide) mixed with a sawtooth, 10.9 dB under it, 12 cents apart
    //   filter        each note opens with a hard bright click (the filter thrown wide open in about 7 ms) and its top end
    //                 dies over about a quarter of a second; hardly any resonance; it follows the keyboard. It rests at
    //                 41 Hz, the lowest the list allows (the search wanted it lower still: each note goes dark after its click)
    //   out           half Drive, then a fixed cut of 10 dB at 1.83 kHz (dipHz/dipDb/dipQ, added for this row): the record's
    //                 1-2.5 kHz is that much weaker than a sawtooth's. The low cut is only 16 Hz: the record's low end is full,
    //                 so Weight gives back only about 1 dB (its floor is half this row's cut)
    // The numbers are the row tools/panic_fit.py found closest to the record's bars 1 and 3, scored on bar 2, which the
    // search never saw: harmonics 4.40 dB, the top-end bands 4.18, where the record's bars 1+3 are 4.75 and 3.27 from its
    // bar 2. Wrong sounds on bar 2: Holy Ghost 13.95, Maybe Your Baby 14.77 (this row 6.81, the row before the cut 8.70).
    // Still off (bars 1+3): 160-400 Hz up to 5 dB too strong late in a note, 400 Hz-2.5 kHz 2-4 dB short at a note's
    // start, 6-12 kHz 3-5 dB short 50-90 ms in.
    // GUESSES, not measured: onMs, offMs (every note runs into the next, so neither shows), touch, sag 0. trimDb puts it
    // half-way between the other two rows' loudness (tools/panic_loud.py: -13.3 LUFS).
    {"panic", "PANIC!!!", "The buzzing intro synth",
     0.591f, 0.317f, 0.247f, 10.92f, 0.248f, 12.29f,
     41.0f, 41.0f, 12558.0f, 0.0739f, 7.42f, 287.5f, 1.1675f, 0.0f,
     3.0f, 25.0f, 0.0f, 300.0f,
     85.0f, 1.0f, 0.3f,
     0.434f, 15.94f, -1.5f,
     1.0f, 0.0f, 0.0f, 2.0f,
     0.0f, 0.0f, 1000.0f,
     1831.0f, -10.33f, 1.043f},
#ifdef SB_FOURTH_SOUND_CONTROL   // the window check's failing control: a fourth sound (Holy Ghost's numbers) must push the
                                 // starting points onto the FROST plate and turn tools/hosttest's "above the FROST plate" red
    {"control4", "Control", "A fourth sound",
     1.0f, 0.0f, 0.5f, 1.1f, 0.0f, 3.7f,
     280.0f, 400.0f, 1700.0f, 0.27f, 136.0f, 180.0f, 0.3f, 0.0f,
     60.0f, 25.0f, 0.0f, 300.0f,
     0.0f, 1.0f, 0.3f,
     0.36f, 78.0f, -2.5f},
#endif
};
inline constexpr int kNumSounds = (int)(sizeof kSounds / sizeof *kSounds);

// WHAT A KNOB MEANS, each in one place: the engine reads these, and so does the window's picture of the filter.
// Peak -> the filter's resonance 0..1: the knob at 0 is none, at 1 the sound's own, at 2 just short of whistling
inline float peakOf(const Sound &s, float knob) {
#ifdef SB_DEAD_KNOB_CONTROL   // the knob check's failing control: Peak stops moving at 150%
    knob = std::min(1.5f, knob);
#endif
    // (from none, through the sound's own at 1, to 0.94 at 2: a straight line either side, so every part of the knob moves)
    knob = std::min(2.0f, std::max(0.0f, knob));
    return knob <= 1 ? s.peak * knob : s.peak + (0.94f - s.peak) * (knob - 1);
}
// Cutoff -> where the filter rests, Hz: the knob is in OCTAVES either side of the sound's own (-2 .. +2), so every part
// of its travel moves the sound as far (as a plain multiple its top quarter did little, which the knob check showed)
inline double restOf(const Sound &s, float knob) { return (double)s.restHz * std::pow(2.0, (double)std::min(2.0f, std::max(-2.0f, knob))); }
// Fall and Release -> a time: the knob is in octaves either side of the sound's own (each step up doubles it)
inline double timesOf(float knob, float lo, float hi) { return std::pow(2.0, (double)std::min(hi, std::max(lo, knob))); }
// Sweep -> where a new note throws it, Hz: the knob stretches the distance between rest and open (0 = it never moves)
inline double openOf(const Sound &s, float cutoffKnob, float sweepKnob) {
    return restOf(s, cutoffKnob) * std::pow((double)s.openHz / s.restHz, (double)std::min(3.0f, std::max(0.0f, sweepKnob)));
}
// ... and where a note starts from, Hz, stretched by the same knob (at or under rest)
inline double startOf(const Sound &s, float cutoffKnob, float sweepKnob) {
    return restOf(s, cutoffKnob) * std::pow((double)std::min(s.startHz, s.restHz) / s.restHz, (double)std::min(3.0f, std::max(0.0f, sweepKnob)));
}

}  // namespace fsyn
