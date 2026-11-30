// The pieces of the browser's Web Audio the DJ booth's effects are made of (ClaudeVoice/booth/deck.js THE PLUGINS),
// rebuilt sample for sample so the plugins sound like the booth: a biquad with Chromium's coefficients (its Q is in
// dB for low/high pass), a delay line read with linear interpolation (Chromium's DelayNode), setTargetAtTime's
// one-pole glide, the stereo panner's two-input law and the wave shaper's curve lookup.
#pragma once
#include <cmath>
#include <vector>
#include <algorithm>
#include "../../FrostSuite/kit/biquad.hpp"

namespace wa {

constexpr double kPi = 3.14159265358979323846;

// AudioParam.setTargetAtTime(v, t, tau): each sample moves 1 - e^(-1/(tau*sr)) of the way to the target
struct Glide {
    double v = 0, target = 0, k = 1;
    void setup(double sr, double tau) { k = 1.0 - std::exp(-1.0 / (tau * sr)); }
    void jump(double x) { v = target = x; }
    double next() { v += (target - v) * k; return v; }
    double stepN(int n) { v = target + (v - target) * std::pow(1.0 - k, n); return v; }   // n samples at once
};

// BiquadFilterNode, lowpass / highpass, coefficients as Chromium's biquad.cc sets them (cutoff over Nyquist, Q in dB):
// the suite's one biquad (FrostSuite/SUITE.md rule 1), frost::BiquadDF1 (direct form I) with webLowpass/webHighpass,
// run by runRawOut. It was wa::Biquad here until 2026-11-22 (old copy: ../attic/webaudio.hpp); the move was proven
// bit-identical (FrostSuite/tests/biquad_parity.cpp case 5, and the built plugin's render before/after).

// DelayNode: a ring the length of its maxDelayTime, read behind the write head with linear interpolation
struct Delay {
    std::vector<float> buf; size_t w = 0, n = 1;
    void setup(double sr, double maxSeconds) { n = (size_t)std::ceil(maxSeconds * sr) + 4; buf.assign(n, 0.0f); w = 0; }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    void write(float x) { buf[w] = x; w = w + 1 == n ? 0 : w + 1; }
    // the sample `frames` behind the one about to be written (frames >= 1)
    float read(double frames) const {
        frames = std::clamp(frames, 1.0, (double)(n - 3));
        double p = (double)w - frames; if (p < 0) p += (double)n;
        size_t i = (size_t)p; double f = p - (double)i; size_t j = i + 1 == n ? 0 : i + 1;
        return (float)(buf[i] + f * (buf[j] - buf[i]));
    }
    // DelayNode as the browser runs it outside a loop: the input is written first, then read `frames` behind it (0 =
    // the same sample)
    float readAfterWrite(double frames) const { return read(std::max(0.0, frames) + 1.0); }
};

// A DelayNode inside a feedback loop: the browser works audio out in blocks of 128 samples and breaks a loop at the
// delay, so what comes back round the loop reaches the delay's input one block later (measured against Chrome's own
// render, 2026-11-20: without it every repeat drifted 128 samples and the hot echo came out 19 dB off)
struct Quantum {
    float buf[128] = {}; int j = 0;
    float push(float x) { float y = buf[j]; buf[j] = x; j = (j + 1) & 127; return y; }
    void clear() { std::fill(buf, buf + 128, 0.0f); j = 0; }
};

// StereoPannerNode with a stereo input (the Web Audio spec's equal-power law for two channels)
inline void pan(double p, double inL, double inR, double &outL, double &outR) {
    p = std::clamp(p, -1.0, 1.0);
    double x = p <= 0 ? p + 1 : p, gl = std::cos(x * kPi / 2), gr = std::sin(x * kPi / 2);
    if (p <= 0) { outL = inL + inR * gl; outR = inR * gr; }
    else { outL = inL * gl; outR = inR + inL * gr; }
}

// The echo's WaveShaperNode: its curve is tanh(i/512 - 1) over 1025 points; the node reads it with linear
// interpolation and holds the end values past -1..1
struct Shaper {
    float curve[1025];
    Shaper() { for (int i = 0; i < 1025; i++) curve[i] = (float)std::tanh(i / 512.0 - 1.0); }
    double run(double x) const {
        double v = 512.0 * (x + 1.0);
        if (v <= 0) return curve[0];
        if (v >= 1024) return curve[1024];
        int i = (int)v; double f = v - i;
        return curve[i] + f * (curve[i + 1] - curve[i]);
    }
};

inline double expo(double a, double b, double v) { return a * std::pow(b / a, v); }

} // namespace wa
