// 8-BITIFY: any recorded sound (a shotgun, a voice, a door) redone the way Frost Chip makes sound.
// Owner 2026-11-23: "you should be able to drag a sound into frost chip to 8 bitify it". This is the sound half; the
// plugin's drag-in will call the same function, so the offline tool (`chiptool bitify`) and the plugin agree.
//
// What it does, in chip terms:
//   VOLUME  the sound's loudness is read 60 times a second and held for that 60th in the chip's 16 volume steps (CRUNCH)
//   WAVE    the recording played back like a sample channel: held at a low rate (RATE) with 16 levels, its shape
//           measured against that 60th's loudness so quiet tails keep their shape instead of vanishing
//   NOISE   Frost Chip's own 15-bit shift-register noise, clocked faster when the sound is brighter (how often it
//           crosses zero in that 60th), at the same stepped volume; NOISE sets how much of it replaces the wave
// The result peaks where the original did.
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include "chip.hpp"

namespace chip {

struct BitifySettings {
    double rate = 11025;     // the wave's playback rate, Hz (lower = grittier)
    int levels = 16;         // the wave's levels (16 = 4 bits)
    double noise = 0.5;      // 0 = only the recording, 1 = only the chip's noise
    bool metal = false;      // the noise's short 93-step loop (a metallic buzz) instead of hiss
};

inline std::vector<float> bitify(const std::vector<float> &in, double fs, const BitifySettings &s) {
    const size_t n = in.size(); std::vector<float> out(n, 0.0f);
    if (!n) return out;
    const size_t fr = std::max<size_t>(1, (size_t)std::lround(fs / 60.0));   // one 60th of a second
    const size_t nf = (n + fr - 1) / fr;
    std::vector<double> env(nf, 0.0), zc(nf, 0.0);
    double envMax = 0, peakIn = 0;
    for (size_t f = 0; f < nf; f++) {
        size_t a = f * fr, b = std::min(n, a + fr); double e = 0; int c = 0;
        for (size_t i = a; i < b; i++) { e += (double)in[i] * in[i]; if (i > a && ((in[i] >= 0) != (in[i - 1] >= 0))) c++; peakIn = std::max(peakIn, (double)std::fabs(in[i])); }
        env[f] = std::sqrt(e / (double)(b - a)); zc[f] = c * fs / (double)(b - a); envMax = std::max(envMax, env[f]);
    }
    if (envMax <= 0) return out;
    const double hold = fs / std::max(100.0, std::min(fs, s.rate));          // input samples per held step
    const int L = std::max(2, s.levels);
    Noise nz; double held = 0, holdPh = hold;                                  // start by taking a sample
    for (size_t f = 0; f < nf; f++) {
        const double vol = std::floor(env[f] / envMax * 15.0 + 0.5) / 15.0;  // the 16 volume steps
        const double shapeScale = env[f] > 1e-9 ? 1.0 / (env[f] * 2.5) : 0.0; // the wave measured against this 60th's loudness
        const double nHz = std::min(std::max(zc[f] * 2.0, 200.0), 400000.0);  // brighter sound, faster noise clock
        const double ninc = nHz / fs;
        size_t a = f * fr, b = std::min(n, a + fr);
        for (size_t i = a; i < b; i++) {
            if ((holdPh += 1.0) >= hold) {
                holdPh -= hold;
                double sh = std::max(-1.0, std::min(1.0, in[i] * shapeScale));
                held = std::floor((sh * 0.5 + 0.5) * (L - 1) + 0.5) / (L - 1) * 2.0 - 1.0;   // L levels, -1..1
            }
            const double w = held, z = nz.step(ninc, s.metal);
            out[i] = (float)(vol * ((1.0 - s.noise) * w + s.noise * z));
        }
    }
    double peakOut = 0; for (float v : out) peakOut = std::max(peakOut, (double)std::fabs(v));
    if (peakOut > 0) { const double g = peakIn / peakOut; for (float &v : out) v = (float)(v * g); }
    return out;
}

// YOUR SOUND in the plugin: the recording as dropped (any rate, any level) -> its peak brought to 1, moved to the engine's
// rate, then 8-bitified with the YOUR SOUND controls. The plugin's worker and the checks both make the keys' sound here.
inline BitifySettings yourSettings(const float *v) {
    BitifySettings s; s.noise = std::max(0.0, std::min(1.0, v[kcDropNoise] / 100.0)); s.rate = v[kcDropRate]; s.metal = v[kcDropMetal] >= 0.5f; return s;
}
inline std::vector<float> yourSound(const std::vector<float> &rec, double recRate, double fs, const BitifySettings &s) {
    if (rec.empty() || recRate <= 0 || fs <= 0) return {};
    double pk = 0; for (float x : rec) pk = std::max(pk, (double)std::fabs(x));
    if (pk <= 0) return {};
    const size_t n = (size_t)std::max(1.0, std::floor(rec.size() * fs / recRate));
    std::vector<float> x(n);
    for (size_t i = 0; i < n; i++) {
        const double t = i * recRate / fs; const size_t j = std::min((size_t)t, rec.size() - 1), k = std::min(j + 1, rec.size() - 1); const double f = t - (double)j;
        x[i] = (float)((rec[j] * (1 - f) + rec[k] * f) / pk);
    }
    return bitify(x, fs, s);
}

} // namespace chip
