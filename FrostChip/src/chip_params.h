// FROST CHIP's controls, arpeggio patterns and factory sounds: one table read by the sound engine (chip.hpp), the
// Audio Unit (au/ChipAU.cpp), the drawn window (au/ChipView.mm) and the offline tools.
// New controls go at the END of the enum so a saved FL project keeps its values.
#pragma once
#include <cmath>
#include <algorithm>

enum {
    kcWave = 0,     // 0 pulse, 1 triangle, 2 saw, 3 noise, 4 FM, 5 Game Boy wave, 6 wave land, 7 sculpt, 8 SHAPES (smooth sine..saw, the cloud's)
    kcDuty,         // pulse width: 0 = 12.5%, 1 = 25%, 2 = 50%, 3 = 75%
    kcDutyCycle,    // Hz: steps the pulse width round and round (0 = stays put)
    kcAttack,       // ms
    kcDecay,        // ms, from full down to the sustain level
    kcSustain,      // % held while the key is down
    kcRelease,      // ms after the key comes up
    kcSlideFrom,    // semitones: the note starts this far off and slides in
    kcSlideTime,    // ms the slide takes
    kcSweep,        // semitones a second, for as long as the note lasts (+ up, - down)
    kcVibDepth,     // cents
    kcVibRate,      // Hz
    kcVibDelay,     // ms before the vibrato starts
    kcArp,          // pattern of fast notes played from one key (kArps)
    kcArpSpeed,     // notes a second
    kcArpLoop,      // on = round and round, off = once and hold the last
    kcNoiseLayer,   // % of noise mixed on top of the tone
    kcNoiseMetal,   // the short 93-step noise loop: a metallic buzz instead of a hiss
    kcCrunch,       // the console's limits: 16 volume steps and pitch that moves 60 times a second
    kcDetune,       // cents: a second copy of the tone, this far sharp
    kcEchoTime,     // ms
    kcEchoLevel,    // %
    kcLevel,        // %
    kcMono,         // one note at a time
    kcGlide,        // ms a mono note takes to reach the next key
    kcScene,        // the picture behind the name: 0 meadow, 1 fireside, 2 old map. Not part of a sound: loading a sound keeps it
    kcKit,          // drum kit: each key is its own drum (kChipKit), the way one noise channel played a whole kit
    kcArpSync,      // arp speed taken from the host's tempo: 0 free (the Arp speed control), else a note length (kChipArpPerBeat)
    kcView,         // how the picture draws the sound: 0 hills, 1 tunnel, 2 note city, 3 mountains of pitches, 4 orb. Not part of a sound, like kcScene
    kcFmAlgo,       // GENESIS FM (Wave 4): how the four operators feed each other (kChipFmAlgos), like the 16-bit console's FM chip
    kcFmRatioA,     // operator 1's pitch as a multiple of the note (kChipFmRatio), operator 1 also feeds back on itself
    kcFmRatioB,     // operator 2's
    kcFmRatioC,     // operator 3's (operator 4 is always the note)
    kcFmDepth,      // % how hard the modulators bend the carriers: brightness
    kcFmFeedback,   // 0..7 operator 1 modulating itself: 0 a pure tone, up to a buzzing saw and past it into grit
    kcFmFall,       // ms the brightness takes to fall to a quarter (0 = it stays bright): plucks, bells, brass
    kcWaveShape,    // GAME BOY WAVE (Wave 5): which 32-step 4-bit wave the wave channel plays, the last one is the one you draw
    // ---- 3D HANDS: ways to move the sound in 3D. Every axis is a control, so FL can record and draw it as automation.
    kcGrabTone,     // GRAB THE PICTURE, left-right: -100 round and soft .. 0 as it is .. +100 folded and gritty
    kcGrabBright,   // up-down: -100 dark and full .. +100 thin and bright (a tilt round 900 Hz)
    kcGrabSpace,    // the scroll wheel: % of the sound sent into a stone room's reverb
    kcRoomX,        // ROOM: where the sound stands round your head. -100 hard left .. +100 hard right
    kcRoomFront,    // -100 behind you .. +100 in front (it is muffled from behind; +50 is where it stands as it is)
    kcRoomHeight,   // -100 at the floor .. +100 at the ceiling
    kcRoomOrbit,    // the sound circles your head, once in this many bars, in time with the song (kChipCycleBeats)
    kcLandPlace,    // WAVE LAND (Wave 6): % across the land of waves, soft sine at 0 .. buzz at 100 (kChipLandRow)
    kcLandTilt,     // the path's tilt: its start and its end read different waves, -100..100
    kcLandTravel,   // the path travels back and forth over the land on its own, once in this many bars (kChipCycleBeats)
    kcLandSpan,     // % of the land the travel covers
    kcSculptDepth,  // SCULPT (Wave 7): % of the dents you made that count (0 = a smooth ball, a pure tone; 200 = twice as deep)
    kcSculptTilt,   // degrees the ball is tipped towards you; the sound is the ball's OUTLINE as you see it, so turning it changes it
    kcSculptSpin,   // degrees it is turned round
    kcShimmer,      // MAGIC: % of a big shining hall, its tail climbing an octave as it rings (part of the sound, unlike SPACE)
    kcSpread,       // MAGIC: % of a slow stereo chorus: the sound widens into a shimmering band either side of you
    kcKitOuts,      // DRUM KIT: each drum out of its own output (13 outputs: MAIN, then KICK..CRASH), to give each its own mixer track
    // ---- SHAPES (Wave 8): a few simple smooth shapes, bent the way a modern wavetable synth bends one. The main screen's cloud.
    kcShape,        // 0 SINE .. 100 TRIANGLE .. 200 SQUARE .. 300 SAW, melting from one into the next in between
    kcShapeBend,    // -100..100: squeezes the wave towards its start (+) or its end (-), the cycle keeps its length
    kcShapeSync,    // 0..100: the shape runs 1 to 8 times inside each cycle and restarts (hard sync): brighter, sharper
    // ---- DRUM KIT: which sound each kit drum plays (12, in kChipKit's order KICK..CRASH). 0 = the drum's own built-in sound,
    // 1.. = kChipKitSounds (a factory sound). Kept when a sound is loaded, like DRUM OUTS: it is how your kit is set up.
    kcKitSound,
    kcKitSoundLast = kcKitSound + 11,
    // ---- YOUR SOUND: a recording dropped on the window (a shotgun, a voice, a door), played on the keys the way Frost Chip
    // makes sound (src/bitify.hpp). Owner 2026-11-23: "you should be able to drag a sound into frost chip to 8 bitify it".
    kcDrop,         // on: the keys play the dropped sound (C4 = as recorded, each key a semitone), not the chip's waves
    kcDropNoise,    // % of Frost Chip's own noise in place of the recording, at the recording's loudness
    kcDropRate,     // Hz the recording is stepped at: lower = grittier (16000 near the real thing .. 2000 crunchy)
    kcDropMetal,    // the noise is the short metallic loop (a buzz) instead of a hiss
    kcNumParams
};

enum { ckKnob = 0, ckToggle, ckChoice };
struct ChipParamSpec { const char *name; float min, max, def; int kind; const char *unit; const char *choices[32]; };

#define CHIP_REST (-999)
struct ChipArp { const char *name; int n; int steps[16]; };
static const ChipArp kArps[] = {
    {"OFF", 1, {0}},
    {"OCTAVE", 2, {0, 12}},
    {"MAJOR", 3, {0, 4, 7}},
    {"MINOR", 3, {0, 3, 7}},
    {"MAJOR WIDE", 4, {0, 4, 7, 12}},
    {"MINOR WIDE", 4, {0, 3, 7, 12}},
    {"FIFTH", 2, {0, 7}},
    {"TWO UP", 2, {0, 5}},
    {"FANFARE", 7, {0, 4, 7, 12, 16, 19, 24}},
    {"CLIMB", 13, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}},
    {"TENSION", 16, {0, 3, 6, 9, 1, 4, 7, 10, 2, 5, 8, 11, 3, 6, 9, 12}},
    {"MYSTERY", 8, {0, 6, 3, 9, 5, 11, 8, 14}},
    {"SPARKLE", 8, {0, 7, 12, 19, 24, 19, 12, 7}},
    {"BEEPS", 2, {0, CHIP_REST}},
    {"STEPS DOWN", 10, {0, CHIP_REST, -2, CHIP_REST, -4, CHIP_REST, -5, CHIP_REST, -7, CHIP_REST}},
    {"FALL", 7, {12, 7, 4, 0, -5, -8, -12}},
    {"TRILL", 2, {0, 2}},
    {"HELD KEYS", 1, {0}},            // special: the one voice runs round whichever keys are held, low to high (a chip's chord). It stays number 17: projects save the number
    {"DIMINISHED", 4, {0, 3, 6, 9}},
    {"MINOR UP DOWN", 6, {0, 3, 7, 12, 7, 3}},
    {"BROKEN CHORD", 4, {0, 7, 12, 7}},
};
enum { kNumArps = sizeof(kArps) / sizeof(kArps[0]), kArpHeld = 17 };
// Arp match BPM: how many arp notes fit in one beat of the host's tempo for each choice (T = triplet); 0 = free running
static const float kChipArpPerBeat[8] = {0, 2, 3, 4, 6, 8, 12, 16};

// DRUM KIT SOUNDS: what any of the 12 kit drums can be swapped to (the DRUMS screen, controls kcKitSound..). Each is a
// factory sound named by its own name -- the factory sound owns it, so changing that sound changes the drum too -- with
// the family it is listed under and the loudness it sits at in the kit (the built-in drums sit at 0.5..1.0 the same way).
// Only APPEND to this list: a saved project keeps a drum's choice as its number.
#define CHIP_KIT_SOUNDS(X) \
    X("KICK", 0, 1.0f) X("CASTLE KICK", 0, 1.0f) X("FM KICK", 0, 1.0f) X("WAVE KICK", 0, 1.0f) X("JUNGLE KICK", 0, 1.0f) \
    X("SNARE", 1, 0.9f) X("CASTLE SNARE", 1, 0.9f) X("FM SNARE", 1, 0.9f) X("WAVE SNARE", 1, 0.9f) \
    X("HI-HAT", 2, 0.55f) X("TIGHT HAT", 2, 0.55f) X("OPEN HAT", 2, 0.55f) X("CRASH", 2, 0.7f) X("TAMBOURINE", 2, 0.6f) X("SHAKER", 2, 0.55f) \
    X("TOM", 3, 0.9f) X("FLOOR TOM", 3, 0.9f) X("FM TOM", 3, 0.9f) X("WAVE TOM", 3, 0.9f) X("TRIBAL TOM", 3, 0.9f) X("TIMPANI", 3, 0.9f) X("LOG DRUM", 3, 0.9f) \
    X("BONGO HIGH", 4, 0.85f) X("BONGO LOW", 4, 0.85f) X("CONGA", 4, 0.85f) \
    X("RIM CLICK", 5, 0.7f) X("WOOD BLOCK", 5, 0.7f) X("TIKI BLOCK", 5, 0.7f) X("BLIP PERC", 5, 0.7f)
struct ChipKitSound { const char *name; int family; float level; };
#define CHIP_KIT_ROW(n, f, l) {n, f, l},
#define CHIP_KIT_NAME(n, f, l) n,
static const ChipKitSound kChipKitSounds[] = { CHIP_KIT_SOUNDS(CHIP_KIT_ROW) };
enum { kNumKitSounds = sizeof(kChipKitSounds) / sizeof(kChipKitSounds[0]), kNumKitFamilies = 6 };
static const char *kChipKitFamilies[kNumKitFamilies] = {"KICKS", "SNARES", "HATS + CYMBALS", "TOMS", "HAND DRUMS", "CLICKS"};
#define CHIP_KIT_PARAM(label) {label, 0, kNumKitSounds, 0, ckChoice, "", {"BUILT-IN", CHIP_KIT_SOUNDS(CHIP_KIT_NAME)}}

