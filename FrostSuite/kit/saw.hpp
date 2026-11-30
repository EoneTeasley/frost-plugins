// THE FROST SUITE'S ONE SAWTOOTH (SUITE.md rule 1: one owner, included by path): a ramp whose jump is rounded over one
// sample either side (the correction known as polyBLEP), so it does not fold back as a naive ramp does. Plain numbers,
// no state: the caller keeps the phase.
//   phase += step; if (phase >= 1) phase -= 1;  y = frost::saw(phase, step);      // phase 0..1, step = hz / sampleRate
//   frost::sawJump(phase, step) is the correction alone (0 away from the jump), for a pulse or a second edge.
// Written for Frost Strings 2026-11-25 (a section is many of these). Frost Synth Bass (FrostSynthBass/src/synth.hpp)
// had typed the same correction out a day earlier; its sawAt / pulseAt call this file since 2026-11-25 12:21, and Frost
// Trap's cymbal squares (its old blep()) call sawJump<double> since the same day. suite-check's TWIN rule "polyBLEP
// rounded jump" turns any new copy red.
#pragma once

namespace frost {

template <class T> inline T sawJump(T phase, T step) {
    if (phase < step) { const T u = phase / step; return u + u - u * u - 1; }
    if (phase > 1 - step) { const T u = (phase - 1) / step; return u * u + u + u + 1; }
    return 0;
}
template <class T> inline T saw(T phase, T step) { return 2 * phase - 1 - sawJump(phase, step); }

}  // namespace frost
