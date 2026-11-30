// FROST PIANO: the sums of a string's loop, shared by the piano's strings (src/piano.hpp) and the Clavinet's
// (src/clav.hpp). A string here is a delay line the sound runs round, with two small filters in it: an all-pass that
// sets the fraction of a sample (its tuning) and a low-pass that makes it die. These say how long each of those holds
// the sound back at a pitch, and how much the low-pass takes, so a loop can be cut to the exact length of its note.
// One owner (FrostSuite SUITE.md rule 1): moved here from piano.hpp on 2026-11-25, when the Clavinet needed them too.
#pragma once
#include <cmath>
#include <cstdint>

namespace piano {

constexpr double kPi = 3.14159265358979323846;

inline double keyHz(int key) { return 440.0 * std::pow(2.0, (key - 69) / 12.0); }

// a fixed number 0..1 for (seed, a, b): which way a key or a string wandered. The same every time.
inline double wander(unsigned seed, unsigned a, unsigned b) {
    uint32_t h = seed * 0x9E3779B1u ^ (a + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (b + 0x165667B1u) * 0xC2B2AE35u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h / 4294967296.0;
}

// ---- the loop's filters, as delays (in samples) and gains at w radians per sample
// the all-pass (a + z^-1) / (1 + a z^-1)
inline double allpassDelay(double a, double w) {
    return -(std::atan2(-std::sin(w), a + std::cos(w)) - std::atan2(-a * std::sin(w), 1 + a * std::cos(w))) / w;
}
// the low-pass (1 - p) / (1 - p z^-1)
inline double lossDelay(double p, double w) { return std::atan2(p * std::sin(w), 1 - p * std::cos(w)) / w; }
inline double lossGain(double p, double w) { return (1 - p) / std::sqrt(1 - 2 * p * std::cos(w) + p * p); }
// the tuning all-pass's coefficient for a delay of `frac` samples at w (its own delay at that pitch, found exactly)
inline double tuningCoef(double frac, double w) {
    double d = frac, coef = (1 - d) / (1 + d);
    for (int it = 0; it < 6; it++) { d += frac - allpassDelay(coef, w); coef = (1 - d) / (1 + d); }
    return coef;
}

}  // namespace piano
