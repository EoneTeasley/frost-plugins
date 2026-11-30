// The Blue Box + Phase 90 plugin's knob tapers and the Phase 90's bias trimmer: plain math, one owner, read by the
// light engine (src/bluebox90.hpp) AND the offline reference circuits (src/circuits.hpp, src/octaves.hpp), so the two
// can never turn the same knob differently. No mna, no allocation.
#pragma once
#include <algorithm>
#include <cmath>

namespace pedals {

// reverse-log speed rheostat: full 500k at knob 0 (slowest), falling exponentially to 0 at knob 1
inline double revLog(double k) { return (std::pow(10.0, 2 * (1 - k)) - 1) / 99.0; }

// The 250k trimmer is set by ear on a real Phase 90 (to the JFETs' pinch-off). bias < 0 = set it the way the
// build guides say: so the LFO swings the gates from just below pinch-off (-1.8 V) to ~0.3 V above it.
// GR (DC) = Thevenin of the trimmer (VZ*(1-b), 250k*b*(1-b)) + 1M, against 3.9M from the LFO's mid (~4.97 V).
inline double autoBias(double vz = 5.147, double xmid = 4.97, double vto = -1.8) {
    double target = vz + vto + 0.155, lo = 0, hi = 1;
    for (int i = 0; i < 60; i++) {
        double b = (lo + hi) / 2, tw = vz * (1 - b), rth = 250e3 * b * (1 - b) + 1e6;
        double gr = (tw / rth + xmid / 3.9e6) / (1 / rth + 1 / 3.9e6);
        (gr > target ? lo : hi) = b;
    }
    return (lo + hi) / 2;
}

// audio-taper level pot: knob 0..1 -> fraction of the track from the bottom (each octave voice's slider)
inline double audioTaper(double k) { k = std::min(1.0, std::max(0.0, k)); return (std::pow(10.0, 2 * k) - 1) / 99.0; }

} // namespace pedals
