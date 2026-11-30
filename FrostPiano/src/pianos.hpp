// FROST PIANO: the pianos it can be. Data only: one row per piano, read by src/piano.hpp (the strings) and the window.
// His ask, 2026-11-23: "make a synth that copies this piano sound this will be the first piano we make we will make many
// more so set the plugin up for many pianos in the future like our accoustic guitar thing".
//
// A NEW PIANO IS ONE ROW HERE, appended at the end (a saved project keeps its piano by its place in this list, so a row
// is never moved or removed; `id` never changes either). Nothing else in the plugin names a piano: the engine, the
// window's shelf and the tests all read this table. How a row's numbers are found is in README.md "Adding a piano":
// measure the recording (tools/measure.py), let tools/fit.py set the case's bands against it, then listen.
#pragma once

namespace piano {

// one band of the case's tone: a peak or dip of `db` at `hz`, `q` wide
struct Band { float hz, db, q; };
enum { kBands = 8 };

// ---- an ORGAN's registration (src/organ.hpp plays it): a row that names one is a tonewheel organ, not strings.
// Added 2026-11-24 for "Green Onions" (his words: "make a organ kit in another session as a plugin into our piano plugin").
struct Registration {
    unsigned char bars[9];   // the nine drawbars, 0..8, left to right: 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1'
    int perc;                // percussion: 0 off, 2 the second harmonic (4'), 3 the third (2 2/3')
    bool percSoft, percFast; // its volume (soft: 6 dB down) and decay (fast: 1 s to fall 60 dB, slow 4 s)
    float click;             // the key contacts' click, 0 none ... 1 a worn organ's
    int leslie;              // 0 the organ's own speaker, 1 a Leslie 122 on slow (chorale), 2 on fast (tremolo); the mod wheel
                             // (CC 1) switches a Leslie between them
    float leslieDrive;       // the Leslie's own tube amp, the Rotary Speaker's Drive knob (0..100)
};

// ---- a CLAVINET's own numbers (src/clav.hpp plays it): a row that names one is a Hohner Clavinet, not a piano.
// Added 2026-11-25 for "Maybe Your Baby" (his words: "can you model the bass and the piano ... in our plugins"; the
// record's "piano" is Stevie Wonder's Clavinet). On a Clavinet a key's tangent presses a string onto an anvil and that
// IS the note: the string sounds from the anvil to the bridge, two pickups hear it, and when the key is let go the yarn
// woven round the string's other end stops it at once.
struct Clavinet {
    // THE TWO PICKUPS: where each sits along the sounding string, as a share of its length from the bridge, and how
    // much of each is heard. A pickup at 1/7 of the string cannot hear its 7th harmonic (nor the 14th, 21st ...): that is
    // the hollow, nasal Clavinet tone. Both levels the same sign: the two in phase (the D rocker with A); opposite
    // signs: out of phase, thin and biting (D with B); one of them 0: a single pickup (C with A or B).
    float placeA, placeB, levelA, levelB;
    // THE FOUR TONE ROCKERS, 0 up (its band gone) ... 1 down (its band whole): BRILLIANT above 5 kHz, TREBLE 1.8 to
    // 5 kHz, MEDIUM 500 Hz to 1.8 kHz, SOFT below 500 Hz. Those pitches are a guide, not read off a schematic.
    float brilliant, treble, medium, soft;
    float tip;            // the tangent's rubber tip: 0 new and soft ... 1 worn hard (a shorter, brighter strike)
    float thunk;          // the knock of the tangent on its anvil, heard through the pickups, 0..1
    float ringLow, ringHigh;   // seconds for a HELD note to fall 60 dB, at F1 and at E6
    float topRing;        // how long the sound at 3 kHz rings, as a share of the note's own time (0.1 dull ... 1 as long)
    float mute;           // the mute slider: 0 off ... 1 full on (the strings are damped at the bridge too: short plucks)
    float letGoMs;        // the yarn: milliseconds for a let-go note to fall 60 dB
    float cluck;          // the sound of the tangent leaving the string when a key is let go, 0..1
    // A SECOND TAKE of the same part, as records of the time were made (the part played again on another track):
    // every key sounds twice, the second this many cents sharp, up to this many ms late, this many dB under the first
    float secondCents, secondMs, secondDb;   // secondDb <= -60: no second take
    // THE TWO SIDES: with splitHz over 0 the body (below it) leans to the right and the bite (above it) to the left,
    // through one first-order crossover; the left side upside down and splitUs microseconds late. splitDepth says how
    // far they are parted: 1 the body only on the right and the bite only on the left, 0.5 each side keeps half of the
    // other's, 0 (or splitHz 0) the Clavinet in the middle.
    float splitHz, splitUs, splitDepth;
};

// ---- THE TABS AND THE MUTE SLIDER, as he plays them (his pick 2026-11-25: "Make them work"). Left to right on the
// panel: BRILLIANT, TREBLE, MEDIUM, SOFT (the four tone rockers), then A/B and C/D (the two pickup rockers). A tab is
// DOWN or UP. The plugin's knobs say only whether each tab is FLIPPED from where the row has it (0 as the row, 1 the
// other way), and how much mute the slider ADDS to the row's: so with every knob at its start the Clavinet is exactly
// the row (the fitted sound), and an older project, which has none of these knobs, opens the same.
enum { kTabBrilliant = 0, kTabTreble, kTabMedium, kTabSoft, kTabAB, kTabCD, kTabs };
// Where each tab stands on this Clavinet: a tone rocker is down when its band is more than half there; A/B is down (B)
// when the two pickups are out of phase, or when B is the one pickup heard; C/D is down (D) when both are heard.
inline void tabsDown(const Clavinet &c, bool down[kTabs]) {
    down[kTabBrilliant] = c.brilliant > 0.5f; down[kTabTreble] = c.treble > 0.5f; down[kTabMedium] = c.medium > 0.5f; down[kTabSoft] = c.soft > 0.5f;
    down[kTabAB] = c.levelA * c.levelB < 0 || (c.levelA == 0 && c.levelB != 0);
    down[kTabCD] = c.levelA != 0 && c.levelB != 0;
}
// The Clavinet the tabs make of a row. A flipped tone rocker is all the way the other way (a real rocker has no middle:
// the row's in-between values are a fit). The pickups after a flipped pickup tab:
//   C/D down (D): both pickups; A/B up (A) in phase, A/B down (B) the lower one turned over, out of phase (thin, biting)
//   C/D up (C):   one pickup alone; A/B up pickup A, down pickup B, at the louder of the row's two levels (a guess: one
//                 pickup alone is not made quieter than the pair's leading one)
// A pickup the row leaves at 0 gets the other's level when a tab brings it in. mute: added to the row's, 0..1.
inline Clavinet withTabs(const Clavinet &c, const float flip[kTabs], float mute) {
    Clavinet o = c;
#ifndef CLAV_TABS_DEAD_CONTROL   // (the tab checks' failing control: the tabs and the slider do nothing)
    float *band[4] = {&o.brilliant, &o.treble, &o.medium, &o.soft};
    for (int i = 0; i < 4; i++) if (flip[i] > 0.5f) *band[i] = *band[i] > 0.5f ? 0.0f : 1.0f;
    if (flip[kTabAB] > 0.5f || flip[kTabCD] > 0.5f) {
        bool d[kTabs]; tabsDown(c, d);
        const bool b = d[kTabAB] != (flip[kTabAB] > 0.5f), both = d[kTabCD] != (flip[kTabCD] > 0.5f);
        float a = c.levelA < 0 ? -c.levelA : c.levelA, bb = c.levelB < 0 ? -c.levelB : c.levelB;
        if (a == 0) a = bb;
        if (bb == 0) bb = a;
        const float one = a > bb ? a : bb;
        if (both) { o.levelA = a; o.levelB = b ? -bb : bb; }
        else if (b) { o.levelA = 0; o.levelB = one; }
        else { o.levelA = one; o.levelB = 0; }
    }
    const float m = c.mute + mute; o.mute = m < 0 ? 0 : m > 1 ? 1 : m;
#else
    (void)flip; (void)mute;
#endif
    return o;
}

struct Piano {
    const char *id;       // never change it
    const char *name;     // what the window calls it
    const char *about;    // one line: what it is and what it was measured from
    // ---- the strings
    float unisonCents;    // how far a note's outer strings sit from its middle one (0: a tuned piano; 14: a saloon piano)
    float driftCents;     // how far each whole key has wandered from true pitch (every key its own, fixed by `seed`)
    unsigned seed;        // which way each key and string wandered
    float stretch;        // stiffness of the strings: 0 none (every overtone exact), 1 a real upright's
    // ---- the hammer
    float hardness;       // 0 soft new felt ... 1 hard old felt (a shorter, brighter blow)
    float strike;         // where along the string the hammer lands (1/8 = 0.125)
    float knock;          // how much of the hammer's knock comes through the case, 0..1
    // ---- how long a note rings: seconds for it to fall 60 dB, held, at A0, C4 and C8
    float ringLow, ringMid, ringHigh;
    float highLoss;       // how much sooner the overtones die than the note itself, 0..1
    // ---- the case
    float lowCut, highCut;   // Hz: below and above these the case gives nothing
    Band band[kBands];       // its tone between them (unused rows: db 0)
    float drive;             // how hard the sound is pushed into the old speaker / tape, 0 clean
    float width;             // how far apart a key's strings sit left to right: 0 mono, 1 wide, over 1.6 the outer two hard left and right
    // ---- the room it stands in (the booth's own reverb, FrostBoothFX/src/boothfx.hpp: its 0..1 knobs)
    float roomSize, roomDecay, roomDamp, roomMix;
    float trimDb;            // so every piano is as loud as the others with Volume at 0
    const char *art;         // which piano the window draws (au/PianoView.mm: a name it knows, else the plain upright)
    // ---- a RECORDED piano (src/recorded.hpp): real notes instead of modelled strings. Its folder under ~/Music/FL Samples
    // and the .sfz map in it; nullptr for a piano made of strings. A recorded piano uses the row's unisonCents and
    // driftCents (each note is played as up to three copies, set that far apart), its ring times (a shorter ring than the
    // recorded piano had; 0 leaves the recording's own), hardness (which loudness of recording a blow picks), the case,
    // the drive, the width and the room. stretch, strike, knock and highLoss are the real piano's own and are not used.
    const char *recorded = nullptr;
    const char *map = nullptr;
    // ---- the dampers: seconds for a let-go note to fall 60 dB. A piano in good order: a quarter second. Ghost Town: 3,
    // dampers that barely work (see its row). The Release knob multiplies it.
    float release = 0.25f;
    // ---- BOTH at once, for a recorded piano only: how loud the modelled strings sound UNDER the recording (0 none, 1 as
    // loud as a strings piano). The recording gives the hammer and the wood, the strings give a ring that holds: a small
    // upright's own notes drop 35 to 55 dB in their first second, and the video's piano holds at 15 to 20. With it the row's
    // stretch and highLoss are used after all (by the strings); the strings' hammer is soft, the recording has the blow.
    float strings = 0;
    // ---- the AIR (added after he compared it with the video: "the actual recording i feel has more air"; measured with
    // tools/air.py, the video had 10 dB more of everything above 6 kHz, and its sound sagged far less between strikes)
    float air = 0;        // dB of lift above 6 kHz, in the case
    float squeeze = 0;    // 0 none ... 1 squeezed like a finished record (the suite's own compressor, GLUE): quiet moments
                          // come up and strikes poke out less
    float sides = 1;      // how far the difference between left and right is turned up (1 as it is): the piano's own
                          // width, which the Width knob then multiplies
    // ---- an ORGAN (src/organ.hpp): its registration, nullptr for a piano. An organ row uses its case (cuts, bands, air),
    // drive, width, room, squeeze and trim; the strings', hammer's and ring's numbers are not used (keep them sane: the
    // tests read every row). It ignores velocity (a Hammond has none), Out of tune (its wheels are geared in tune), Ring,
    // Release and Touch; Hammer is its key click.
    const Registration *organ = nullptr;
    // ---- a CLAVINET (src/clav.hpp): its own numbers, nullptr for a piano. A Clavinet row uses its case (cuts, bands,
    // air), drive, width, sides, room, squeeze and trim; the piano's strings', hammer's and ring's numbers are not used
    // (keep them sane: the tests read every row). Its knobs: Hammer is the tangent's tip, Out of tune the second take's
    // distance, Ring and Release the held and let-go times, Touch the velocity.
    const Clavinet *clav = nullptr;
};

// ---- GREEN ONIONS (Booker T. & the M.G.'s, 1962): a Hammond M-3, the sources say the first four drawbars out, no percussion on the
// theme, no vibrato, NO LESLIE: the organ's own speaker. Sources (read 2026-11-24): Sound On Sound "The History Of The
// Hammond" (Booker T. "used the same setting" as Jimmy Smith's first three drawbars "but with the fourth drawbar pulled
// out too"); Joe Glossop, MusicGurus "Green Onions" lesson (first four drawbars, the bass one a little back in, no
// percussion and no vibrato on the theme, a soft third percussion for the lead lines, "didn't use a Leslie"); Wikipedia's
// list of Hammond players (an M-3 on "Green Onions"). No source gives the bars as numbers.
// MEASURED against the record (2026-11-24, his "the organ does not sound quite like the one in green onions"): the
// official audio (reference/green-onions-record.m4a), the intro's organ between the snare hits, sixth-octave bands
// 300 Hz-2.5 kHz, against this row playing the lesson's own right hand. My first reading, 6888 00000, was 12-13 dB
// short at 850-950 Hz (shape error 6.8 dB): the record's organ has its 3rd and 4th harmonics, so 2 2/3' and 2' are
// out too, or its M-3's amp and the tape make them. Every 0/2/4/6/8 setting was searched; 86 8862 000 fits best
// (3.2 dB), and beats 6888 on two later stretches as well (7.1 against 9.3 dB, 6.0 against 8.4); 888 000 000 is worse
// than both everywhere. The 16' is barely measured (the bass guitar sits under 300 Hz).
inline constexpr Registration kGreenOnions = {{8, 6, 8, 8, 6, 2, 0, 0, 0}, 0, true, true, 0.5f, 0, 20};
// ---- A B-3 AND A LESLIE: Jimmy Smith's setting by the same Sound On Sound article ("the first three drawbars and ...
// the percussion switches for soft volume, third harmonic and fast decay") through the suite's own Leslie 122 on slow.
inline constexpr Registration kSoulOrgan = {{8, 8, 8, 0, 0, 0, 0, 0, 0}, 3, true, true, 0.6f, 1, 30};

// ---- MAYBE YOUR BABY (Stevie Wonder, Talking Book, 1972; the credits: Wonder on Hohner Clavinet, drums and Moog bass,
// Ray Parker Jr. on guitar). The record has no piano: its keys are the Clavinet. README "The clavinet" has every reading
// with its tool and control. In short, from the official audio's first 21 s (no voice yet) with the keys split out by
// machine, read only where the Clavinet's own left-right mark carries the sound (tools/clav_sides.py):
//   two takes     every chord tone is there twice, the second 10 to 14 cents sharp (B3 at 246.6 and 249.0 Hz, D#4 at
//                 311.1 and 313.4, F#4 at 369.4 and 372.1)                                          -> secondCents 12
//   the two sides the same playing on both sides, the left 60 to 170 degrees behind and upside down; below 1 kHz it
//                 leans right (8 dB at 250 Hz), above 1.5 kHz left (3 dB at 2 kHz)                   -> splitHz, splitDepth, splitUs
//   the rest      the row tools/clav_fit.py found closest by tools/clav_match.py (tone in third-octaves, the strike's
//                 shape, the let-go time, the sides): 2.3 against the stretch it was fitted on, where the record's next
//                 stretch (21-43 s) is 3.8 from that one by the same reading; 4.2 against that next stretch, which the
//                 search never saw; a real upright playing the same notes reads 12.5.
// PINNED AT THE SEARCH'S LIMITS, so not found, only bounded: ringLow (12 s: the record's held chords barely fall), secondMs
// (45: the record's strike comes up over 60 ms), tip (0: the softest strike), brilliant (1).
// GUESSES, not measured: the pickups' places and the rockers are whatever made the TONE reading small, not a reading of
// which rockers were down in 1972; the mute (off); the room (a trace). The record's Clavinet cannot be heard alone
// anywhere, so its hammer and its let-go cluck are heard only through the mix.
inline constexpr Clavinet kMaybeYourBaby = {
    0.43f, 0.24f, 1.0f, 0.32f,        // both pickups, in phase
    1.0f, 0.27f, 0.70f, 0.12f,        // brilliant down, medium most of the way, treble and soft nearly up
    0.0f, 0.33f,                      // a soft tip, some knock
    12.0f, 3.9f, 0.73f,               // held notes ring long, the top nearly as long
    0.0f, 88.0f, 0.16f,               // no mute; the yarn stops a note in about 90 ms; a small cluck
    12.0f, 45.0f, -0.3f,              // the second take: 12 cents sharp, up to 45 ms late, as loud as the first
    1480.0f, 83.0f, 0.5f};            // body right, bite left, half parted

// ---- GHOST TOWN: the haunted saloon piano. Measured from the 36 s "Ghost Town Piano" recording he sent
// (reference/ghost-town-piano.wav; README.md has every number and how it was read):
//   strings   a note's energy sits in peaks 10 to 20 cents apart                      -> unisonCents 14, driftCents 5
//   ring      after a strike the sound falls 20 dB/s (octave 2), 15 (3), 20 (4), 22    -> ringLow 4.0, ringMid 3.2, ringHigh 2.2,
//             (5), WHETHER OR NOT THE KEY IS STILL DOWN: its dampers barely work.        release 3.0
//             (Read with the second, piano-specific transcription. The first build read
//             2 to 3.3 s off a bad transcription AND dropped a damper at every key-up:
//             his ear caught it, "ringing out chords get cut". On our own renders the
//             same reading gave 27 to 48 dB/s before this, the control that shows it.)
//   tone      250-1000 Hz carries it; 2-4 kHz is 12 dB down, 4-8 kHz 22 dB down,     -> highCut 7500, and band[] set by
//             and next to nothing above 8 kHz                                            tools/fit.py --limit 12 with the
//                                                                                        soundboard in (worst step 6.7 dB
//                                                                                        off, average 2.6: not CLOSE)
//   width     left and right agree 0.49 (1 = mono)                                    -> width 1.55, roomMix 0.35 (0.59)
// Not measured (the recording never lets one note ring alone): the hammer, the knock and the room's size. hardness 0.9
// and highLoss 0.4 are the pair that let the bands above stay small; nobody has listened yet, so they are his to judge.
inline constexpr Piano kPianos[] = {
    {"ghost-town", "Ghost Town Strings", "The saloon piano made of modelled strings, no recordings",
     14.0f, 5.0f, 1887u, 1.0f,
     0.9f, 0.125f, 0.0f,          // knock 0: he heard it with and without, "5 [without] is better"
     4.0f, 3.2f, 2.2f, 0.4f,
     70.0f, 7500.0f,
     {{100, 5.3f, 1.2f}, {180, -2.9f, 1.2f}, {320, 0.7f, 1.2f}, {560, 3.4f, 1.2f}, {1000, -6.8f, 1.2f}, {1800, 6.0f, 1.2f}, {3200, 12.0f, 1.2f}, {5600, 12.0f, 1.2f}},
     0.25f, 1.55f,
     0.35f, 0.38f, 0.45f, 0.35f,
     3.0f, "saloon", nullptr, nullptr, 3.0f},
    // ---- GHOST TOWN on a REAL UPRIGHT (his verdict on the strings-only one, 2026-11-23: "not even close it needs to sound
    // more real ... it sounds very keyboardy"). The notes are Upright Piano KW, a Kawai upright recorded in a living room
    // (FreePats, CC0 public domain: a STAND-IN until a piano of his own is recorded). What makes it Ghost Town is the same
    // set of numbers measured from his clip: three copies of each note 14 cents apart, each key drifted 5, the ring cut to
    // the clip's 2 to 3.3 s, and the case bands tools/fit.py set against the clip with THIS piano playing.
    // BOTH TOGETHER, his pick by ear 2026-11-23 from three ("both together is right"): the upright's own notes drop 35 to
    // 55 dB in their first second, so alone its chords thin out ("ringing out chords get cut"); the strings alone hold but
    // are what he called keyboardy. strings 2.5 is where a strike then falls 21 to 24 dB/s on the clip's notes (the clip:
    // 15 to 22), read with tools/air.py's sibling measurement in README "The ring".
    {"ghost-town-upright", "Ghost Town", "A real upright's hammers with modelled strings ringing under them: the saloon piano",
     14.0f, 5.0f, 1887u, 1.0f,
     1.0f, 0.125f, 0.0f,
     4.0f, 3.2f, 2.2f, 0.4f,
     70.0f, 14000.0f,
     // tools/fit.py --limit 9 --row hardness=1.0, then the two lowest bands halved by hand: the fit wanted +16 dB at 100 Hz
     // and -13 at 180 to make ONE note (C3, struck 123 times in the clip) as heavy as the clip's, which would boom on
     // every other bass note. So this row is NOT CLOSE by the gate above 5 kHz and under 110 Hz, on purpose.
     {{100, 4.0f, 1.2f}, {180, -4.0f, 1.2f}, {320, 0.5f, 1.2f}, {560, 3.7f, 1.2f}, {1000, -3.1f, 1.2f}, {1800, 8.7f, 1.2f}, {3200, 9.0f, 1.2f}, {5600, 9.0f, 1.2f}},
     // THE AIR, his picks by ear the same evening, each first measured against the clip (tools/air.py, tools/stereo.py):
     //   drive 0     he heard the opened top end "clipping": the drive was a guess of mine, never measured, and is gone
     //   air 12      the clip has 10 dB more above 6 kHz than this upright (after: 6-9 kHz 4 dB under the clip, 9-16 level)
     //   the room    bigger and longer (0.5 / 0.5 / mix 0.45): the clip's sound sags 3 dB between strikes, ours sagged 4 to 7
     //   squeeze 0.8 the same reading, and its strikes poke out less
     //   sides 1.6   "could it be some kind of stereo effect?" It was: the clip's left and right differ at EVERY pitch, bass
     //               included, with no delay between them: two microphones on a piano. This pack is that too and was being
     //               read as mono. With its real two sides: side/mid -5 to -6 dB (clip -4 to -5). He then picked "3 (wider)".
     0.0f, 1.55f,
     0.5f, 0.5f, 0.45f, 0.45f,
     // trim -2: ten keys at full force peaked +0.6 dBFS at +4 (found 2026-11-23 while baking its notes for the Woodshed;
     // the full-force check had only ever been run on the first piano). Now -5.4, level with the strings piano's -5.2.
     -2.0f, "saloon", "3 Sample Packs/Upright Piano KW (FreePats, CC0)", "UprightPianoKW-20220221.sfz", 3.0f, 2.5f, 12.0f, 0.8f, 1.6f},
    // ---- the same real upright as it was recorded: in tune, nothing done to it but a little of its own room
    {"living-room-upright", "Living Room Upright", "A real Kawai upright in a living room, as it was recorded",
     0.0f, 0.0f, 7u, 0.0f,
     0.5f, 0.125f, 0.0f,
     0.0f, 0.0f, 0.0f, 0.0f,
     30.0f, 16000.0f,
     {{100, 0, 1.2f}, {180, 0, 1.2f}, {320, 0, 1.2f}, {560, 0, 1.2f}, {1000, 0, 1.2f}, {1800, 0, 1.2f}, {3200, 0, 1.2f}, {5600, 0, 1.2f}},
     0.0f, 1.0f,
     0.3f, 0.3f, 0.5f, 0.12f,
     -11.0f, "upright",   // trim -11: the same chord peaked +5.6 dBFS at 0 (its files are near full scale, and ten of them add)
      "3 Sample Packs/Upright Piano KW (FreePats, CC0)", "UprightPianoKW-20220221.sfz"},
    // ---- ORGANS (src/organ.hpp; the registrations above say where each setting comes from). The string numbers are
    // placeholders the organ does not read. The case is the M-3's own 12" speaker in its cabinet: CHOSEN, not measured
    // (no recording of the organ alone was in hand), a little body at 100-200 Hz and a speaker's top falling past 3 kHz.
    {"green-onions-organ", "Green Onions", "A Hammond M-3 on its own speaker, drawbars read off the record, no Leslie: Booker T., 1962",
     0.0f, 0.0f, 1u, 0.0f,
     0.5f, 0.125f, 0.0f,
     1.0f, 1.0f, 1.0f, 0.0f,
     45.0f, 7000.0f,
     {{100, 1.5f, 1.0f}, {180, 1.0f, 1.2f}, {320, 0, 1.2f}, {560, 0, 1.2f}, {1000, 0, 1.2f}, {1800, 1.5f, 1.2f}, {3200, -2.0f, 1.2f}, {5600, -4.0f, 1.2f}},
     0.15f, 1.0f,
     0.45f, 0.4f, 0.5f, 0.18f,
     // trim -3: ten keys at full force peaked -6.2 dBFS at 0; now about -9, a held three-note chord about -12
     -3.0f, "organ", nullptr, nullptr, 0.25f, 0.0f, 0.0f, 0.0f, 1.0f, &kGreenOnions},
    {"soul-organ", "B-3 and Leslie", "A Hammond B-3 with third percussion through a Leslie 122 on slow: the mod wheel turns it fast",
     0.0f, 0.0f, 2u, 0.0f,
     0.5f, 0.125f, 0.0f,
     1.0f, 1.0f, 1.0f, 0.0f,
     40.0f, 9000.0f,
     {{100, 0, 1.2f}, {180, 0, 1.2f}, {320, 0, 1.2f}, {560, 0, 1.2f}, {1000, 0, 1.2f}, {1800, 0, 1.2f}, {3200, 0, 1.2f}, {5600, 0, 1.2f}},
     0.0f, 1.0f,
     0.45f, 0.4f, 0.5f, 0.18f,
     // trim -11: ten keys at full force peaked +4.5 dBFS at 0 (the Leslie's own makeup, and the percussion on top)
     -11.0f, "organ", nullptr, nullptr, 0.25f, 0.0f, 0.0f, 0.0f, 1.0f, &kSoulOrgan},
    // ---- A CLAVINET (src/clav.hpp; kMaybeYourBaby above says where each number comes from). The string numbers are
    // placeholders the Clavinet does not read.
    {"maybe-your-baby-clav", "Maybe Your Baby", "A Hohner Clavinet, two takes, body right and bite left: Stevie Wonder, 1972",
     0.0f, 0.0f, 3u, 0.0f,
     0.5f, 0.125f, 0.0f,
     1.0f, 1.0f, 1.0f, 0.0f,
     92.0f, 5300.0f,                // the record's keys have next to nothing above 5 kHz, nor under 90 Hz (the fit)
     {{100, 0.7f, 1.2f}, {180, -2.8f, 1.2f}, {320, 5.3f, 1.2f}, {560, -0.6f, 1.2f}, {1000, -3.4f, 1.2f}, {1800, 3.7f, 1.2f}, {3200, -2.7f, 1.2f}, {5600, -6.0f, 1.2f}},
     0.11f, 1.0f,
     0.3f, 0.3f, 0.5f, 0.056f,
     // trim +2.5: ten keys at full force peaked -6.3 dBFS at 0 and a played phrase read 2 dB under the default piano's;
     // now about -3.8 and level with it
     2.5f, "clavinet", nullptr, nullptr, 0.25f, 0.0f, 0.0f, 0.0f, 1.0f, nullptr, &kMaybeYourBaby},
    // ---- THE BOOMER (2026-11-29, his words: "can you make a piano that sounds like the boomers piano" then "add it to the
    // piano plugin"): the low piano of Left 4 Dead 2's Boomer warning sting, which THE SPECIALS on the Woodshed teaches.
    // MEASURED from his copy of the game's own music (~/Music/FL Samples/9 Game Sounds/L4D2 Infected/<who>/Music/<who>
    // Music 01.wav; README "The Boomer" has every reading, its tool and its control). Nothing of the game is in the plugin:
    // these are numbers. What the game's piano is:
    //   one channel      left and right are the same file (alike 1.000)                      -> width 0.3, sides 0.15: a trace,
    //                                                                                             so Width still turns
    //   a stiff long bass the held E1 (41.02 Hz) has every harmonic to the 40th on a stiff     -> stretch 0.81 (reads 7.0e-5
    //                    string's curve, B = 7.5e-5 (a big piano's bass), and falls 24 dB          on the same reading), ringLow
    //                    from its strike to 4.5 s; 4-7 dB/s in each band under 1.2 kHz             4.6 (falls 24.1 dB)
    //   the tone         weak fundamentals, most of a bass note in its 5th-11th harmonics,   -> the case's bands and cuts below
    //                    little above 5 kHz once the strike is gone
    // HOW THE ROW WAS FOUND: a search over the row's numbers scored on the Boomer sample (tone, each strike, the ring, the
    // E1's harmonics, the stiffness, the brightness of each strike) AND on the tone of three other infected's clips of
    // the same game piano (Spitter, Charger, Hunter, read into notes by transkun), with two more held back (Smoker,
    // Jockey) that the search never saw. A first search on the Boomer alone fitted it closer (tone 3.3 dB) but read 10.8
    // dB off on the other clips: it had bent the case to five bass notes. This row: Boomer tone 5.0 dB, the held-back
    // clips 3.5 and 4.9 dB (Ghost Town as it is: 4.1 and 4.4).
    // BOUNDED, NOT FOUND: ringMid (8.8 s, near the search's top of 9), highLoss (0, its floor). GUESS: the trace of room.
    // THE DAMPERS, MEASURED: the game's keys come up about 4.0 s in, and from 4.1 to 4.85 s the sting falls 27.6 dB a
    // second (a line fitted to 20 ms steps); release 2.5 fell 25.5 there, 2.2 fell 28.8, so 2.35. tools/fit.py --check on
    // the Boomer clip: NOT CLOSE (worst 8.1 dB at 5.1 kHz, average 3.6); its own band fit got 7.7 / 2.9 but put the
    // five held-back clips 5.2 dB off against this row's 4.6, so these bands stay (the misses are the notes' own
    // harmonics at 160 and 200 Hz, finer than a band).
    // The recordings under it are Upright Piano KW (the same CC0 pack as Ghost Town), with the strings ringing under them.
    {"boomer", "Boomer", "The low piano of Left 4 Dead 2's Boomer warning: one channel, a long stiff bass",
     3.8f, 1.7f, 1887u, 0.81f,
     1.0f, 0.126f, 0.31f,
     4.6f, 8.8f, 2.9f, 0.0f,
     52.0f, 6340.0f,
     {{100, 6.9f, 1.2f}, {180, -7.7f, 1.2f}, {320, 4.4f, 1.2f}, {560, -0.5f, 1.2f}, {1000, 0.0f, 1.2f}, {1800, 7.4f, 1.2f}, {3200, 8.5f, 1.2f}, {5600, 5.7f, 1.2f}},
     0.0f, 0.3f,
     0.5f, 0.5f, 0.45f, 0.04f,
     // trim -4: ten keys at full force peaked -1.9 dBFS at 0 (one channel adds up louder than Ghost Town's two sides); now
     // about -5.9, Ghost Town -5.4
     -4.0f, "boomer", "3 Sample Packs/Upright Piano KW (FreePats, CC0)", "UprightPianoKW-20220221.sfz", 2.35f, 2.95f, 2.1f, 0.8f, 0.15f},
};
inline constexpr int kNumPianos = (int)(sizeof kPianos / sizeof *kPianos);
// the piano a new plugin opens on (a saved project names its own)
inline constexpr int kDefaultPiano = 1;

}  // namespace piano