static const ChipParamSpec kChipParams[kcNumParams] = {
    {"Wave", 0, 8, 0, ckChoice, "", {"PULSE", "TRIANGLE", "SAW", "NOISE", "GENESIS FM", "GAME BOY WAVE", "WAVE LAND", "SCULPT", "SHAPES"}},
    {"Pulse width", 0, 3, 2, ckChoice, "", {"12%", "25%", "50%", "75%"}},
    {"Width cycle", 0, 30, 0, ckKnob, "Hz", {}},
    {"Attack", 0, 500, 0, ckKnob, "ms", {}},
    {"Decay", 5, 4000, 300, ckKnob, "ms", {}},
    {"Sustain", 0, 100, 70, ckKnob, "%", {}},
    {"Release", 5, 3000, 60, ckKnob, "ms", {}},
    {"Slide from", -36, 36, 0, ckKnob, "st", {}},
    {"Slide time", 0, 1000, 80, ckKnob, "ms", {}},
    {"Sweep", -120, 120, 0, ckKnob, "st/s", {}},
    {"Vibrato", 0, 200, 0, ckKnob, "ct", {}},
    {"Vibrato rate", 1, 20, 6, ckKnob, "Hz", {}},
    {"Vibrato delay", 0, 1000, 150, ckKnob, "ms", {}},
    {"Arp", 0, kNumArps - 1, 0, ckChoice, "", {"OFF", "OCTAVE", "MAJOR", "MINOR", "MAJOR WIDE", "MINOR WIDE", "FIFTH", "TWO UP",
        "FANFARE", "CLIMB", "TENSION", "MYSTERY", "SPARKLE", "BEEPS", "STEPS DOWN", "FALL", "TRILL", "HELD KEYS", "DIMINISHED", "MINOR UP DOWN", "BROKEN CHORD"}},
    {"Arp speed", 2, 60, 20, ckKnob, "/s", {}},
    {"Arp loop", 0, 1, 1, ckToggle, "", {}},
    {"Noise layer", 0, 100, 0, ckKnob, "%", {}},
    {"Metal noise", 0, 1, 0, ckToggle, "", {}},
    {"Crunch", 0, 1, 1, ckToggle, "", {}},
    {"Detune", 0, 50, 0, ckKnob, "ct", {}},
    {"Echo time", 30, 600, 180, ckKnob, "ms", {}},
    {"Echo", 0, 100, 0, ckKnob, "%", {}},
    {"Level", 0, 100, 80, ckKnob, "%", {}},
    {"Mono", 0, 1, 0, ckToggle, "", {}},
    {"Glide", 0, 500, 0, ckKnob, "ms", {}},
    {"Scene", 0, 2, 0, ckChoice, "", {"MEADOW", "FIRESIDE", "OLD MAP"}},
    {"Drum kit", 0, 1, 0, ckToggle, "", {}},
    {"Arp match BPM", 0, 7, 0, ckChoice, "", {"FREE", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/32 T", "1/64"}},
    {"3D view", 0, 4, 0, ckChoice, "", {"HILLS", "TUNNEL RIDE", "NOTE CITY", "MOUNTAINS", "SPINNING ORB"}},
    {"FM algorithm", 0, 7, 4, ckChoice, "", {"STACK OF 4", "2 INTO STACK", "BRANCH IN", "PAIR + 1 IN", "TWO PAIRS", "ONE DRIVES 3", "PAIR + 2", "4 ORGAN PIPES"}},
    {"FM ratio 1", 0, 15, 1, ckChoice, "", {"1/2", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"}},
    {"FM ratio 2", 0, 15, 1, ckChoice, "", {"1/2", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"}},
    {"FM ratio 3", 0, 15, 2, ckChoice, "", {"1/2", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15"}},
    {"FM depth", 0, 100, 45, ckKnob, "%", {}},
    {"FM feedback", 0, 7, 4, ckChoice, "", {"0", "1", "2", "3", "4", "5", "6", "7"}},
    {"FM fall", 0, 3000, 400, ckKnob, "ms", {}},
    {"Wave shape", 0, 12, 0, ckChoice, "", {"SOFT SINE", "HALF SINE", "SAW", "TRIANGLE", "SQUARE", "THIN PULSE", "ORGAN", "BELL", "BASS HUMP", "BUZZ", "VOICE", "STEPS", "YOUR OWN"}},
    {"Grab tone", -100, 100, 0, ckKnob, "", {}},
    {"Grab bright", -100, 100, 0, ckKnob, "", {}},
    {"Grab space", 0, 100, 0, ckKnob, "%", {}},
    {"Room left right", -100, 100, 0, ckKnob, "", {}},
    {"Room front back", -100, 100, 50, ckKnob, "", {}},
    {"Room height", -100, 100, 0, ckKnob, "", {}},
    {"Room orbit", 0, 5, 0, ckChoice, "", {"OFF", "4 BARS", "2 BARS", "1 BAR", "1/2 BAR", "1 BEAT"}},
    {"Land place", 0, 100, 0, ckKnob, "%", {}},
    {"Land tilt", -100, 100, 0, ckKnob, "", {}},
    {"Land travel", 0, 6, 0, ckChoice, "", {"OFF", "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2 BAR", "1 BEAT"}},
    {"Land travel width", 0, 100, 40, ckKnob, "%", {}},
    {"Sculpt depth", 0, 200, 100, ckKnob, "%", {}},
    {"Sculpt tilt", -90, 90, 0, ckKnob, "deg", {}},
    {"Sculpt spin", 0, 360, 0, ckKnob, "deg", {}},
    {"Shimmer", 0, 100, 0, ckKnob, "%", {}},
    {"Spread", 0, 100, 0, ckKnob, "%", {}},
    {"Drum outs", 0, 1, 0, ckToggle, "", {}},
    {"Shape", 0, 300, 0, ckKnob, "", {}},
    {"Shape bend", -100, 100, 0, ckKnob, "", {}},
    {"Shape sync", 0, 100, 0, ckKnob, "%", {}},
    CHIP_KIT_PARAM("Kit kick sound"), CHIP_KIT_PARAM("Kit rim sound"), CHIP_KIT_PARAM("Kit snare sound"), CHIP_KIT_PARAM("Kit clap sound"),
    CHIP_KIT_PARAM("Kit tight snare sound"), CHIP_KIT_PARAM("Kit low tom sound"), CHIP_KIT_PARAM("Kit closed hat sound"), CHIP_KIT_PARAM("Kit mid tom sound"),
    CHIP_KIT_PARAM("Kit pedal hat sound"), CHIP_KIT_PARAM("Kit high tom sound"), CHIP_KIT_PARAM("Kit open hat sound"), CHIP_KIT_PARAM("Kit crash sound"),
    {"Your sound", 0, 1, 0, ckToggle, "", {}},
    {"Your sound noise", 0, 100, 50, ckKnob, "%", {}},
    {"Your sound step rate", 2000, 16000, 11025, ckKnob, "Hz", {}},
    {"Your sound metal", 0, 1, 0, ckToggle, "", {}},
};
static_assert(kNumKitSounds + 1 <= 32, "a kit drum's choices must fit ChipParamSpec::choices");
// SHAPES: the four simple shapes, each starting at 0 and rising like a sine, as a function of the phase 0..1
static inline double chipShapeBase(int s, double q) {
    switch (s) {
        case 1: return q < 0.25 ? 4 * q : (q < 0.75 ? 2 - 4 * q : 4 * q - 4);      // TRIANGLE
        case 2: return q < 0.5 ? 1.0 : -1.0;                                          // SQUARE
        case 3: return q < 0.5 ? 2 * q : 2 * q - 2;                                   // SAW (up, and down at the middle)
        default: return std::sin(6.283185307179586 * q);                             // SINE
    }
}
// one cycle of the SHAPES wave at phase p: the shape melted between its two neighbours, bent and synced. The engine
// builds its table from this and the window draws its cloud from it, so what you see is what plays.
static inline double chipShapeAt(double shape, double bend, double sync, double p) {
    const double s = std::max(0.0, std::min(1.0, sync / 100.0));
    double q = p * (1.0 + 7.0 * s); q -= std::floor(q);                                               // sync: the shape restarts up to 8 times a cycle
    double b = std::max(-1.0, std::min(1.0, bend / 100.0));
    if (b != 0) q = std::pow(q, std::pow(2.0, -2.0 * b));                                              // bend: squeeze it to one end
    double m = std::max(0.0, std::min(3.0, shape / 100.0)); int i = std::min(2, (int)m); double t = m - i;
    // ...faded in and out over the whole cycle as sync rises, so the note keeps its own pitch (at a whole number of
    // restarts it would otherwise simply be that many octaves up) and the cycle has no jump where it starts again
    const double win = (1 - s) + s * (0.5 - 0.5 * std::cos(6.283185307179586 * p));
    return win * (chipShapeBase(i, q) * (1 - t) + chipShapeBase(i + 1, q) * t);
}
// beats in one trip of the room's orbit (choice 1..5) and the land's travel (choice 1..6); 0 = off
static const float kChipOrbitBeats[6] = {0, 16, 8, 4, 2, 1};
static const float kChipTravelBeats[7] = {0, 32, 16, 8, 4, 2, 1};
// a control that is where you HOLD the sound, not part of it: loading a factory sound leaves it as it is
static inline bool chipKeptOnLoad(int p) { return p == kcScene || p == kcView || p == kcKitOuts || (p >= kcKitSound && p <= kcKitSoundLast) || (p >= kcGrabTone && p <= kcRoomOrbit); }   // DRUM OUTS is where the drums go in FL, not a sound

// GENESIS FM: the four operators. Op 1 always feeds back on itself; op 4 always plays the note. In each algorithm the
// carriers are the ones you hear, the rest only bend them. kChipFmCarriers is drawn by the window as the little diagram.
static inline double chipFmRatio(int i) { return i <= 0 ? 0.5 : (double)i; }
// for each algorithm: which operator each op feeds (a bit per target op 1..4; 0 = it is heard)
static const unsigned char kChipFmFeeds[8][4] = {
    {2, 4, 8, 0},       // 1>2>3>4
    {4, 4, 8, 0},       // 1>3, 2>3, 3>4
    {8, 4, 8, 0},       // 1>4, 2>3>4
    {2, 8, 8, 0},       // 1>2>4, 3>4
    {2, 0, 8, 0},       // 1>2, 3>4: two pairs
    {14, 0, 0, 0},      // 1 drives 2, 3 and 4
    {2, 0, 0, 0},       // 1>2, 3 and 4 alone
    {0, 0, 0, 0},       // all four heard
};
// GAME BOY WAVE: the wave channel plays 32 steps of 0..15 round and round. The built-in shapes (the last, YOUR OWN, is
// drawn in the window and saved with the project, not here).
enum { kChipWaveSteps = 32, kChipWaveShapes = 12, kChipWaveOwn = 12 };
static inline void chipWaveShape(int shape, unsigned char out[kChipWaveSteps]) {
    const double P = 6.283185307179586; double f[kChipWaveSteps];
    for (int k = 0; k < kChipWaveSteps; k++) {
        double t = (k + 0.5) / kChipWaveSteps, s = std::sin(P * t);
        switch (shape) {
            case 1: f[k] = s > 0 ? s : 0; break;
            case 2: f[k] = (double)k; break;
            case 3: f[k] = k < 16 ? k : 31 - k; break;
            case 4: f[k] = k < 16 ? 1 : 0; break;
            case 5: f[k] = k < 4 ? 1 : 0; break;
            case 6: f[k] = s + 0.5 * std::sin(2 * P * t) + 0.33 * std::sin(3 * P * t) + 0.2 * std::sin(4 * P * t); break;
            case 7: f[k] = s + 0.6 * std::sin(4 * P * t + 1) + 0.45 * std::sin(7 * P * t + 2); break;
            case 8: f[k] = s + 0.55 * std::sin(2 * P * t - 1.2); break;
            case 9: f[k] = k < 8 ? 1.0 - k / 16.0 : 0.25 * std::sin(5 * P * t); break;
            case 10: f[k] = s + 0.8 * std::sin(2 * P * t + 0.7) + 0.6 * std::sin(3 * P * t + 2.1) + 0.5 * std::sin(5 * P * t + 0.4); break;
            case 11: f[k] = k / 8; break;
            default: f[k] = s; break;
        }
    }
    double lo = f[0], hi = f[0]; for (double v : f) { lo = std::min(lo, v); hi = std::max(hi, v); }
    for (int k = 0; k < kChipWaveSteps; k++) out[k] = (unsigned char)std::lround(hi > lo ? 15.0 * (f[k] - lo) / (hi - lo) : 7);
}

// A factory sound: its name, the key and the time to hold it for when it is tried out (the window plays it when
// you click it), and the controls that differ from the defaults above as {control, value} pairs ended by {-1, 0}.
struct ChipPreset { const char *name; int group; int note; int holdMs; struct { int p; float v; } set[24]; };
enum { cgInstrument = 0, cgEffect = 1, cgLayer = 2, cgCastleLead = 3, cgCastleEffect = 4, cgCastleKeys = 5, cgCastleLow = 6,
       cgGenLead = 7, cgGenKeys = 8, cgGenLow = 9, cgGbLead = 10, cgGbKeys = 11, cgGbLow = 12,
       cgJungleLead = 13, cgJungleKeys = 14, cgJungleLow = 15 };
// the window's pages: ADVENTURE shows 0 and 1; CASTLE MUSIC shows 3 (leads), 5 (keys and chords) and 6 (bass and drums), a column each;
// CASTLE SOUNDS shows 4; GENESIS shows 7, 8, 9 and GAME BOY 10, 11, 12, a column each; the song layers (2) show on every page
static inline bool chipIsInstrument(int g) { return g == cgInstrument || g == cgCastleLead || g == cgCastleKeys || g == cgCastleLow || g >= cgGenLead; }

static const ChipPreset kChipPresets[] = {
    // ---- instruments: play tunes with these
    {"SQUARE LEAD", cgInstrument, 72, 500, {{kcVibDepth, 18}, {kcVibDelay, 220}, {kcDecay, 400}, {kcSustain, 75}, {-1, 0}}},
    {"THIN LEAD", cgInstrument, 72, 500, {{kcDuty, 0}, {kcVibDepth, 14}, {kcVibDelay, 250}, {kcSustain, 80}, {-1, 0}}},
    {"HOLLOW LEAD", cgInstrument, 72, 500, {{kcDuty, 1}, {kcDetune, 9}, {kcSustain, 75}, {kcEchoLevel, 22}, {kcEchoTime, 170}, {-1, 0}}},
    {"HERO LEAD", cgInstrument, 67, 600, {{kcDuty, 1}, {kcAttack, 8}, {kcVibDepth, 26}, {kcVibRate, 6.5f}, {kcVibDelay, 180}, {kcDecay, 900}, {kcSustain, 60}, {kcEchoLevel, 28}, {kcEchoTime, 210}, {-1, 0}}},
    {"WHISTLE", cgInstrument, 79, 700, {{kcWave, 1}, {kcAttack, 30}, {kcVibDepth, 35}, {kcVibRate, 5.5f}, {kcVibDelay, 120}, {kcSustain, 100}, {kcRelease, 120}, {kcSlideFrom, -1}, {kcSlideTime, 60}, {-1, 0}}},
    {"FOUNTAIN HARP", cgInstrument, 76, 300, {{kcDuty, 1}, {kcDecay, 450}, {kcSustain, 0}, {kcRelease, 300}, {kcEchoLevel, 45}, {kcEchoTime, 240}, {-1, 0}}},
    {"MUSIC BOX", cgInstrument, 84, 250, {{kcWave, 1}, {kcDecay, 600}, {kcSustain, 0}, {kcRelease, 400}, {kcArp, 1}, {kcArpSpeed, 30}, {kcArpLoop, 0}, {kcEchoLevel, 30}, {kcEchoTime, 300}, {-1, 0}}},
    {"CHIP ORGAN", cgInstrument, 60, 600, {{kcDutyCycle, 6}, {kcSustain, 100}, {kcDetune, 6}, {-1, 0}}},
    {"TRIANGLE BASS", cgInstrument, 36, 400, {{kcWave, 1}, {kcSustain, 100}, {kcRelease, 30}, {kcMono, 1}, {-1, 0}}},
    {"BUZZ BASS", cgInstrument, 36, 400, {{kcWave, 2}, {kcDecay, 250}, {kcSustain, 55}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SLIDE BASS", cgInstrument, 40, 400, {{kcDuty, 1}, {kcSustain, 80}, {kcMono, 1}, {kcGlide, 90}, {-1, 0}}},
    {"FAKE CHORD MAJOR", cgInstrument, 60, 700, {{kcArp, 2}, {kcArpSpeed, 30}, {kcSustain, 85}, {-1, 0}}},
    {"FAKE CHORD MINOR", cgInstrument, 60, 700, {{kcArp, 3}, {kcArpSpeed, 30}, {kcSustain, 85}, {-1, 0}}},
    {"OCTAVE SHIMMER", cgInstrument, 67, 600, {{kcDuty, 0}, {kcArp, 1}, {kcArpSpeed, 30}, {kcSustain, 80}, {kcEchoLevel, 25}, {-1, 0}}},
    {"KICK", cgInstrument, 48, 150, {{kcWave, 1}, {kcSlideFrom, 30}, {kcSlideTime, 45}, {kcDecay, 180}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"SNARE", cgInstrument, 74, 120, {{kcWave, 3}, {kcDecay, 140}, {kcSustain, 0}, {kcRelease, 90}, {kcSlideFrom, 6}, {kcSlideTime, 30}, {-1, 0}}},
    {"HI-HAT", cgInstrument, 100, 60, {{kcWave, 3}, {kcDecay, 45}, {kcSustain, 0}, {kcRelease, 30}, {-1, 0}}},
    {"TOM", cgInstrument, 55, 150, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 120}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 100}, {kcNoiseLayer, 12}, {-1, 0}}},
    // ---- sound effects: one key is the whole noise; higher and lower keys make bigger and smaller ones
    {"COIN", cgEffect, 83, 450, {{kcArp, 7}, {kcArpSpeed, 14}, {kcArpLoop, 0}, {kcDecay, 500}, {kcSustain, 0}, {kcRelease, 350}, {-1, 0}}},
    {"GEM", cgEffect, 88, 200, {{kcDuty, 0}, {kcArp, 1}, {kcArpSpeed, 24}, {kcArpLoop, 0}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 200}, {-1, 0}}},
    {"HEART", cgEffect, 79, 300, {{kcWave, 1}, {kcArp, 6}, {kcArpSpeed, 12}, {kcArpLoop, 0}, {kcDecay, 350}, {kcSustain, 0}, {kcRelease, 250}, {-1, 0}}},
    {"JUMP", cgEffect, 62, 180, {{kcDuty, 1}, {kcSweep, 70}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"SWORD SWING", cgEffect, 96, 120, {{kcWave, 3}, {kcSlideFrom, 14}, {kcSlideTime, 90}, {kcSweep, -60}, {kcDecay, 130}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"SWORD BEAM", cgEffect, 91, 350, {{kcDuty, 1}, {kcSweep, -55}, {kcVibDepth, 120}, {kcVibRate, 20}, {kcVibDelay, 0}, {kcDecay, 380}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"LASER", cgEffect, 96, 220, {{kcDuty, 0}, {kcSweep, -110}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 40}, {-1, 0}}},
    {"ENEMY HIT", cgEffect, 67, 140, {{kcDuty, 1}, {kcSlideFrom, 12}, {kcSlideTime, 70}, {kcNoiseLayer, 70}, {kcDecay, 150}, {kcSustain, 0}, {kcRelease, 50}, {-1, 0}}},
    {"ENEMY POOF", cgEffect, 72, 320, {{kcWave, 3}, {kcSweep, -40}, {kcArp, 13}, {kcArpSpeed, 28}, {kcDecay, 340}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"HURT", cgEffect, 64, 260, {{kcSlideFrom, 9}, {kcSlideTime, 200}, {kcVibDepth, 150}, {kcVibRate, 18}, {kcVibDelay, 0}, {kcDecay, 280}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"BOMB", cgEffect, 60, 900, {{kcWave, 3}, {kcSweep, -14}, {kcDecay, 1100}, {kcSustain, 0}, {kcRelease, 500}, {kcEchoLevel, 20}, {kcEchoTime, 90}, {-1, 0}}},
    {"BOSS ROAR", cgEffect, 31, 900, {{kcWave, 2}, {kcNoiseLayer, 55}, {kcSweep, -5}, {kcVibDepth, 180}, {kcVibRate, 14}, {kcVibDelay, 0}, {kcDecay, 1000}, {kcSustain, 0}, {kcRelease, 300}, {-1, 0}}},
    {"SHIELD CLINK", cgEffect, 96, 80, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcDecay, 90}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"SPLASH", cgEffect, 72, 400, {{kcWave, 3}, {kcSlideFrom, -20}, {kcSlideTime, 120}, {kcSweep, -20}, {kcDecay, 450}, {kcSustain, 0}, {kcRelease, 200}, {-1, 0}}},
    {"ITEM GET", cgEffect, 67, 1100, {{kcArp, 8}, {kcArpSpeed, 11}, {kcArpLoop, 0}, {kcVibDepth, 20}, {kcVibDelay, 700}, {kcDecay, 1600}, {kcSustain, 40}, {kcRelease, 500}, {kcEchoLevel, 30}, {kcEchoTime, 180}, {-1, 0}}},
    {"TREASURE RISING", cgEffect, 60, 1500, {{kcDuty, 1}, {kcArp, 10}, {kcArpSpeed, 16}, {kcArpLoop, 0}, {kcSustain, 85}, {kcRelease, 200}, {kcEchoLevel, 18}, {-1, 0}}},
    {"SECRET FOUND", cgEffect, 72, 1300, {{kcDuty, 1}, {kcArp, 11}, {kcArpSpeed, 8}, {kcArpLoop, 0}, {kcVibDepth, 16}, {kcVibDelay, 60}, {kcSustain, 80}, {kcRelease, 400}, {kcEchoLevel, 35}, {kcEchoTime, 200}, {-1, 0}}},
    {"EXTRA LIFE", cgEffect, 76, 700, {{kcArp, 4}, {kcArpSpeed, 12}, {kcArpLoop, 0}, {kcDecay, 800}, {kcSustain, 30}, {kcRelease, 300}, {-1, 0}}},
    {"MAGIC SPARKLE", cgEffect, 84, 900, {{kcDuty, 0}, {kcArp, 12}, {kcArpSpeed, 32}, {kcDecay, 1000}, {kcSustain, 0}, {kcRelease, 400}, {kcEchoLevel, 40}, {kcEchoTime, 150}, {-1, 0}}},
    {"WARP WHISTLE", cgEffect, 72, 1200, {{kcWave, 1}, {kcSweep, 14}, {kcVibDepth, 200}, {kcVibRate, 9}, {kcVibDelay, 0}, {kcAttack, 60}, {kcSustain, 100}, {kcRelease, 300}, {kcEchoLevel, 35}, {-1, 0}}},
    {"CHARGE UP", cgEffect, 48, 1200, {{kcDutyCycle, 14}, {kcSweep, 22}, {kcAttack, 200}, {kcSustain, 100}, {kcRelease, 80}, {-1, 0}}},
    {"POWER DOWN", cgEffect, 72, 1000, {{kcSweep, -26}, {kcVibDepth, 90}, {kcVibRate, 11}, {kcVibDelay, 0}, {kcDecay, 1100}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"GAME OVER FALL", cgEffect, 72, 900, {{kcDuty, 1}, {kcArp, 15}, {kcArpSpeed, 9}, {kcArpLoop, 0}, {kcDecay, 1200}, {kcSustain, 30}, {kcRelease, 300}, {kcEchoLevel, 25}, {-1, 0}}},
    {"LOW HEALTH BEEP", cgEffect, 84, 900, {{kcArp, 13}, {kcArpSpeed, 8}, {kcSustain, 100}, {kcRelease, 20}, {-1, 0}}},
    {"TEXT BLIP", cgEffect, 84, 30, {{kcDuty, 0}, {kcDecay, 30}, {kcSustain, 0}, {kcRelease, 15}, {-1, 0}}},
    {"MENU MOVE", cgEffect, 79, 50, {{kcDuty, 1}, {kcSlideFrom, -5}, {kcSlideTime, 25}, {kcDecay, 60}, {kcSustain, 0}, {kcRelease, 30}, {-1, 0}}},
    {"MENU SELECT", cgEffect, 76, 200, {{kcArp, 6}, {kcArpSpeed, 22}, {kcArpLoop, 0}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"ERROR BUZZ", cgEffect, 38, 250, {{kcWave, 2}, {kcArp, 13}, {kcArpSpeed, 16}, {kcSustain, 100}, {kcRelease, 20}, {-1, 0}}},
    {"STAIRS", cgEffect, 67, 800, {{kcWave, 3}, {kcArp, 14}, {kcArpSpeed, 14}, {kcSustain, 100}, {kcRelease, 30}, {-1, 0}}},
    {"DOOR SLAM", cgEffect, 50, 200, {{kcWave, 3}, {kcSlideFrom, 10}, {kcSlideTime, 40}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    // ---- song layers: one for each part an old console tune is made of (added at the END: sound numbers saved in projects stay good)
    {"MELODY", cgLayer, 72, 500, {{kcVibDepth, 22}, {kcVibDelay, 200}, {kcDecay, 500}, {kcSustain, 65}, {kcRelease, 70}, {kcMono, 1}, {-1, 0}}},
    {"HARMONY", cgLayer, 67, 500, {{kcDuty, 1}, {kcVibDepth, 12}, {kcVibDelay, 260}, {kcDecay, 500}, {kcSustain, 55}, {kcRelease, 70}, {kcLevel, 45}, {kcMono, 1}, {-1, 0}}},
    {"ECHO", cgLayer, 72, 500, {{kcDuty, 0}, {kcDecay, 400}, {kcSustain, 45}, {kcRelease, 70}, {kcLevel, 38}, {kcMono, 1}, {-1, 0}}},
    {"CHORDS", cgLayer, 60, 700, {{kcDuty, 1}, {kcArp, kArpHeld}, {kcArpSpeed, 30}, {kcSustain, 80}, {kcRelease, 40}, {kcLevel, 40}, {-1, 0}}},
    {"BASS", cgLayer, 36, 400, {{kcWave, 1}, {kcSustain, 100}, {kcRelease, 30}, {kcMono, 1}, {-1, 0}}},
    {"DRUM KIT", cgLayer, 38, 150, {{kcKit, 1}, {-1, 0}}},
    // ---- the CASTLE page: a gothic action game's sounds. Quick-decaying leads with a fast vibrato, organs made of arpeggios,
    // harpsichord, bells, and effects built on noise and wobble. Nothing here copies a real game's tune or sound.
    {"WHIP LEAD", cgCastleLead, 76, 500, {{kcDuty, 1}, {kcDecay, 260}, {kcSustain, 45}, {kcRelease, 90}, {kcVibDepth, 30}, {kcVibRate, 7}, {kcVibDelay, 120}, {kcEchoLevel, 30}, {kcEchoTime, 160}, {-1, 0}}},
    {"CRYPT ORGAN", cgCastleKeys, 60, 700, {{kcArp, 1}, {kcArpSpeed, 30}, {kcSustain, 100}, {kcDetune, 8}, {kcRelease, 80}, {-1, 0}}},
    {"CATHEDRAL", cgCastleKeys, 60, 800, {{kcDuty, 0}, {kcDutyCycle, 8}, {kcAttack, 20}, {kcSustain, 100}, {kcRelease, 250}, {kcEchoLevel, 35}, {kcEchoTime, 240}, {-1, 0}}},
    {"HARPSICHORD", cgCastleKeys, 72, 300, {{kcDuty, 0}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 150}, {kcEchoLevel, 15}, {kcEchoTime, 120}, {-1, 0}}},
    {"BROKEN CHORD", cgCastleKeys, 60, 700, {{kcDuty, 1}, {kcArp, 20}, {kcArpSpeed, 16}, {kcDecay, 400}, {kcSustain, 85}, {-1, 0}}},
    {"MINOR SWEEP", cgCastleKeys, 60, 700, {{kcDuty, 1}, {kcArp, 19}, {kcArpSpeed, 16}, {kcSustain, 85}, {kcEchoLevel, 20}, {-1, 0}}},
    {"DIMINISHED CHORD", cgCastleKeys, 60, 700, {{kcDuty, 1}, {kcArp, 18}, {kcArpSpeed, 30}, {kcSustain, 85}, {-1, 0}}},
    {"PICKED BASS", cgCastleLow, 40, 300, {{kcDecay, 180}, {kcSustain, 35}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"TOLLING BELL", cgCastleKeys, 67, 300, {{kcDuty, 0}, {kcDetune, 25}, {kcDecay, 1400}, {kcSustain, 0}, {kcRelease, 900}, {kcEchoLevel, 40}, {kcEchoTime, 300}, {-1, 0}}},
    {"GHOST CHOIR", cgCastleLead, 67, 900, {{kcAttack, 180}, {kcDutyCycle, 3}, {kcDetune, 10}, {kcVibDepth, 20}, {kcVibRate, 5}, {kcVibDelay, 0}, {kcSustain, 100}, {kcRelease, 300}, {-1, 0}}},
    {"DARK STRINGS", cgCastleLead, 64, 800, {{kcWave, 2}, {kcAttack, 40}, {kcVibDepth, 35}, {kcVibRate, 6}, {kcVibDelay, 150}, {kcSustain, 90}, {kcRelease, 160}, {-1, 0}}},
    {"TIMPANI", cgCastleLow, 43, 200, {{kcWave, 1}, {kcSlideFrom, 5}, {kcSlideTime, 60}, {kcDecay, 450}, {kcSustain, 0}, {kcRelease, 200}, {kcNoiseLayer, 15}, {-1, 0}}},
    {"WHIP CRACK", cgCastleEffect, 100, 100, {{kcWave, 3}, {kcSlideFrom, -20}, {kcSlideTime, 50}, {kcDecay, 90}, {kcSustain, 0}, {kcRelease, 50}, {-1, 0}}},
    {"WHIP HIT", cgCastleEffect, 76, 120, {{kcDuty, 0}, {kcSlideFrom, 16}, {kcSlideTime, 40}, {kcNoiseLayer, 80}, {kcDecay, 110}, {kcSustain, 0}, {kcRelease, 50}, {-1, 0}}},
    {"CANDLE BREAK", cgCastleEffect, 90, 150, {{kcWave, 3}, {kcArp, 13}, {kcArpSpeed, 40}, {kcDecay, 160}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"HEART PICKUP", cgCastleEffect, 91, 150, {{kcDuty, 0}, {kcArp, 7}, {kcArpSpeed, 30}, {kcArpLoop, 0}, {kcDecay, 130}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"MONEY BAG", cgCastleEffect, 84, 300, {{kcArp, 4}, {kcArpSpeed, 28}, {kcArpLoop, 0}, {kcDecay, 280}, {kcSustain, 0}, {kcRelease, 150}, {-1, 0}}},
    {"WEAPON GET", cgCastleEffect, 72, 500, {{kcDuty, 1}, {kcArp, 8}, {kcArpSpeed, 26}, {kcArpLoop, 0}, {kcDecay, 520}, {kcSustain, 0}, {kcRelease, 250}, {kcEchoLevel, 20}, {-1, 0}}},
    {"DAGGER THROW", cgCastleEffect, 98, 80, {{kcWave, 3}, {kcSlideFrom, 10}, {kcSlideTime, 60}, {kcDecay, 70}, {kcSustain, 0}, {kcRelease, 40}, {-1, 0}}},
    {"AXE WHOOSH", cgCastleEffect, 80, 500, {{kcWave, 3}, {kcVibDepth, 200}, {kcVibRate, 9}, {kcVibDelay, 0}, {kcSweep, -10}, {kcDecay, 520}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"HOLY WATER", cgCastleEffect, 78, 600, {{kcWave, 3}, {kcArp, 13}, {kcArpSpeed, 30}, {kcSweep, 30}, {kcDecay, 650}, {kcSustain, 0}, {kcRelease, 150}, {-1, 0}}},
    {"BOOMERANG", cgCastleEffect, 84, 800, {{kcDuty, 0}, {kcVibDepth, 200}, {kcVibRate, 14}, {kcVibDelay, 0}, {kcSustain, 100}, {kcRelease, 60}, {kcLevel, 60}, {-1, 0}}},
    {"STOPWATCH", cgCastleEffect, 96, 900, {{kcDuty, 0}, {kcArp, 13}, {kcArpSpeed, 6}, {kcSustain, 100}, {kcRelease, 10}, {-1, 0}}},
    {"ENEMY BURN", cgCastleEffect, 76, 380, {{kcWave, 3}, {kcSweep, -50}, {kcArp, 13}, {kcArpSpeed, 35}, {kcDecay, 400}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"BAT SCREECH", cgCastleEffect, 100, 220, {{kcDuty, 0}, {kcSlideFrom, -6}, {kcSlideTime, 80}, {kcVibDepth, 180}, {kcVibRate, 20}, {kcVibDelay, 0}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"BONE RATTLE", cgCastleEffect, 92, 320, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcArp, 13}, {kcArpSpeed, 22}, {kcDecay, 340}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"GHOST WAIL", cgCastleEffect, 79, 900, {{kcWave, 1}, {kcAttack, 120}, {kcSweep, -9}, {kcVibDepth, 150}, {kcVibRate, 5}, {kcVibDelay, 0}, {kcSustain, 100}, {kcRelease, 400}, {kcEchoLevel, 40}, {kcEchoTime, 260}, {-1, 0}}},
    {"BOSS HIT", cgCastleEffect, 45, 200, {{kcWave, 2}, {kcNoiseLayer, 60}, {kcSlideFrom, 12}, {kcSlideTime, 60}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"KNOCKBACK", cgCastleEffect, 62, 260, {{kcSlideFrom, 7}, {kcSlideTime, 220}, {kcVibDepth, 120}, {kcVibRate, 16}, {kcVibDelay, 0}, {kcNoiseLayer, 25}, {kcDecay, 280}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"CRUMBLING WALL", cgCastleEffect, 67, 700, {{kcWave, 3}, {kcSweep, -25}, {kcArp, 14}, {kcArpSpeed, 18}, {kcDecay, 800}, {kcSustain, 0}, {kcRelease, 150}, {-1, 0}}},
    {"THUNDER", cgCastleEffect, 48, 1200, {{kcWave, 3}, {kcSweep, -6}, {kcDecay, 1500}, {kcSustain, 0}, {kcRelease, 700}, {kcEchoLevel, 35}, {kcEchoTime, 120}, {-1, 0}}},
    {"IRON GATE", cgCastleEffect, 33, 900, {{kcWave, 2}, {kcSweep, 3}, {kcVibDepth, 60}, {kcVibRate, 12}, {kcVibDelay, 0}, {kcNoiseLayer, 35}, {kcSustain, 100}, {kcRelease, 120}, {-1, 0}}},
    {"DOOR CREAK", cgCastleEffect, 50, 700, {{kcDuty, 0}, {kcSweep, 18}, {kcVibDepth, 140}, {kcVibRate, 20}, {kcVibDelay, 0}, {kcAttack, 40}, {kcSustain, 100}, {kcRelease, 80}, {-1, 0}}},
    {"WOLF HOWL", cgCastleEffect, 72, 1200, {{kcWave, 1}, {kcSlideFrom, -7}, {kcSlideTime, 300}, {kcSweep, -3}, {kcVibDepth, 40}, {kcVibRate, 5}, {kcVibDelay, 400}, {kcAttack, 60}, {kcDecay, 1500}, {kcSustain, 0}, {kcRelease, 400}, {kcEchoLevel, 30}, {-1, 0}}},
    {"DOOM CHORD", cgCastleEffect, 48, 900, {{kcDetune, 12}, {kcArp, 18}, {kcArpSpeed, 30}, {kcDecay, 1000}, {kcSustain, 0}, {kcRelease, 400}, {kcEchoLevel, 35}, {kcEchoTime, 220}, {-1, 0}}},
    {"VICTORY FLOURISH", cgCastleEffect, 69, 900, {{kcDuty, 1}, {kcArp, 5}, {kcArpSpeed, 12}, {kcArpLoop, 0}, {kcVibDepth, 20}, {kcVibDelay, 500}, {kcDecay, 1300}, {kcSustain, 40}, {kcRelease, 400}, {kcEchoLevel, 30}, {-1, 0}}},
    {"DEFEAT", cgCastleEffect, 69, 1100, {{kcDuty, 1}, {kcSweep, -30}, {kcArp, 16}, {kcArpSpeed, 20}, {kcDecay, 1200}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"PAUSE", cgCastleEffect, 79, 180, {{kcArp, 6}, {kcArpSpeed, 16}, {kcArpLoop, 0}, {kcDecay, 170}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"CRYSTAL ORB", cgCastleEffect, 84, 1300, {{kcDuty, 0}, {kcArp, 12}, {kcArpSpeed, 40}, {kcSweep, 6}, {kcDecay, 1500}, {kcSustain, 0}, {kcRelease, 500}, {kcEchoLevel, 45}, {kcEchoTime, 150}, {-1, 0}}},
    {"CLOCK GEARS", cgCastleEffect, 70, 900, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcArp, 13}, {kcArpSpeed, 10}, {kcSustain, 100}, {kcRelease, 20}, {-1, 0}}},
    {"COFFIN LID", cgCastleEffect, 36, 700, {{kcWave, 2}, {kcSlideFrom, -12}, {kcSlideTime, 500}, {kcNoiseLayer, 30}, {kcVibDepth, 30}, {kcVibRate, 18}, {kcVibDelay, 0}, {kcDecay, 800}, {kcSustain, 0}, {kcRelease, 150}, {-1, 0}}},
    // ---- more castle MUSIC instruments (he asked for these after the effects: "i meant more music type instruments")
    {"NIGHT LEAD", cgCastleLead, 76, 500, {{kcDuty, 0}, {kcDecay, 300}, {kcSustain, 55}, {kcRelease, 80}, {kcVibDepth, 25}, {kcVibRate, 6.5f}, {kcVibDelay, 160}, {kcEchoLevel, 25}, {kcEchoTime, 170}, {-1, 0}}},
    {"BLOOD LEAD", cgCastleLead, 79, 500, {{kcDecay, 180}, {kcSustain, 60}, {kcRelease, 70}, {kcVibDepth, 40}, {kcVibRate, 7.5f}, {kcVibDelay, 80}, {-1, 0}}},
    {"TWIN LEAD", cgCastleLead, 76, 500, {{kcDuty, 1}, {kcDetune, 12}, {kcDecay, 400}, {kcSustain, 60}, {kcRelease, 90}, {kcEchoLevel, 20}, {kcEchoTime, 180}, {-1, 0}}},
    {"OCTAVE LEAD", cgCastleLead, 72, 500, {{kcDuty, 1}, {kcArp, 1}, {kcArpSpeed, 60}, {kcDecay, 300}, {kcSustain, 70}, {kcRelease, 70}, {-1, 0}}},
    {"ECHO LEAD", cgCastleLead, 76, 400, {{kcDuty, 1}, {kcDecay, 250}, {kcSustain, 50}, {kcRelease, 80}, {kcEchoLevel, 55}, {kcEchoTime, 190}, {-1, 0}}},
    {"BONE FLUTE", cgCastleLead, 79, 700, {{kcWave, 1}, {kcAttack, 25}, {kcSlideFrom, -2}, {kcSlideTime, 50}, {kcVibDepth, 30}, {kcVibRate, 5.5f}, {kcVibDelay, 140}, {kcSustain, 100}, {kcRelease, 110}, {-1, 0}}},
    {"VIOLIN SOLO", cgCastleLead, 76, 800, {{kcWave, 2}, {kcAttack, 60}, {kcSlideFrom, -1}, {kcSlideTime, 70}, {kcDecay, 600}, {kcSustain, 75}, {kcVibDepth, 45}, {kcVibRate, 6.5f}, {kcVibDelay, 200}, {kcRelease, 140}, {-1, 0}}},
    {"TRUMPET CALL", cgCastleLead, 72, 500, {{kcDuty, 1}, {kcAttack, 15}, {kcSlideFrom, -3}, {kcSlideTime, 40}, {kcDecay, 200}, {kcSustain, 70}, {kcVibDepth, 15}, {kcVibDelay, 300}, {kcRelease, 70}, {-1, 0}}},
    {"SLIDE LEAD", cgCastleLead, 74, 500, {{kcMono, 1}, {kcGlide, 60}, {kcVibDepth, 25}, {kcVibRate, 6.5f}, {kcVibDelay, 150}, {kcDecay, 350}, {kcSustain, 70}, {-1, 0}}},
    {"PULSE SWEEP LEAD", cgCastleLead, 72, 600, {{kcDutyCycle, 5}, {kcDecay, 400}, {kcSustain, 75}, {kcVibDepth, 15}, {kcVibDelay, 250}, {kcRelease, 90}, {-1, 0}}},
    {"STACCATO LEAD", cgCastleLead, 79, 120, {{kcDuty, 1}, {kcDecay, 110}, {kcSustain, 0}, {kcRelease, 60}, {kcEchoLevel, 20}, {kcEchoTime, 140}, {-1, 0}}},
    {"COUNTER MELODY", cgCastleLead, 67, 500, {{kcDuty, 0}, {kcDecay, 350}, {kcSustain, 45}, {kcRelease, 80}, {kcLevel, 55}, {kcMono, 1}, {-1, 0}}},
    {"PIPE ORGAN", cgCastleKeys, 60, 800, {{kcAttack, 10}, {kcDetune, 14}, {kcSustain, 100}, {kcRelease, 120}, {kcEchoLevel, 20}, {kcEchoTime, 260}, {-1, 0}}},
    {"ORGAN FIFTHS", cgCastleKeys, 55, 700, {{kcDuty, 1}, {kcArp, 6}, {kcArpSpeed, 30}, {kcSustain, 100}, {kcRelease, 80}, {-1, 0}}},
    {"MINOR ORGAN", cgCastleKeys, 57, 700, {{kcArp, 3}, {kcArpSpeed, 30}, {kcSustain, 100}, {kcDetune, 6}, {kcRelease, 80}, {-1, 0}}},
    {"MAJOR ORGAN", cgCastleKeys, 60, 700, {{kcArp, 2}, {kcArpSpeed, 30}, {kcSustain, 100}, {kcDetune, 6}, {kcRelease, 80}, {-1, 0}}},
    {"HELD ORGAN", cgCastleKeys, 60, 700, {{kcArp, kArpHeld}, {kcArpSpeed, 30}, {kcSustain, 100}, {kcDetune, 6}, {kcRelease, 80}, {-1, 0}}},
    {"BAROQUE ARP", cgCastleKeys, 60, 900, {{kcDuty, 1}, {kcArp, kArpHeld}, {kcArpSync, 3}, {kcDecay, 200}, {kcSustain, 40}, {kcRelease, 60}, {kcEchoLevel, 25}, {kcEchoTime, 200}, {-1, 0}}},
    {"BAROQUE ARP FAST", cgCastleKeys, 60, 900, {{kcDuty, 0}, {kcArp, kArpHeld}, {kcArpSync, 5}, {kcDecay, 150}, {kcSustain, 45}, {kcRelease, 50}, {kcEchoLevel, 20}, {-1, 0}}},
    {"HARP RUN", cgCastleKeys, 60, 500, {{kcDuty, 1}, {kcArp, 5}, {kcArpSpeed, 22}, {kcArpLoop, 0}, {kcDecay, 520}, {kcSustain, 0}, {kcRelease, 300}, {kcEchoLevel, 35}, {kcEchoTime, 210}, {-1, 0}}},
    {"CURSED MUSIC BOX", cgCastleKeys, 84, 300, {{kcWave, 1}, {kcDetune, 18}, {kcArp, 1}, {kcArpSpeed, 30}, {kcArpLoop, 0}, {kcDecay, 700}, {kcSustain, 0}, {kcRelease, 450}, {kcEchoLevel, 40}, {kcEchoTime, 330}, {-1, 0}}},
    {"CHAPEL BELLS", cgCastleKeys, 72, 400, {{kcDuty, 0}, {kcDetune, 32}, {kcArp, 6}, {kcArpSpeed, 10}, {kcArpLoop, 0}, {kcDecay, 1800}, {kcSustain, 0}, {kcRelease, 1000}, {kcEchoLevel, 45}, {kcEchoTime, 350}, {-1, 0}}},
    {"STRING PAD", cgCastleKeys, 60, 900, {{kcWave, 2}, {kcDetune, 14}, {kcAttack, 150}, {kcSustain, 100}, {kcRelease, 300}, {-1, 0}}},
    {"CRYPT BASS", cgCastleLow, 36, 400, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 20}, {kcSustain, 100}, {kcRelease, 30}, {kcMono, 1}, {-1, 0}}},
    {"OCTAVE BASS", cgCastleLow, 36, 600, {{kcDuty, 1}, {kcArp, 1}, {kcArpSync, 3}, {kcDecay, 150}, {kcSustain, 50}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SAW BASS", cgCastleLow, 36, 400, {{kcWave, 2}, {kcDecay, 220}, {kcSustain, 50}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"FUZZ BASS", cgCastleLow, 36, 400, {{kcNoiseLayer, 12}, {kcDetune, 8}, {kcDecay, 200}, {kcSustain, 55}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SUB BASS", cgCastleLow, 31, 500, {{kcWave, 1}, {kcAttack, 5}, {kcSustain, 100}, {kcRelease, 60}, {kcMono, 1}, {-1, 0}}},
    {"SLAP BASS", cgCastleLow, 40, 300, {{kcDuty, 0}, {kcSlideFrom, 7}, {kcSlideTime, 25}, {kcDecay, 130}, {kcSustain, 30}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"CASTLE KICK", cgCastleLow, 45, 150, {{kcWave, 1}, {kcSlideFrom, 28}, {kcSlideTime, 40}, {kcDecay, 150}, {kcSustain, 0}, {kcRelease, 70}, {kcNoiseLayer, 8}, {-1, 0}}},
    {"CASTLE SNARE", cgCastleLow, 72, 150, {{kcWave, 3}, {kcSlideFrom, 8}, {kcSlideTime, 25}, {kcDecay, 170}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"RIM CLICK", cgCastleLow, 98, 50, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcDecay, 35}, {kcSustain, 0}, {kcRelease, 25}, {-1, 0}}},
    {"TIGHT HAT", cgCastleLow, 102, 50, {{kcWave, 3}, {kcDecay, 35}, {kcSustain, 0}, {kcRelease, 25}, {-1, 0}}},
    {"OPEN HAT", cgCastleLow, 100, 250, {{kcWave, 3}, {kcDecay, 320}, {kcSustain, 0}, {kcRelease, 120}, {-1, 0}}},
    {"CRASH", cgCastleLow, 92, 500, {{kcWave, 3}, {kcSweep, -8}, {kcDecay, 1100}, {kcSustain, 0}, {kcRelease, 500}, {-1, 0}}},
    {"FLOOR TOM", cgCastleLow, 50, 200, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 120}, {kcDecay, 260}, {kcSustain, 0}, {kcRelease, 110}, {kcNoiseLayer, 14}, {-1, 0}}},
    {"TAMBOURINE", cgCastleLow, 104, 120, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcArp, 13}, {kcArpSpeed, 40}, {kcDecay, 110}, {kcSustain, 0}, {kcRelease, 50}, {-1, 0}}},
    {"WOOD BLOCK", cgCastleLow, 84, 60, {{kcDuty, 0}, {kcDecay, 45}, {kcSustain, 0}, {kcRelease, 25}, {-1, 0}}},
    // ---- GENESIS: a 16-bit console's FM chip (Wave 4), and GAME BOY: a handheld's 32-step wave channel (Wave 5). Added
    // 2026-11-20 at the END (sound numbers saved in projects stay good). Nothing here copies a real game's tune or sound.
    {"FM BRASS", cgGenLead, 67, 700, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 58}, {kcFmFeedback, 5}, {kcFmFall, 700}, {kcAttack, 25}, {kcDecay, 900}, {kcSustain, 80}, {kcRelease, 120}, {kcVibDepth, 15}, {kcVibDelay, 260}, {-1, 0}}},
    {"BRIGHT LEAD", cgGenLead, 72, 500, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 50}, {kcFmFeedback, 5}, {kcFmFall, 0}, {kcDecay, 500}, {kcSustain, 75}, {kcRelease, 90}, {kcVibDepth, 22}, {kcVibDelay, 200}, {-1, 0}}},
    {"SPEED LEAD", cgGenLead, 74, 500, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 72}, {kcFmFeedback, 6}, {kcFmFall, 300}, {kcDecay, 300}, {kcSustain, 65}, {kcRelease, 80}, {kcEchoLevel, 25}, {kcEchoTime, 160}, {-1, 0}}},
    {"SYNTH SAX", cgGenLead, 67, 700, {{kcWave, 4}, {kcFmAlgo, 3}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 42}, {kcFmFeedback, 4}, {kcFmFall, 0}, {kcAttack, 15}, {kcSustain, 90}, {kcRelease, 100}, {kcVibDepth, 28}, {kcVibRate, 5.5f}, {kcVibDelay, 220}, {-1, 0}}},
    {"FM FLUTE", cgGenLead, 79, 700, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 16}, {kcFmFeedback, 1}, {kcFmFall, 0}, {kcAttack, 45}, {kcSustain, 100}, {kcRelease, 130}, {kcVibDepth, 26}, {kcVibRate, 5.5f}, {kcVibDelay, 180}, {-1, 0}}},
    {"GRIT GUITAR", cgGenLead, 64, 700, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 3}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 80}, {kcFmFeedback, 7}, {kcFmFall, 800}, {kcDecay, 900}, {kcSustain, 70}, {kcRelease, 120}, {kcVibDepth, 30}, {kcVibDelay, 320}, {-1, 0}}},
    {"CHIME LEAD", cgGenLead, 79, 500, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 14}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 40}, {kcFmFeedback, 0}, {kcFmFall, 500}, {kcDecay, 700}, {kcSustain, 25}, {kcRelease, 250}, {kcEchoLevel, 30}, {kcEchoTime, 200}, {-1, 0}}},
    {"FM WHISTLE", cgGenLead, 84, 600, {{kcWave, 4}, {kcFmAlgo, 7}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 0}, {kcFmFeedback, 0}, {kcFmFall, 0}, {kcAttack, 30}, {kcSustain, 100}, {kcRelease, 120}, {kcVibDepth, 35}, {kcVibRate, 6}, {kcVibDelay, 100}, {kcLevel, 70}, {-1, 0}}},
    {"BOSS LEAD", cgGenLead, 64, 600, {{kcWave, 4}, {kcFmAlgo, 1}, {kcFmRatioA, 1}, {kcFmRatioB, 3}, {kcFmRatioC, 1}, {kcFmDepth, 62}, {kcFmFeedback, 5}, {kcFmFall, 0}, {kcSustain, 90}, {kcRelease, 90}, {kcVibDepth, 40}, {kcVibRate, 7}, {kcVibDelay, 150}, {kcMono, 1}, {kcGlide, 40}, {-1, 0}}},
    {"E PIANO", cgGenKeys, 64, 700, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 14}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 35}, {kcFmFeedback, 0}, {kcFmFall, 300}, {kcDecay, 1300}, {kcSustain, 10}, {kcRelease, 350}, {kcEchoLevel, 15}, {kcEchoTime, 220}, {-1, 0}}},
    {"FM BELL", cgGenKeys, 76, 500, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 7}, {kcFmRatioB, 1}, {kcFmRatioC, 4}, {kcFmDepth, 45}, {kcFmFeedback, 0}, {kcFmFall, 900}, {kcDecay, 1800}, {kcSustain, 0}, {kcRelease, 900}, {kcEchoLevel, 30}, {kcEchoTime, 280}, {-1, 0}}},
    {"MARIMBA", cgGenKeys, 72, 300, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 4}, {kcFmRatioB, 1}, {kcFmRatioC, 10}, {kcFmDepth, 45}, {kcFmFeedback, 0}, {kcFmFall, 120}, {kcDecay, 380}, {kcSustain, 0}, {kcRelease, 200}, {-1, 0}}},
    {"FM ORGAN", cgGenKeys, 60, 800, {{kcWave, 4}, {kcFmAlgo, 7}, {kcFmRatioA, 0}, {kcFmRatioB, 2}, {kcFmRatioC, 3}, {kcFmDepth, 0}, {kcFmFeedback, 2}, {kcFmFall, 0}, {kcSustain, 100}, {kcRelease, 80}, {kcLevel, 75}, {-1, 0}}},
    {"CLAV", cgGenKeys, 64, 300, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 3}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 55}, {kcFmFeedback, 2}, {kcFmFall, 120}, {kcDecay, 260}, {kcSustain, 20}, {kcRelease, 80}, {-1, 0}}},
    {"FM HARP", cgGenKeys, 72, 500, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 30}, {kcFmFeedback, 0}, {kcFmFall, 200}, {kcDecay, 900}, {kcSustain, 0}, {kcRelease, 400}, {kcEchoLevel, 25}, {kcEchoTime, 200}, {-1, 0}}},
    {"BRASS STAB", cgGenKeys, 60, 300, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 66}, {kcFmFeedback, 5}, {kcFmFall, 250}, {kcDecay, 260}, {kcSustain, 35}, {kcRelease, 90}, {-1, 0}}},
    {"SYNTH PAD", cgGenKeys, 60, 1000, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 30}, {kcFmFeedback, 3}, {kcFmFall, 0}, {kcAttack, 300}, {kcSustain, 100}, {kcRelease, 600}, {kcVibDepth, 10}, {kcVibDelay, 300}, {kcEchoLevel, 20}, {kcEchoTime, 260}, {-1, 0}}},
    {"VOICE PAD", cgGenKeys, 60, 1000, {{kcWave, 4}, {kcFmAlgo, 5}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 25}, {kcFmFeedback, 2}, {kcFmFall, 0}, {kcAttack, 220}, {kcSustain, 100}, {kcRelease, 500}, {kcVibDepth, 14}, {kcVibRate, 5}, {kcVibDelay, 200}, {-1, 0}}},
    {"ORCHESTRA HIT", cgGenKeys, 60, 400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 80}, {kcFmFeedback, 6}, {kcFmFall, 300}, {kcArp, 2}, {kcArpSpeed, 60}, {kcDecay, 450}, {kcSustain, 0}, {kcRelease, 150}, {kcEchoLevel, 20}, {-1, 0}}},
    {"FM CHORDS", cgGenKeys, 60, 800, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 40}, {kcFmFeedback, 3}, {kcFmFall, 0}, {kcArp, 17}, {kcArpSpeed, 30}, {kcSustain, 85}, {kcRelease, 60}, {kcLevel, 70}, {-1, 0}}},
    {"FM BASS", cgGenLow, 36, 400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 55}, {kcFmFeedback, 5}, {kcFmFall, 400}, {kcDecay, 400}, {kcSustain, 70}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SLAP BASS FM", cgGenLow, 40, 300, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 1}, {kcFmRatioB, 2}, {kcFmRatioC, 1}, {kcFmDepth, 60}, {kcFmFeedback, 4}, {kcFmFall, 150}, {kcDecay, 300}, {kcSustain, 40}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"GROWL BASS", cgGenLow, 36, 500, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 72}, {kcFmFeedback, 6}, {kcFmFall, 250}, {kcDecay, 300}, {kcSustain, 60}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"PICK BASS", cgGenLow, 40, 300, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 3}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 40}, {kcFmFeedback, 1}, {kcFmFall, 100}, {kcDecay, 400}, {kcSustain, 30}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SUB SINE", cgGenLow, 33, 500, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 4}, {kcFmFeedback, 0}, {kcFmFall, 0}, {kcAttack, 5}, {kcSustain, 100}, {kcRelease, 60}, {kcMono, 1}, {-1, 0}}},
    {"FM KICK", cgGenLow, 40, 150, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 30}, {kcFmFeedback, 0}, {kcFmFall, 60}, {kcSlideFrom, 30}, {kcSlideTime, 50}, {kcDecay, 200}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"FM SNARE", cgGenLow, 62, 150, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 7}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 50}, {kcFmFeedback, 6}, {kcFmFall, 60}, {kcNoiseLayer, 70}, {kcDecay, 170}, {kcSustain, 0}, {kcRelease, 90}, {kcSlideFrom, 7}, {kcSlideTime, 30}, {-1, 0}}},
    {"FM TOM", cgGenLow, 50, 200, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 20}, {kcFmFeedback, 0}, {kcFmFall, 100}, {kcSlideFrom, 12}, {kcSlideTime, 120}, {kcDecay, 260}, {kcSustain, 0}, {kcRelease, 110}, {-1, 0}}},
    {"METAL HIT", cgGenLow, 72, 300, {{kcWave, 4}, {kcFmAlgo, 5}, {kcFmRatioA, 11}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 70}, {kcFmFeedback, 3}, {kcFmFall, 200}, {kcDecay, 420}, {kcSustain, 0}, {kcRelease, 200}, {-1, 0}}},
    {"POCKET LEAD", cgGbLead, 76, 500, {{kcWave, 5}, {kcWaveShape, 0}, {kcDecay, 500}, {kcSustain, 75}, {kcRelease, 80}, {kcVibDepth, 20}, {kcVibDelay, 220}, {-1, 0}}},
    {"ORGAN WAVE LEAD", cgGbLead, 72, 600, {{kcWave, 5}, {kcWaveShape, 6}, {kcSustain, 90}, {kcRelease, 90}, {kcVibDepth, 18}, {kcVibDelay, 250}, {-1, 0}}},
    {"BUZZ LEAD", cgGbLead, 72, 500, {{kcWave, 5}, {kcWaveShape, 9}, {kcDecay, 400}, {kcSustain, 70}, {kcRelease, 70}, {kcVibDepth, 25}, {kcVibDelay, 180}, {-1, 0}}},
    {"VOICE LEAD", cgGbLead, 72, 700, {{kcWave, 5}, {kcWaveShape, 10}, {kcAttack, 20}, {kcSustain, 90}, {kcRelease, 110}, {kcVibDepth, 30}, {kcVibRate, 5.5f}, {kcVibDelay, 160}, {-1, 0}}},
    {"SAW WAVE LEAD", cgGbLead, 72, 500, {{kcWave, 5}, {kcWaveShape, 2}, {kcDetune, 8}, {kcDecay, 500}, {kcSustain, 70}, {kcRelease, 80}, {kcEchoLevel, 20}, {kcEchoTime, 170}, {-1, 0}}},
    {"STEP LEAD", cgGbLead, 76, 400, {{kcWave, 5}, {kcWaveShape, 11}, {kcDecay, 300}, {kcSustain, 60}, {kcRelease, 70}, {-1, 0}}},
    {"HALF SINE LEAD", cgGbLead, 76, 600, {{kcWave, 5}, {kcWaveShape, 1}, {kcSustain, 85}, {kcRelease, 90}, {kcVibDepth, 24}, {kcVibDelay, 200}, {kcEchoLevel, 25}, {kcEchoTime, 190}, {-1, 0}}},
    {"SLIDE WAVE LEAD", cgGbLead, 74, 500, {{kcWave, 5}, {kcWaveShape, 0}, {kcMono, 1}, {kcGlide, 70}, {kcVibDepth, 25}, {kcVibDelay, 150}, {kcSustain, 80}, {-1, 0}}},
    {"YOUR OWN LEAD", cgGbLead, 72, 600, {{kcWave, 5}, {kcWaveShape, 12}, {kcSustain, 85}, {kcRelease, 90}, {kcVibDepth, 18}, {kcVibDelay, 220}, {-1, 0}}},
    {"WAVE ORGAN", cgGbKeys, 60, 800, {{kcWave, 5}, {kcWaveShape, 6}, {kcSustain, 100}, {kcRelease, 80}, {kcDetune, 6}, {-1, 0}}},
    {"WAVE BELL", cgGbKeys, 76, 400, {{kcWave, 5}, {kcWaveShape, 7}, {kcDecay, 1300}, {kcSustain, 0}, {kcRelease, 700}, {kcEchoLevel, 30}, {kcEchoTime, 260}, {-1, 0}}},
    {"WAVE PIANO", cgGbKeys, 64, 500, {{kcWave, 5}, {kcWaveShape, 1}, {kcDecay, 900}, {kcSustain, 10}, {kcRelease, 300}, {-1, 0}}},
    {"WAVE CHORDS", cgGbKeys, 60, 800, {{kcWave, 5}, {kcWaveShape, 0}, {kcArp, 17}, {kcArpSpeed, 30}, {kcSustain, 85}, {kcRelease, 60}, {-1, 0}}},
    {"BUZZ CHORDS", cgGbKeys, 60, 800, {{kcWave, 5}, {kcWaveShape, 9}, {kcArp, 17}, {kcArpSpeed, 30}, {kcSustain, 80}, {kcRelease, 60}, {kcLevel, 65}, {-1, 0}}},
    {"WAVE HARP", cgGbKeys, 60, 500, {{kcWave, 5}, {kcWaveShape, 0}, {kcArp, 5}, {kcArpSpeed, 22}, {kcArpLoop, 0}, {kcDecay, 520}, {kcSustain, 0}, {kcRelease, 300}, {kcEchoLevel, 35}, {kcEchoTime, 210}, {-1, 0}}},
    {"WAVE PAD", cgGbKeys, 60, 1000, {{kcWave, 5}, {kcWaveShape, 0}, {kcDetune, 10}, {kcAttack, 250}, {kcSustain, 100}, {kcRelease, 500}, {-1, 0}}},
    {"WAVE MUSIC BOX", cgGbKeys, 84, 300, {{kcWave, 5}, {kcWaveShape, 7}, {kcArp, 1}, {kcArpSpeed, 30}, {kcArpLoop, 0}, {kcDecay, 700}, {kcSustain, 0}, {kcRelease, 450}, {kcEchoLevel, 35}, {kcEchoTime, 300}, {-1, 0}}},
    {"SQUARE KEYS", cgGbKeys, 64, 400, {{kcWave, 5}, {kcWaveShape, 4}, {kcDecay, 400}, {kcSustain, 30}, {kcRelease, 150}, {-1, 0}}},
    {"WAVE BASS", cgGbLow, 36, 400, {{kcWave, 5}, {kcWaveShape, 8}, {kcSustain, 100}, {kcRelease, 30}, {kcMono, 1}, {-1, 0}}},
    {"SAW WAVE BASS", cgGbLow, 36, 400, {{kcWave, 5}, {kcWaveShape, 2}, {kcDecay, 250}, {kcSustain, 55}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SQUARE WAVE BASS", cgGbLow, 36, 400, {{kcWave, 5}, {kcWaveShape, 4}, {kcDecay, 200}, {kcSustain, 60}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"WOBBLE BASS", cgGbLow, 36, 700, {{kcWave, 5}, {kcWaveShape, 9}, {kcVibDepth, 60}, {kcVibRate, 4}, {kcVibDelay, 0}, {kcSustain, 100}, {kcRelease, 40}, {kcMono, 1}, {-1, 0}}},
    {"SINE SUB", cgGbLow, 31, 500, {{kcWave, 5}, {kcWaveShape, 0}, {kcAttack, 5}, {kcSustain, 100}, {kcRelease, 60}, {kcMono, 1}, {-1, 0}}},
    {"WAVE KICK", cgGbLow, 45, 150, {{kcWave, 5}, {kcWaveShape, 0}, {kcSlideFrom, 28}, {kcSlideTime, 45}, {kcDecay, 170}, {kcSustain, 0}, {kcRelease, 70}, {-1, 0}}},
    {"WAVE TOM", cgGbLow, 50, 200, {{kcWave, 5}, {kcWaveShape, 3}, {kcSlideFrom, 12}, {kcSlideTime, 110}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 100}, {-1, 0}}},
    {"WAVE SNARE", cgGbLow, 62, 150, {{kcWave, 5}, {kcWaveShape, 11}, {kcNoiseLayer, 65}, {kcSlideFrom, 8}, {kcSlideTime, 30}, {kcDecay, 160}, {kcSustain, 0}, {kcRelease, 90}, {-1, 0}}},
    {"BLIP PERC", cgGbLow, 84, 80, {{kcWave, 5}, {kcWaveShape, 5}, {kcDecay, 60}, {kcSustain, 0}, {kcRelease, 40}, {-1, 0}}},
    // ---- JUNGLE: a cartoon jungle platformer's instruments, on his ask "add a crash bandicoot like section" (2026-11-20):
    // wood and skin you hit (marimba, log drums, bongos, shakers), breath you blow (pan pipes, whistles, a didgeridoo),
    // bouncy cartoon basses, and MAGIC pads made with the new SHIMMER and SPREAD. In that spirit only: no real game's
    // tune, sound or name is copied.
    {"PAN PIPES", cgJungleLead, 76, 700, {{kcWave, 5}, {kcWaveShape, 0}, {kcNoiseLayer, 9}, {kcAttack, 45}, {kcSustain, 85}, {kcRelease, 160}, {kcSlideFrom, -1}, {kcSlideTime, 50}, {kcVibDepth, 22}, {kcVibRate, 5}, {kcVibDelay, 220}, {kcCrunch, 0}, {kcShimmer, 25}, {kcSpread, 20}, {-1, 0}}},
    {"TIKI WHISTLE", cgJungleLead, 79, 600, {{kcWave, 1}, {kcAttack, 20}, {kcSustain, 100}, {kcRelease, 110}, {kcSlideFrom, -2}, {kcSlideTime, 70}, {kcVibDepth, 30}, {kcVibRate, 6}, {kcVibDelay, 120}, {kcCrunch, 0}, {kcShimmer, 20}, {-1, 0}}},
    {"KALIMBA", cgJungleLead, 76, 400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 7}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 34}, {kcFmFeedback, 0}, {kcFmFall, 90}, {kcDecay, 900}, {kcSustain, 0}, {kcRelease, 450}, {kcCrunch, 0}, {kcEchoLevel, 22}, {kcEchoTime, 190}, {kcShimmer, 20}, {kcSpread, 25}, {-1, 0}}},
    {"BOING HARP", cgJungleLead, 67, 500, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 55}, {kcFmFeedback, 5}, {kcFmFall, 250}, {kcSlideFrom, -5}, {kcSlideTime, 90}, {kcVibDepth, 60}, {kcVibRate, 9}, {kcVibDelay, 0}, {kcDecay, 500}, {kcSustain, 30}, {kcRelease, 120}, {kcCrunch, 0}, {-1, 0}}},
    {"CLAY FLUTE", cgJungleLead, 74, 700, {{kcWave, 5}, {kcWaveShape, 0}, {kcNoiseLayer, 6}, {kcDetune, 4}, {kcAttack, 55}, {kcSustain, 90}, {kcRelease, 150}, {kcVibDepth, 18}, {kcVibRate, 5.5f}, {kcVibDelay, 260}, {kcCrunch, 0}, {kcShimmer, 15}, {-1, 0}}},
    {"HOP LEAD", cgJungleLead, 72, 400, {{kcDuty, 1}, {kcSlideFrom, -12}, {kcSlideTime, 40}, {kcDecay, 260}, {kcSustain, 50}, {kcRelease, 70}, {kcVibDepth, 18}, {kcVibDelay, 200}, {kcEchoLevel, 25}, {kcEchoTime, 150}, {-1, 0}}},
    {"CLARINET", cgJungleLead, 67, 700, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 40}, {kcFmFeedback, 2}, {kcFmFall, 0}, {kcAttack, 25}, {kcSustain, 90}, {kcRelease, 80}, {kcVibDepth, 20}, {kcVibDelay, 250}, {kcCrunch, 0}, {kcSpread, 15}, {-1, 0}}},
    {"JUNGLE VOICE", cgJungleLead, 69, 800, {{kcWave, 5}, {kcWaveShape, 10}, {kcAttack, 60}, {kcDetune, 7}, {kcSustain, 90}, {kcRelease, 220}, {kcVibDepth, 28}, {kcVibRate, 5}, {kcVibDelay, 180}, {kcCrunch, 0}, {kcShimmer, 35}, {kcSpread, 30}, {-1, 0}}},
    {"STEEL DRUM", cgJungleLead, 72, 400, {{kcWave, 4}, {kcFmAlgo, 5}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 35}, {kcFmFeedback, 1}, {kcFmFall, 300}, {kcDecay, 800}, {kcSustain, 0}, {kcRelease, 300}, {kcCrunch, 0}, {kcEchoLevel, 18}, {kcEchoTime, 200}, {kcShimmer, 15}, {-1, 0}}},
    {"SLIDE WHISTLE", cgJungleLead, 76, 700, {{kcWave, 1}, {kcMono, 1}, {kcGlide, 250}, {kcAttack, 20}, {kcSustain, 100}, {kcRelease, 80}, {kcVibDepth, 25}, {kcVibDelay, 300}, {kcCrunch, 0}, {-1, 0}}},
    {"BIRD CALL", cgJungleLead, 84, 300, {{kcWave, 1}, {kcSlideFrom, 7}, {kcSlideTime, 40}, {kcVibDepth, 80}, {kcVibRate, 14}, {kcVibDelay, 0}, {kcDecay, 220}, {kcSustain, 35}, {kcRelease, 90}, {kcCrunch, 0}, {kcShimmer, 20}, {-1, 0}}},
    {"MOON LEAD", cgJungleLead, 74, 800, {{kcWave, 6}, {kcLandPlace, 20}, {kcLandTravel, 3}, {kcLandSpan, 30}, {kcAttack, 30}, {kcDetune, 6}, {kcSustain, 85}, {kcRelease, 300}, {kcVibDepth, 20}, {kcVibDelay, 250}, {kcCrunch, 0}, {kcShimmer, 45}, {kcSpread, 40}, {-1, 0}}},
    {"WOOD MARIMBA", cgJungleKeys, 72, 300, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 4}, {kcFmRatioB, 1}, {kcFmRatioC, 10}, {kcFmDepth, 40}, {kcFmFeedback, 0}, {kcFmFall, 90}, {kcDecay, 420}, {kcSustain, 0}, {kcRelease, 250}, {kcCrunch, 0}, {kcShimmer, 10}, {kcSpread, 25}, {-1, 0}}},
    {"LOG XYLOPHONE", cgJungleKeys, 76, 250, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 3}, {kcFmRatioB, 1}, {kcFmRatioC, 7}, {kcFmDepth, 45}, {kcFmFeedback, 0}, {kcFmFall, 60}, {kcDecay, 260}, {kcSustain, 0}, {kcRelease, 160}, {kcCrunch, 0}, {kcSpread, 20}, {-1, 0}}},
    {"TEMPLE PAD", cgJungleKeys, 60, 1400, {{kcWave, 6}, {kcLandPlace, 35}, {kcLandTilt, 20}, {kcLandTravel, 2}, {kcLandSpan, 45}, {kcAttack, 500}, {kcDecay, 2000}, {kcSustain, 85}, {kcRelease, 1800}, {kcDetune, 9}, {kcVibDepth, 8}, {kcVibRate, 4}, {kcVibDelay, 400}, {kcCrunch, 0}, {kcShimmer, 55}, {kcSpread, 60}, {kcLevel, 90}, {-1, 0}}},
    {"CRYSTAL CAVE", cgJungleKeys, 67, 1400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 3}, {kcFmRatioB, 1}, {kcFmRatioC, 7}, {kcFmDepth, 25}, {kcFmFeedback, 0}, {kcFmFall, 1500}, {kcAttack, 300}, {kcSustain, 80}, {kcRelease, 2000}, {kcDetune, 7}, {kcCrunch, 0}, {kcShimmer, 70}, {kcSpread, 50}, {kcLevel, 30}, {-1, 0}}},
    {"JUNGLE MIST", cgJungleKeys, 60, 1400, {{kcWave, 5}, {kcWaveShape, 0}, {kcNoiseLayer, 12}, {kcAttack, 450}, {kcSustain, 90}, {kcRelease, 2500}, {kcDetune, 12}, {kcCrunch, 0}, {kcShimmer, 60}, {kcSpread, 70}, {kcLevel, 70}, {-1, 0}}},
    {"GLOW PAD", cgJungleKeys, 60, 1400, {{kcWave, 1}, {kcDetune, 10}, {kcAttack, 400}, {kcSustain, 90}, {kcRelease, 1500}, {kcVibDepth, 10}, {kcVibRate, 3}, {kcVibDelay, 0}, {kcCrunch, 0}, {kcShimmer, 45}, {kcSpread, 80}, {-1, 0}}},
    {"MOONLIGHT CHOIR", cgJungleKeys, 64, 1400, {{kcWave, 5}, {kcWaveShape, 10}, {kcAttack, 450}, {kcDetune, 8}, {kcVibDepth, 14}, {kcVibRate, 4.5f}, {kcVibDelay, 300}, {kcSustain, 90}, {kcRelease, 2000}, {kcCrunch, 0}, {kcShimmer, 60}, {kcSpread, 60}, {kcLevel, 70}, {-1, 0}}},
    {"FIREFLY PAD", cgJungleKeys, 72, 1400, {{kcDuty, 0}, {kcArp, 12}, {kcArpSpeed, 12}, {kcAttack, 350}, {kcSustain, 80}, {kcRelease, 1500}, {kcEchoLevel, 40}, {kcEchoTime, 300}, {kcCrunch, 0}, {kcShimmer, 50}, {kcSpread, 70}, {kcLevel, 55}, {-1, 0}}},
    {"WARM ISLAND PAD", cgJungleKeys, 60, 1400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 2}, {kcFmDepth, 18}, {kcFmFeedback, 2}, {kcFmFall, 0}, {kcAttack, 400}, {kcSustain, 90}, {kcRelease, 1500}, {kcDetune, 6}, {kcCrunch, 0}, {kcShimmer, 35}, {kcSpread, 50}, {kcLevel, 42}, {-1, 0}}},
    {"MAGIC CHORDS", cgJungleKeys, 60, 1200, {{kcWave, 6}, {kcLandPlace, 25}, {kcArp, kArpHeld}, {kcArpSpeed, 30}, {kcAttack, 150}, {kcSustain, 85}, {kcRelease, 900}, {kcCrunch, 0}, {kcShimmer, 50}, {kcSpread, 60}, {kcLevel, 60}, {-1, 0}}},
    {"TIKI ORGAN", cgJungleKeys, 60, 800, {{kcWave, 5}, {kcWaveShape, 6}, {kcDetune, 5}, {kcVibDepth, 15}, {kcVibRate, 6}, {kcVibDelay, 0}, {kcSustain, 100}, {kcRelease, 120}, {kcCrunch, 0}, {kcSpread, 35}, {kcLevel, 70}, {-1, 0}}},
    {"JUNGLE HARP", cgJungleKeys, 60, 600, {{kcWave, 5}, {kcWaveShape, 1}, {kcArp, 4}, {kcArpSpeed, 24}, {kcArpLoop, 0}, {kcDecay, 700}, {kcSustain, 0}, {kcRelease, 600}, {kcEchoLevel, 30}, {kcEchoTime, 220}, {kcCrunch, 0}, {kcShimmer, 40}, {kcSpread, 40}, {-1, 0}}},
    {"STAR BELLS", cgJungleKeys, 79, 500, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 7}, {kcFmRatioB, 1}, {kcFmRatioC, 4}, {kcFmDepth, 40}, {kcFmFeedback, 0}, {kcFmFall, 900}, {kcDecay, 1800}, {kcSustain, 0}, {kcRelease, 1200}, {kcCrunch, 0}, {kcShimmer, 60}, {kcSpread, 50}, {kcLevel, 70}, {-1, 0}}},
    {"HOP BASS", cgJungleLow, 40, 300, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 25}, {kcDecay, 250}, {kcSustain, 55}, {kcRelease, 50}, {kcMono, 1}, {-1, 0}}},
    {"TIKI SLAP BASS", cgJungleLow, 40, 300, {{kcWave, 4}, {kcFmAlgo, 0}, {kcFmRatioA, 1}, {kcFmRatioB, 3}, {kcFmRatioC, 1}, {kcFmDepth, 65}, {kcFmFeedback, 4}, {kcFmFall, 120}, {kcDecay, 280}, {kcSustain, 30}, {kcRelease, 60}, {kcMono, 1}, {-1, 0}}},
    {"BOUNCE TUBA", cgJungleLow, 36, 400, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 1}, {kcFmRatioB, 1}, {kcFmRatioC, 1}, {kcFmDepth, 35}, {kcFmFeedback, 3}, {kcFmFall, 0}, {kcAttack, 15}, {kcDecay, 300}, {kcSustain, 60}, {kcRelease, 80}, {kcSlideFrom, -2}, {kcSlideTime, 40}, {kcMono, 1}, {kcCrunch, 0}, {-1, 0}}},
    {"DIDGERIDOO", cgJungleLow, 38, 1200, {{kcWave, 6}, {kcLandPlace, 60}, {kcLandTravel, 4}, {kcLandSpan, 40}, {kcAttack, 80}, {kcSustain, 100}, {kcRelease, 200}, {kcVibDepth, 10}, {kcVibRate, 3}, {kcVibDelay, 0}, {kcNoiseLayer, 5}, {kcMono, 1}, {kcCrunch, 0}, {-1, 0}}},
    {"PLUCK BASS", cgJungleLow, 40, 300, {{kcWave, 5}, {kcWaveShape, 8}, {kcDecay, 350}, {kcSustain, 20}, {kcRelease, 80}, {kcMono, 1}, {-1, 0}}},
    {"LOG DRUM", cgJungleLow, 50, 200, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 2}, {kcFmRatioB, 1}, {kcFmRatioC, 3}, {kcFmDepth, 30}, {kcFmFeedback, 0}, {kcFmFall, 60}, {kcSlideFrom, 3}, {kcSlideTime, 25}, {kcDecay, 320}, {kcSustain, 0}, {kcRelease, 150}, {kcCrunch, 0}, {-1, 0}}},
    {"BONGO HIGH", cgJungleLow, 72, 120, {{kcWave, 1}, {kcSlideFrom, 8}, {kcSlideTime, 20}, {kcNoiseLayer, 15}, {kcDecay, 110}, {kcSustain, 0}, {kcRelease, 60}, {kcCrunch, 0}, {-1, 0}}},
    {"BONGO LOW", cgJungleLow, 65, 150, {{kcWave, 1}, {kcSlideFrom, 8}, {kcSlideTime, 25}, {kcNoiseLayer, 15}, {kcDecay, 140}, {kcSustain, 0}, {kcRelease, 70}, {kcCrunch, 0}, {-1, 0}}},
    {"CONGA", cgJungleLow, 60, 200, {{kcWave, 1}, {kcSlideFrom, 6}, {kcSlideTime, 30}, {kcNoiseLayer, 10}, {kcDecay, 200}, {kcSustain, 0}, {kcRelease, 90}, {kcCrunch, 0}, {-1, 0}}},
    {"SHAKER", cgJungleLow, 100, 100, {{kcWave, 3}, {kcAttack, 15}, {kcDecay, 60}, {kcSustain, 0}, {kcRelease, 40}, {kcCrunch, 0}, {-1, 0}}},
    {"TRIBAL TOM", cgJungleLow, 45, 300, {{kcWave, 1}, {kcSlideFrom, 14}, {kcSlideTime, 120}, {kcNoiseLayer, 20}, {kcDecay, 400}, {kcSustain, 0}, {kcRelease, 200}, {kcEchoLevel, 15}, {kcEchoTime, 120}, {kcCrunch, 0}, {-1, 0}}},
    {"JUNGLE KICK", cgJungleLow, 40, 150, {{kcWave, 1}, {kcSlideFrom, 34}, {kcSlideTime, 50}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 80}, {kcCrunch, 0}, {-1, 0}}},
    {"TIKI BLOCK", cgJungleLow, 84, 80, {{kcWave, 4}, {kcFmAlgo, 4}, {kcFmRatioA, 5}, {kcFmRatioB, 1}, {kcFmRatioC, 5}, {kcFmDepth, 50}, {kcFmFeedback, 0}, {kcFmFall, 30}, {kcDecay, 70}, {kcSustain, 0}, {kcRelease, 40}, {kcCrunch, 0}, {-1, 0}}},
    {"CLAVES", cgJungleLow, 96, 80, {{kcWave, 1}, {kcSlideFrom, 2}, {kcSlideTime, 10}, {kcDecay, 60}, {kcSustain, 0}, {kcRelease, 30}, {kcCrunch, 0}, {-1, 0}}},
    {"RAIN STICK", cgJungleLow, 96, 1000, {{kcWave, 3}, {kcArp, 14}, {kcArpSpeed, 40}, {kcAttack, 300}, {kcDecay, 1000}, {kcSustain, 0}, {kcRelease, 400}, {kcCrunch, 0}, {kcLevel, 55}, {-1, 0}}},
};
enum { kNumChipPresets = sizeof(kChipPresets) / sizeof(kChipPresets[0]) };

