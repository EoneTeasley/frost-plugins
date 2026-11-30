// THE FROST SUITE'S ONE LADDER FILTER (SUITE.md rule 1: one owner, included by path), and the soft drive that goes
// with it. A four-pole resonant low-pass, as a synth's or an envelope pedal's: four one-pole stages in a row with
// feedback from the last back to the first. "Circuits are guides": the feedback is worked out in closed form from
// where the four stages stand, so no sample waits on its own answer and nothing iterates. Plain numbers, no
// allocation: safe in any audio path.
//   frost::Ladder f;  f.place(hz, sampleRate);  y = f.run(x, k, ceiling);  f.reset();
//     k        the feedback: 0 none ... 4 where it whistles
//     ceiling  a soft cap inside the loop (0 none): keeps a high k singing and not running away
//   The low end falls by 1 / (1 + k) as k rises, as a real ladder's does; multiply x by (1 + k) to keep it, or by less.
//   frost::softDrive(x, push)  x pushed into a smooth ceiling and brought back by sqrt(push): 1 = clean
// Written for Frost Synth Bass 2026-11-25. Frost Funk Bass (FrostBass/src/bass.hpp, its envelope filter and its drive)
// typed the same two pieces out a day earlier and is the legacy copy: move it onto this file at its next build.
#pragma once
#include <cmath>

namespace frost {

struct Ladder {
    double stage[4] = {0, 0, 0, 0};
    double G = 0.02;   // each stage's own gain at this cutoff: g / (1 + g), g = tan(pi hz / sr)

    void reset() { for (double &s : stage) s = 0; }
    void place(double hz, double sampleRate) {
        const double g = std::tan(3.141592653589793 * hz / sampleRate);
        G = g / (1 + g);
    }
    inline double run(double x, double k, double ceiling = 0) {
        const double G2 = G * G;
        const double lag = (1 - G) * (G2 * G * stage[0] + G2 * stage[1] + G * stage[2] + stage[3]);   // what the last stage will say, before this sample
        double y = (x - k * lag) / (1 + k * G2 * G2);
        y = y / (1 + ceiling * std::fabs(y));
        for (double &st : stage) {
            const double step = (y - st) * G;
            y = st + step;
            st = y + step;
        }
        return y;
    }
};

template <class T> inline T softDrive(T x, T push) {
    x *= push;
    return x / std::sqrt(1 + x * x) / std::sqrt(push);
}

}  // namespace frost
