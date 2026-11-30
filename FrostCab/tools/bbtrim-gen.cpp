// Writes src/bbtrim-table.hpp: how loud the Bassbreaker 15 head itself is (its "Head only" output, nothing after it) at
// each Gain x Master x input level, so the cab's level trim can follow the head's REAL level instead of a guess per knob.
// Why (2026-11-26): the owner asked Frost Cab to "Match its level" (the Bassbreaker played 17-28 dB under the other heads).
// A flat +18 clipped turned up (+10 dBFS); falls per knob (0523e8f39b) added up past where the amp saturates, so turning
// a knob up there made it QUIETER (review: 47 steps), and missed the cab's own Input. The table is measured, then made
// non-decreasing along every axis (a real amp never gets quieter turning up; a dip would be ripple in the measurement).
// Run: bash tools/build-bbtrim.sh (rewrites the header; read its diff before keeping it).
#include "../../FrostAmps/src/bassbreaker15.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace bassbreaker15;

int main() {
    const double sr = 48000;
    const int N = (int)(1.5 * sr), blk = 128;
    std::vector<float> chord(N);   // the cabtest reference: six strings plucked together, a 1 s decay, 0.15 V
    for (int i = 0; i < N; i++) { double t = i / sr, e = std::exp(-2 * std::fmod(t, 1.0)), v = 0;
        for (double f : {82.4, 123.5, 164.8, 207.7, 246.9, 329.6}) v += std::sin(2 * M_PI * f * t + f);
        chord[i] = (float)(0.15 * e * v / 3); }
    const int nG = 9, nM = 9, nT = 13;   // Gain, Master 0..10 by 1.25; input -24..+48 dB by 6 (the rig's Input + the head's)
    static double r[nG][nM][nT];
    for (int g = 0; g < nG; g++) for (int m = 0; m < nM; m++) for (int t = 0; t < nT; t++) {
        Engine e; e.prepare(sr, blk);
        e.set(pOutput, (float)kHeadOut); e.set(pGain, g * 1.25f); e.set(pMaster, m * 1.25f); e.reset();
        const float k = (float)std::pow(10.0, (-24 + 6 * t) / 20.0);
        std::vector<float> L(N); for (int i = 0; i < N; i++) L[i] = chord[i] * k;
        for (int at = 0; at < N; at += blk) e.process(L.data() + at, L.data() + at, std::min(blk, N - at));
        double s = 0; int n0 = (int)(0.05 * sr); for (int i = n0; i < N; i++) s += (double)L[i] * L[i];
        r[g][m][t] = std::max(-200.0, 10 * std::log10(s / (N - n0) + 1e-30));
    }
    int fixed = 0;   // non-decreasing along each axis, in turn (running max)
    for (int pass = 0; pass < 3; pass++) {
        for (int g = 0; g < nG; g++) for (int m = 0; m < nM; m++) for (int t = 1; t < nT; t++) if (r[g][m][t] < r[g][m][t - 1]) { r[g][m][t] = r[g][m][t - 1]; fixed++; }
        for (int g = 0; g < nG; g++) for (int t = 0; t < nT; t++) for (int m = 1; m < nM; m++) if (r[g][m][t] < r[g][m - 1][t]) { r[g][m][t] = r[g][m - 1][t]; fixed++; }
        for (int m = 0; m < nM; m++) for (int t = 0; t < nT; t++) for (int g = 1; g < nG; g++) if (r[g][m][t] < r[g - 1][m][t]) { r[g][m][t] = r[g - 1][m][t]; fixed++; }
    }
    FILE *f = std::fopen("../src/bbtrim-table.hpp", "w");
    std::fprintf(f, "// WRITTEN BY tools/bbtrim-gen.cpp (bash tools/build-bbtrim.sh); do not edit by hand. The Bassbreaker 15 head's own\n"
                    "// level, rms dBFS of its Head-only output for the cabtest chord, at Gain x Master 0..10 by 1.25 and input -24..+48 dB by 6.\n"
                    "#pragma once\nnamespace frostcab::bbtrim {\ninline constexpr int kG = %d, kM = %d, kT = %d;\n"
                    "inline constexpr float kStep = 1.25f, kT0 = -24, kTStep = 6;\ninline constexpr float kLevel[kG][kM][kT] = {\n", nG, nM, nT);
    for (int g = 0; g < nG; g++) { std::fprintf(f, "    {\n");
        for (int m = 0; m < nM; m++) { std::fprintf(f, "        {");
            for (int t = 0; t < nT; t++) std::fprintf(f, "%s%.2ff", t ? ", " : "", r[g][m][t]);
            std::fprintf(f, "},\n"); }
        std::fprintf(f, "    },\n"); }
    std::fprintf(f, "};\n}  // namespace frostcab::bbtrim\n");
    std::fclose(f);
    std::printf("wrote src/bbtrim-table.hpp: %d levels, %d raised to keep the table non-decreasing; defaults (Gain 5, Master 4, 0 dB) %.1f dBFS, Gain 10 Master 10 0 dB %.1f\n",
                nG * nM * nT, fixed, r[4][3][4] + (r[4][4][4] - r[4][3][4]) * 0.2, r[8][8][4]);
}