// The drum kit: with DRUM KIT on, a key's note name picks the drum, in every octave, laid out like a standard drum map
// (C kick, D snare, F sharp closed hat, A sharp open hat, the toms on F G A, B crash). Each drum is a sound of its own.
struct ChipDrum { const char *name; int note; float level; struct { int p; float v; } set[10]; };
static const ChipDrum kChipKit[12] = {
    {"KICK", 48, 1.0f, {{kcWave, 1}, {kcSlideFrom, 30}, {kcSlideTime, 45}, {kcDecay, 180}, {kcSustain, 0}, {kcRelease, 80}, {-1, 0}}},
    {"RIM", 98, 0.7f, {{kcWave, 3}, {kcNoiseMetal, 1}, {kcDecay, 35}, {kcSustain, 0}, {kcRelease, 25}, {-1, 0}}},
    {"SNARE", 74, 0.9f, {{kcWave, 3}, {kcDecay, 140}, {kcSustain, 0}, {kcRelease, 90}, {kcSlideFrom, 6}, {kcSlideTime, 30}, {-1, 0}}},
    {"CLAP", 84, 0.8f, {{kcWave, 3}, {kcArp, 13}, {kcArpSpeed, 55}, {kcDecay, 120}, {kcSustain, 0}, {kcRelease, 60}, {-1, 0}}},
    {"TIGHT SNARE", 80, 0.8f, {{kcWave, 3}, {kcDecay, 75}, {kcSustain, 0}, {kcRelease, 50}, {-1, 0}}},
    {"LOW TOM", 48, 0.9f, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 120}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 100}, {kcNoiseLayer, 12}, {-1, 0}}},
    {"CLOSED HAT", 100, 0.55f, {{kcWave, 3}, {kcDecay, 45}, {kcSustain, 0}, {kcRelease, 30}, {-1, 0}}},
    {"MID TOM", 55, 0.9f, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 120}, {kcDecay, 240}, {kcSustain, 0}, {kcRelease, 100}, {kcNoiseLayer, 12}, {-1, 0}}},
    {"PEDAL HAT", 104, 0.5f, {{kcWave, 3}, {kcDecay, 25}, {kcSustain, 0}, {kcRelease, 20}, {-1, 0}}},
    {"HIGH TOM", 60, 0.9f, {{kcWave, 1}, {kcSlideFrom, 12}, {kcSlideTime, 100}, {kcDecay, 220}, {kcSustain, 0}, {kcRelease, 100}, {kcNoiseLayer, 12}, {-1, 0}}},
    {"OPEN HAT", 100, 0.55f, {{kcWave, 3}, {kcDecay, 320}, {kcSustain, 0}, {kcRelease, 120}, {-1, 0}}},
    {"CRASH", 92, 0.7f, {{kcWave, 3}, {kcSweep, -8}, {kcDecay, 1100}, {kcSustain, 0}, {kcRelease, 500}, {-1, 0}}},
};
// The TUNED HAT: with the kit on, the keys from kChipHatLo to kChipHatHi (FL calls them C5 to C7) are all the closed hat,
// a semitone apart, the top key the normal bright one and each key down a shade lower and darker. A roll drawn stepping
// up or down those keys slides in pitch, the way a trap hi-hat roll does. Every other key keeps the drum its name gives.
enum { kChipHatLo = 60, kChipHatHi = 84, kChipHatHome = 100 };       // home = the closed hat's own note: the top key IS the normal hat
static inline int chipDrumOf(int key) { return key >= kChipHatLo && key <= kChipHatHi ? 6 : ((key % 12) + 12) % 12; }

