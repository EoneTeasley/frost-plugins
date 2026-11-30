#pragma once
// FROST SUITE KIT: the one Kaiser-windowed-sinc low-pass FIR for an oversampled engine's step back down to the output
// rate. Gain 1 at DC, -6 dB at the OUTPUT's half rate; measured by the test at beta 8 (os 2..8): -0.8 dB at 0.45 of the
// output rate, -21 dB at 0.55, -60 dB or lower from 0.60 up.
// Designed for (and bit-for-bit the same coefficients as) FrostChip/src/chip.hpp's and LookAtMe/src/frost808.hpp's
// design(); FrostSuite/tests/fir_test.cpp proves that at every oversampling factor 1..16. Include THIS path; never
// copy the loop. (PedalCircuits/src/audio.hpp audio::lowpass is the other Kaiser design, behind StreamOversampler:
// odd length, cut-off 0.45 fs, beta 10. The test measures the two against each other.)
#include <algorithm>
#include <cmath>
#include <vector>

namespace frost {

// fir: filled with tapsPerOs * os taps (even length, centre between two taps), normalised so the taps sum to 1.
// os <= 1: one tap of 1.0 (no filter).
// Keep the arithmetic below exactly as it is: chip.hpp and frost808.hpp ship sounds whose bytes depend on it (the
// sum is its own statement so the compiler cannot fuse it into a multiply-add; the Bessel series stops at k = 29).
inline void kaiserLowpassFIR(std::vector<double> &fir, int os, int tapsPerOs = 24, double beta = 8.0) {
    if (os <= 1) { fir.assign(1, 1.0); return; }
    const double pi = 3.14159265358979323846;
    const int taps = tapsPerOs * os;
    fir.assign(taps, 0.0);
    auto besselI0 = [](double x) {
        double s = 1, t = 1;
        for (int k = 1; k < 30; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    };
    const double fc = 0.5 / os, m = (taps - 1) / 2.0, i0beta = besselI0(beta);
    double sum = 0;
    for (int i = 0; i < taps; i++) {
        const double x = i - m;
        const double sinc = x == 0 ? 2 * fc : std::sin(2 * pi * fc * x) / (pi * x);
        const double win = besselI0(beta * std::sqrt(std::max(0.0, 1 - (x / m) * (x / m)))) / i0beta;
        fir[i] = sinc * win;
        sum += fir[i];
    }
    for (double &c : fir) c /= sum;
}

} // namespace frost
