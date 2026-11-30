// FROST SUITE KIT: the plucked string. ONE copy for every plugin that plucks one (SUITE.md rule 1): a delay line the length
// of the note, what comes back round it read between two samples (a straight line between them, or an all-pass that
// keeps the top in tune), a one-pole low-pass in the loop (so the top dies faster than the low end), a loop gain that
// glides to its damping when the note is let go (a step in it ticks), and the pluck pushed in: a short bump and the same
// bump upside down a little later, its echo off the bridge.
// Moved here 2026-11-25 on William's word ("Share one", asked whether Frost Funk Bass and Frost Acoustic Bass should share
// their two copies), from FrostBass/src/bass.hpp `Str` and FrostAcousticBass/src/abass.hpp's voice. Each engine still sets
// its own string up at a strike (how long it rings, how dull, how it is tuned): this is the part every sample runs.
// Frost Funk Bass renders bit for bit as it did before the move (FrostAcousticBass/README "The string").
// THREE plugins play this string: Frost Funk Bass (FrostBass/src/bass.hpp, Linear), Frost Acoustic Bass
// (FrostAcousticBass/src/abass.hpp, AllPass) and Frost Piano's Clavinet (FrostPiano/src/clav.hpp, AllPass, which also
// reads `w - 1` for the sample just written). A change here changes all three: render each one's test notes before and
// after and `cmp` them (FrostBass tools/render, FrostAcousticBass tools/abtest takes, the Clavinet's own renders), and
// say in the change which of them moved on purpose.
#pragma once
#include <cmath>

namespace frost {

struct PluckString {
    enum Fraction { Linear, AllPass };   // how the fraction of a sample is read: Linear (Funk Bass) or AllPass (in tune at the top)
    Fraction fraction = AllPass;
    float *line = nullptr;   // the delay line, a power of two long (the caller owns it and passes its mask to step)
    int w = 0;               // where the next sample is written
    int whole = 100;         // whole samples round the loop
    float frac = 0;          // Linear: the fraction of a sample past `whole`
    float ap = 0, apIn = 0, apOut = 0;   // AllPass: its coefficient (1-f)/(1+f) for a fraction f in [0.5, 1.5), and its state
    float keep = 0.99f;      // the loss a trip (the low end's)
    float pole = 0.3f, lp = 0;   // the loop low-pass and its state
    float gain = 1;          // the loop gain now: 1 held, gliding to the damping when let go
    // the pluck: `push` high, `pulseLen` samples long, round (raised cosine) or a triangle; its echo `echo` samples later
    // at `echoGain` the other way up. pulseAt counts from 0 at the strike.
    float push = 0, echoGain = 1;
    int pulseAt = 1 << 30, pulseLen = 2, echo = 1;
    bool round = true;

    bool plucking() const { return pulseAt < pulseLen + echo; }
    static float bump(int k, int len, bool round) {
        return k < 0 || k >= len ? 0.0f : round ? 0.5f * (1 - std::cos(6.2831853f * (k + 0.5f) / len)) : 1 - std::fabs(2.0f * k / len - 1);
    }
    // one sample round the loop: gainTo is 1 while held (or the damping it falls to a trip), glide how far it moves a sample
    float step(int mask, float gainTo, float glide) {
        float back;
        if (fraction == Linear) {
            const float a = line[(w - whole) & mask], b = line[(w - whole - 1) & mask];
            back = a + (b - a) * frac;
        } else {
            const float x = line[(w - whole) & mask];
            back = ap * (x - apOut) + apIn; apIn = x; apOut = back;
        }
        lp += (1 - pole) * (back - lp);
        gain += (gainTo - gain) * glide;
        float y = keep * gain * lp;
        if (pulseAt < pulseLen + echo) { y += push * (bump(pulseAt, pulseLen, round) - echoGain * bump(pulseAt - echo, pulseLen, round)); pulseAt++; }
        line[w & mask] = y; w = (w + 1) & mask;
        return y;
    }
};

}  // namespace frost