static inline void chipDrumValues(int drum, float out[kcNumParams]) {
    for (int i = 0; i < kcNumParams; i++) out[i] = kChipParams[i].def;
    for (const auto &s : kChipKit[drum].set) { if (s.p < 0) break; out[s.p] = s.v; }
}

// every control's value for one factory sound
static inline void chipPresetValues(int preset, float out[kcNumParams]) {
    for (int i = 0; i < kcNumParams; i++) out[i] = kChipParams[i].def;
    for (const auto &s : kChipPresets[preset].set) { if (s.p < 0) break; out[s.p] = s.v; }
}
// DRUM KIT SOUNDS: a kit drum's settings, loudness and pitch for its choice (0 = its built-in sound, 1.. = kChipKitSounds).
static inline int chipPresetNamed(const char *name) { for (int i = 0; i < kNumChipPresets; i++) { const char *a = kChipPresets[i].name, *b = name; while (*a && *a == *b) { a++; b++; } if (!*a && !*b) return i; } return -1; }
static inline void chipKitDrum(int drum, int choice, float out[kcNumParams], float &level, int &note) {
    const int pr = choice >= 1 && choice <= kNumKitSounds ? chipPresetNamed(kChipKitSounds[choice - 1].name) : -1;
    if (pr < 0) { chipDrumValues(drum, out); level = kChipKit[drum].level; note = kChipKit[drum].note; return; }
    chipPresetValues(pr, out); level = kChipKitSounds[choice - 1].level; note = kChipPresets[pr].note;
}

// What the window reads to draw the sound: the newest second or so of output, oldest first, and the note being played.
// A private Audio Unit property (ids from 64000 up are the plugin's own).
enum { kChipProperty_Scope = 64001, kChipScopeN = 2048, kChipProperty_UserWave = 64002 };
struct ChipScope { float hz; float sampleRate; unsigned count; float samples[kChipScopeN];
                   float notes[8]; float gains[8];
                   float landPos; float orbit; float roomX, roomZ; };
// landPos: where WAVE LAND's path is now (0..11 rows, travel included); orbit / roomX / roomZ: where the sound stands in
// the ROOM now (the orbit included), so the window can draw what is heard
// count: samples made so far (unchanged = the host has stopped asking for sound); notes/gains: each voice's pitch (MIDI note,
// slides included) and loudness, 0 = silent, for the NOTE CITY view

// the wave you draw for GAME BOY WAVE's YOUR OWN: 32 steps of 0..15, saved with the project (kChipProperty_UserWave)
struct ChipUserWave { unsigned char v[kChipWaveSteps]; };

// WAVE LAND: the twelve GAME BOY shapes laid side by side, in an order where each melts into the next (row 0 nearest)
static const int kChipLandRow[12] = {0, 3, 1, 8, 6, 7, 10, 2, 11, 4, 5, 9};
// SCULPT: the dents you make on the ball, saved with the project. A grid of latitude rows (south to north) by longitude
// columns, each -100 (pushed in) .. 100 (pulled out); the ball's radius there is 1 + 0.45 x dent/100 x depth
enum { kChipSculptLat = 16, kChipSculptLon = 32, kChipProperty_Sculpt = 64003 };
struct ChipSculpt { signed char h[kChipSculptLat][kChipSculptLon]; };
// the shapes the sculpt can start from: 0 a smooth ball, 1 spikes, 2 ridges, 3 lumps
static inline void chipSculptStart(int kind, ChipSculpt &s) {
    const double P = 3.14159265358979323846, ga = P * (3 - std::sqrt(5.0));
    for (int i = 0; i < kChipSculptLat; i++) for (int j = 0; j < kChipSculptLon; j++) {
        double lat = ((i + 0.5) / kChipSculptLat - 0.5) * P, lon = (j + 0.5) / kChipSculptLon * 2 * P, v = 0;
        double x = std::cos(lat) * std::cos(lon), y = std::sin(lat), z = std::cos(lat) * std::sin(lon);
        if (kind == 1) {                           // spikes all over, spread evenly (a golden-angle spiral of 26 points)
            double best = 0; for (int k = 0; k < 26; k++) { double sy = 1 - 2 * (k + 0.5) / 26, r = std::sqrt(1 - sy * sy), sx = r * std::cos(ga * k), sz = r * std::sin(ga * k);
                double ang = std::acos(std::max(-1.0, std::min(1.0, x * sx + y * sy + z * sz))); best = std::max(best, std::exp(-(ang / 0.16) * (ang / 0.16))); }
            v = 100 * best - 12;
        } else if (kind == 2) {                    // ridges round a tipped axis, like the rings of a shell
            double a = (x * 0.3 + y * 0.8 + z * 0.52) / std::sqrt(0.09 + 0.64 + 0.27); v = 60 * std::sin(9 * std::asin(std::max(-1.0, std::min(1.0, a))));
        } else if (kind == 3) {                    // a few broad lumps and hollows
            static const double c[6][4] = {{0.9, 0.2, 0.3, 70}, {-0.5, 0.7, 0.4, -60}, {0.1, -0.8, 0.6, 65}, {-0.6, -0.3, -0.7, 55}, {0.3, 0.5, -0.8, -50}, {-0.9, 0.1, 0.2, 60}};
            for (auto &q : c) { double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), d = (x * q[0] + y * q[1] + z * q[2]) / n, ang = std::acos(std::max(-1.0, std::min(1.0, d))); v += q[3] * std::exp(-(ang / 0.55) * (ang / 0.55)); }
        }
        s.h[i][j] = (signed char)std::lround(std::max(-100.0, std::min(100.0, v)));
    }
}

// YOUR SOUND: the window hands the plugin a dropped recording (kChipProperty_YourSound, set only: a ChipYourSoundHead then
// `frames` floats, mono, at `rate`; frames 0 forgets it). The plugin keeps it as recorded, saves it with the project, and
// 8-bitifies it for the keys off the audio thread whenever the YOUR SOUND controls move. kChipProperty_YourSoundInfo (read
// only) is what the window draws: its name, length and both waves as column peaks.
enum { kChipProperty_YourSound = 64004, kChipProperty_YourSoundInfo = 64005, kChipYourCols = 400 };
static const double kChipYourMaxSeconds = 20;          // a longer recording is cut to this
struct ChipYourSoundHead { unsigned frames; float rate; char name[64]; };
struct ChipYourSoundInfo { unsigned version; unsigned frames; float rate; float seconds; char name[64];
                           float before[kChipYourCols]; float after[kChipYourCols]; };    // 0..1, the loudest in each column

#define kChipViewFactoryClass "FrostChipViewFactory_14"
