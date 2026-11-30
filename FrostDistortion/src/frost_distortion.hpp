// FROST DISTORTION's sound engine. Header-only, plain C++17, no Audio Unit or Apple code, so the main Frost synth can
// include it as it is. One Engine per plugin instance; it keeps its own state for up to kMaxCh channels.
//
// Twelve kinds of distortion (the owner's picks, 2026-11-20: WARM, HARD and LO-FI, "everything" as the use; four more
// asked for the same day). The numbers are the saved MODE values, so new modes only ever go at the end.
//   WARM   SOFT  tanh soft clip                     TUBE  tanh with a bias: lopsided, adds even harmonics
//          TAPE  soft sigmoid between a treble lift and its exact inverse, so the highs squash first
//          GLUE  a gentler sigmoid with half the gain: thickens without sounding distorted
//   HARD   CLIP  hard clip                          FUZZ  hard clip with a bias and 12 dB more gain: square, buzzy
//          DIODE lopsided: the top bends round softly, the bottom stops hard and lower
//          FLIP  rectifier: the bottom half of the wave folds up (none at DRIVE 0, half-wave at 50, full-wave at 100), then a soft clip
//          FOLD  wavefolder: past the top the wave folds back down (a sine), so it gets brighter and synthy instead of louder
//   LO-FI  BITS  fewer bits (16 down to 3) of the signal's own peak, so a quiet track crunches like a loud one
//          RATE  sample-and-hold to a lower rate (down to ~1.2 kHz)
//          CRUSH both at once (16 down to 5 bits, down to ~2.3 kHz)
// WARM and HARD run 8x oversampled with first-order antiderivative anti-aliasing (ADAA), so the harmonics they make
// above the audio band are filtered off before they can fold back down as aliasing (`fdtest alias` measures it).
// LO-FI runs at the host rate on purpose: the folding IS the sound of an old sampler. Every mode leaves at the same
// latency (kLatency samples) and the clean signal is delayed to match, so CLEAN + DISTORTED add without comb filtering.
// Controls: DRIVE, TONE (a tilt around 800 Hz, +-6 dB), DISTORTED (wet), CLEAN (dry), OUTPUT (+-12 dB) and AUTO LEVEL,
// which keeps the distorted sound about as loud as what came in: a table measured with the engine itself at -18 dBFS
// (frost_distortion_comp.h; `fdtest calibrate` writes it, `fdtest test` checks it still matches) moves at once with the
// knobs, and a slow (~1 s) loudness match to the input corrects it for a quieter or hotter track.
// Shape knobs: BIAS (how lopsided the curve is: even harmonics), CLEAN LOWS (below 5..400 Hz the sound goes AROUND the
// distortion untouched, so an 808's low end stays clean) and HIGH CUT (a low-pass on the distorted sound, 20 kHz down
// to 1.5 kHz, tames fizz).
#pragma once
#include <cmath>
#include <vector>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include "../../FrostSuite/kit/biquad.hpp"   // frost::BiquadF, the suite's one Biquad (SUITE.md rule 6)

namespace frostdist {

enum Mode { kSoft, kTube, kTape, kClip, kFuzz, kFlip, kBits, kRate, kGlue, kDiode, kFold, kCrush, kModeCount };
inline bool oversampled(int m) { return m != kBits && m != kRate && m != kCrush; }

constexpr int kMaxCh = 2;
constexpr int kOS = 8;
// Three linear-phase half-band stages each way: 63 taps between 1x and 2x (passes 20 kHz, stops from 28 kHz at a
// 48 kHz host), 23 between 2x and 4x, 15 between 4x and 8x. ADAA delays by half an 8x sample; the last down filter is
// the 15-tap one smoothed by [0.5 0.5] (another half), and kPad 8x samples make the round trip a whole number of host
// samples: 8x total 7 + 0.5 + 7.5 + 5 = 20, 4x 11 + 10 + 11 = 32, 2x 31 + 16 + 31 = 78, host 39.
constexpr int kN1 = 63, kN2 = 23, kN3 = 15, kPad = 5;
constexpr int kLatency = 39;
constexpr int kCompPoints = 21;                 // AUTO LEVEL table: DRIVE 0, 5, ..., 100 %
constexpr int kScopeN = 4096;                   // the window's waveform: the last kScopeN samples of channel 1

}  // namespace frostdist

#include "frost_distortion_comp.h"

namespace frostdist {

inline double besselI0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
inline std::vector<float> halfband(int n, double beta, double scale = 1) {
    std::vector<double> h(n); double c = (n - 1) / 2.0, sum = 0;
    for (int i = 0; i < n; i++) {
        double x = i - c, sinc = x == 0 ? 1.0 : std::sin(M_PI * 0.5 * x) / (M_PI * 0.5 * x);
        double r = x / c, w = besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
        h[i] = 0.5 * sinc * w; sum += h[i];
    }
    std::vector<float> out(n); for (int i = 0; i < n; i++) out[i] = (float)(h[i] / sum * scale);
    return out;
}
inline std::vector<float> smoothed(const std::vector<float> &h) {   // h convolved with [0.5 0.5]
    std::vector<float> o(h.size() + 1, 0.f);
    for (size_t i = 0; i < h.size(); i++) { o[i] += 0.5f * h[i]; o[i + 1] += 0.5f * h[i]; }
    return o;
}

struct Fir {   // direct form, doubled history so the taps read one contiguous run
    const float *h = nullptr; int n = 0, p = 0; std::vector<float> z;
    void init(const std::vector<float> &taps) { h = taps.data(); n = (int)taps.size(); z.assign(2 * n, 0.f); p = 0; }
    void clear() { std::fill(z.begin(), z.end(), 0.f); p = 0; }
    void push(float x) { p = p == 0 ? n - 1 : p - 1; z[p] = x; z[p + n] = x; }
    float out() const { const float *q = &z[p]; float s = 0; for (int k = 0; k < n; k++) s += h[k] * q[k]; return s; }
};

struct OnePole {   // first-order filter from the analog (b0 s + b1) / (a0 s + a1) by the bilinear transform
    float b0 = 1, b1 = 0, a1 = 0, s = 0;
    void set(double B0, double B1, double A0, double A1, double fs, double fWarp) {
        double k = 2 * M_PI * fWarp / std::tan(M_PI * fWarp / fs);   // prewarp at fWarp
        double d = A0 * k + A1;
        b0 = (float)((B0 * k + B1) / d); b1 = (float)((B1 - B0 * k) / d); a1 = (float)((A1 - A0 * k) / d);
    }
    float run(float x) { float y = b0 * x + s; s = b1 * x - a1 * y; return y; }
    void clear() { s = 0; }
};

// The second-order Butterworth low- and high-pass (RBJ, transposed direct form II, float coefficients and state) is the
// suite's one Biquad, frost::BiquadF (FrostSuite/kit/biquad.hpp), held under 0.45 fs with no floor (lo 0, hiFrac 0.45).
// Its own copy until 2026-11-22 is in attic/frost_distortion-own-Biquad-2026-11-22.hpp; the move is bit-identical.
using Biquad = frost::BiquadF;
constexpr double kBqLo = 0, kBqHiFrac = 0.45;

// the curves and their antiderivatives (for ADAA), in double
inline double logcosh(double x) { double a = std::fabs(x); return a + std::log1p(std::exp(-2 * a)) - M_LN2; }
inline double clip1(double x) { return std::min(1.0, std::max(-1.0, x)); }
inline double clipF(double x) { double a = std::fabs(x); return a <= 1 ? 0.5 * x * x : a - 0.5; }
inline double alg(double e) { return e / std::sqrt(1 + e * e); }
inline double algF(double e) { return std::sqrt(1 + e * e); }
constexpr double kDiodeLow = 0.6;   // DIODE's bottom stops at -0.6, its top bends round toward +1
inline double diode(double u) { return u >= 0 ? 1 - std::exp(-u) : -kDiodeLow * (1 - std::exp(u / kDiodeLow)); }
inline double diodeF(double u) { return u >= 0 ? u + std::exp(-u) - 1 : -kDiodeLow * u + kDiodeLow * kDiodeLow * (std::exp(u / kDiodeLow) - 1); }
constexpr double kTubeBias = 0.35, kTubeT = 0.33637554433049297;   // tanh(0.35)
constexpr double kFuzzBias = 0.3;

struct Params {
    float drive = 0.4f, tone = 0.5f, wet = 1.0f, dry = 0.0f, outDb = 0.0f;   // drive/tone/wet/dry 0..1
    float bias = 0, lows = 0, highCut = 0;                                    // the shape knobs, 0..1 (0 = off)
    int mode = kSoft;
    bool autoLevel = true;
    bool adaptive = true;   // AUTO LEVEL's slow loudness match to the input (tests turn it off to show what it adds)
    int warmup = 4096;      // samples of sound the loudness match hears before it moves (tests set 0 to show the onset overshoot)
};

inline double lowsHz(float k) { return 5.0 * std::pow(80.0, std::clamp(k, 0.f, 1.f)); }                 // 5 .. 400 Hz
inline double highCutHz(float k) { return 20000.0 * std::pow(1500.0 / 20000.0, std::clamp(k, 0.f, 1.f)); }   // 20 k .. 1.5 kHz

class Engine {
public:
    Params p;
    std::atomic<float> level{0};       // output loudness 0..1 (fast attack, 150 ms release) for the window
    std::atomic<float> peak{0};        // the loudest output sample since the window last took it (it swaps in 0)
    std::atomic<uint32_t> clips{0};    // blocks in which the output reached full scale (0 dBFS) - the CLIP light

    void prepare(double sampleRate, int channels) {
        fs = sampleRate; nch = std::clamp(channels, 1, kMaxCh);
        hu1 = halfband(kN1, 8.0, 2); hu2 = halfband(kN2, 8.0, 2); hu3 = halfband(kN3, 8.0, 2);
        hd1 = halfband(kN1, 8.0); hd2 = halfband(kN2, 8.0); hd3 = smoothed(halfband(kN3, 8.0));
        for (auto &c : ch) {
            c.up1.init(hu1); c.up2.init(hu2); c.up3.init(hu3); c.dn3.init(hd3); c.dn2.init(hd2); c.dn1.init(hd1);
            c.dly.assign(kLatency + 1, 0.f);
            // TAPE's treble lift (1 + s/(s+w)) = (2s + w)/(s + w) and its exact inverse, at 8x, corner 3 kHz
            double w = 2 * M_PI * 3000.0;
            c.pre.set(2, w, 1, w, fs * kOS, 3000); c.de.set(1, w, 2, w, fs * kOS, 3000);
            c.dc.set(1, 0, 1, 2 * M_PI * 8.0, fs, 8);       // 8 Hz high-pass: the bias modes make DC
            c.dcLo.set(1, 0, 1, 2 * M_PI * 8.0, fs, 8);     // and BIAS makes some in LO-FI
            c.toneLp.set(0, 2 * M_PI * 800.0, 1, 2 * M_PI * 800.0, fs, 800);
        }
        relCoef = (float)std::exp(-1.0 / (0.150 * fs));
        adCoef = std::exp(-1.0 / (1.0 * fs));   // the loudness match listens over about a second
        afCoef = std::exp(-1.0 / (0.05 * fs));  // and a quick one over 50 ms, used just after a change
        pkRel = (float)std::exp(-1.0 / (0.05 * fs));
        for (auto &c : ch) { c.bHoldN = (int)(0.1 * fs); c.bRel = (float)std::exp(-1.0 / (0.3 * fs)); }
        smCoef = (float)std::exp(-1.0 / (0.020 * fs));
        fadeLen = std::max(1, (int)(0.010 * fs));
        cur = prev = std::clamp(p.mode, 0, kModeCount - 1); fade = fadeLen;
        snapSmoothers();
        clear();
    }
    void clear() {
        for (auto &c : ch) { c.up1.clear(); c.up2.clear(); c.up3.clear(); c.dn3.clear(); c.dn2.clear(); c.dn1.clear();
            std::fill(c.dly.begin(), c.dly.end(), 0.f); std::fill(c.ring, c.ring + kPad, 0.f); c.ri = 0; c.di = 0;
            c.pre.clear(); c.de.clear(); c.dc.clear(); c.dcLo.clear(); c.toneLp.clear(); c.hpA1.reset(); c.hpA2.reset(); c.lpB1.reset(); c.lpB2.reset(); c.hpB1.reset(); c.hpB2.reset(); c.hc.reset();
            c.hold = 0; c.holdPh = 1; c.prevS = 0; c.prevE = 0; c.bEnv = 0; c.bHoldLeft = 0; }
        env = 0; fIn = fWet = 0; pIn = pWet = 0; corr = 1; retune(); level.store(0, std::memory_order_relaxed); peak.store(0, std::memory_order_relaxed);
        std::fill(scClean, scClean + kScopeN, 0.f); std::fill(scOut, scOut + kScopeN, 0.f);
        setFilters();
    }
    void snapSmoothers() {
        sDrive = p.drive; sTone = p.tone; sWet = p.wet; sDry = p.dry; sOut = p.outDb; sAuto = p.autoLevel ? 1.f : 0.f;
        sBias = p.bias; sLows = p.lows; sHigh = p.highCut; setFilters();
    }
    static int latency() { return kLatency; }
    float corrNow() const { return corr; }   // the loudness match's gain now (for tests)
    void setInputChannels(int n) { nIn = std::clamp(n, 1, kMaxCh); }

    // the window's waveform: copies the last n (<= kScopeN) samples of the clean sound (as it is heard, kLatency late)
    // and of the output, oldest first. Called from another thread: a torn copy only ever costs one odd frame.
    void copyScope(float *clean, float *outp, int n) const {
        n = std::min(n, kScopeN); int w = scW.load(std::memory_order_acquire);
        for (int i = 0; i < n; i++) { int j = (w - n + i + kScopeN) % kScopeN; clean[i] = scClean[j]; outp[i] = scOut[j]; }
    }

    // in/out: arrays of channel pointers (in and out may be the same buffers)
    void process(const float *const *in, float *const *out, int n) {
        int want = std::clamp(p.mode, 0, kModeCount - 1);
        if (want != cur) { prev = cur; cur = want; fade = 0; retune(); }
        // a big move of a knob the AUTO LEVEL table does not know (or of DRIVE) since the last retune: listen again
        if (std::fabs(p.drive - rDrive) > 0.05f || std::fabs(p.bias - rBias) > 0.05f || std::fabs(p.lows - rLows) > 0.05f ||
            std::fabs(p.highCut - rHigh) > 0.05f) retune();
        // CLEAN LOWS and HIGH CUT move their filters once a block, glided over ~20 ms
        float bk = std::min(1.f, n / (0.020f * (float)fs));
        sLows += bk * (p.lows - sLows); sHigh += bk * (p.highCut - sHigh);
        setFilters();
        // each shape knob at 0 is not in the path at all (its filters keep running, so turning it up is smooth)
        float hcMix = std::min(1.f, sHigh * 20), lowMix = std::min(1.f, sLows * 20);
        int w = scW.load(std::memory_order_relaxed); bool clipped = false; float blockPeak = 0;
        for (int i = 0; i < n; i++) {
            sDrive += (1 - smCoef) * (p.drive - sDrive); sTone += (1 - smCoef) * (p.tone - sTone);
            sWet += (1 - smCoef) * (p.wet - sWet); sDry += (1 - smCoef) * (p.dry - sDry);
            sOut += (1 - smCoef) * (p.outDb - sOut); sAuto += (1 - smCoef) * ((p.autoLevel ? 1.f : 0.f) - sAuto);
            sBias += (1 - smCoef) * (p.bias - sBias);
            float f = fade >= fadeLen ? 1.f : (float)fade / fadeLen; if (fade < fadeLen) fade++; else prev = cur;
            Shape a = shapeFor(prev, sDrive, sBias), b = shapeFor(cur, sDrive, sBias);
            bool both = a.mode != b.mode;
            float comp = 1;
            if (sAuto > 1e-4f) { float ca = compGain(prev, sDrive), cb = compGain(cur, sDrive); comp = 1 + sAuto * ((ca + f * (cb - ca)) - 1); }
            float tilt = (sTone - 0.5f) * 2;   // -1..1
            float gLo = std::pow(10.f, -tilt * 6 / 20), gHi = std::pow(10.f, tilt * 6 / 20);
            float gOut = std::pow(10.f, sOut / 20);
            float aCorr = p.adaptive ? 1 + sAuto * (corr - 1) : 1.f;
            float pk = 0, late0 = 0, y0 = 0;
            double inE = 0, wetE = 0; float inPk = 0, wetPk = 0;
            float xin[kMaxCh];   // read every input first: a mono input may share its buffer with output 0
            for (int c = 0; c < nch; c++) xin[c] = in[std::min(c, nIn - 1)][i];
            for (int c = 0; c < nch; c++) {
                Chan &k = ch[c];
                float x = xin[c];
                // CLEAN LOWS: only what is above the split is distorted; the lows go round it (taken from the late copy)
                float xh = x + lowMix * (k.hpA2.run(k.hpA1.run(x)) - x);
                // --- WARM and HARD: up to 8x, the curve, back down
                float a1[2], a2[4], a3[8];
                k.up1.push(xh); a1[0] = k.up1.out(); k.up1.push(0); a1[1] = k.up1.out();
                for (int j = 0; j < 2; j++) { k.up2.push(a1[j]); a2[2 * j] = k.up2.out(); k.up2.push(0); a2[2 * j + 1] = k.up2.out(); }
                for (int j = 0; j < 4; j++) { k.up3.push(a2[j]); a3[2 * j] = k.up3.out(); k.up3.push(0); a3[2 * j + 1] = k.up3.out(); }
                for (int j = 0; j < 8; j++) {
                    float s = a3[j];
                    float ya = a.os ? a.run(s, k) : 0.f;
                    float yb = !b.os ? 0.f : both ? b.run(s, k) : ya;
                    k.prevS = s;
                    float y = ya + f * (yb - ya);
                    float d = k.ring[k.ri]; k.ring[k.ri] = y; k.ri = k.ri + 1 == kPad ? 0 : k.ri + 1;
                    a3[j] = d;
                }
                for (int j = 0; j < 4; j++) { k.dn3.push(a3[2 * j]); a2[j] = k.dn3.out(); k.dn3.push(a3[2 * j + 1]); }
                for (int j = 0; j < 2; j++) { k.dn2.push(a2[2 * j]); a1[j] = k.dn2.out(); k.dn2.push(a2[2 * j + 1]); }
                k.dn1.push(a1[0]); float osOut = k.dn1.out(); k.dn1.push(a1[1]);
                osOut = k.dc.run(osOut);
                // --- delay line: the clean signal and the LO-FI input, both kLatency late
                k.dly[k.di] = x; int r = k.di + 1; if (r > kLatency) r = 0; float late = k.dly[r]; k.di = r;
                float lateLow = lowMix * k.lpB2.run(k.lpB1.run(late)), lateHigh = late + lowMix * (k.hpB2.run(k.hpB1.run(late)) - late);
                float la = a.os ? 0.f : lofi(a, lateHigh, k), lb = b.os ? 0.f : (both ? lofi(b, lateHigh, k) : la);
                float lf = la + f * (lb - la); float lfd = k.dcLo.run(lf); lf += std::min(1.f, sBias * 20) * (lfd - lf);
                float wet = (osOut + lf) * comp + lateLow;
                float cut = k.hc.run(wet); wet += hcMix * (cut - wet);   // HIGH CUT
                inE += (double)late * late; wetE += (double)wet * wet;   // the input as it lines up with the distorted sound
                // TONE: tilt around 800 Hz (flat at the middle)
                float lo = k.toneLp.run(wet); wet = gLo * lo + gHi * (wet - lo);
                inPk = std::max(inPk, std::fabs(late)); wetPk = std::max(wetPk, std::fabs(wet));
                float y = (wet * aCorr * sWet + late * sDry) * gOut;
                out[c][i] = y;
                pk = std::max(pk, std::fabs(y));
                if (c == 0) { late0 = late; y0 = y; }
            }
            env = pk > env ? pk : env * relCoef;
            blockPeak = std::max(blockPeak, pk); clipped |= pk >= 1.0f;
            scClean[w] = late0; scOut[w] = y0; w = w + 1 == kScopeN ? 0 : w + 1;
            matchLoudness(inE, wetE, inPk, wetPk);
        }
        scW.store(w, std::memory_order_release);
        level.store(std::min(1.f, env), std::memory_order_relaxed);
        if (blockPeak > peak.load(std::memory_order_relaxed)) peak.store(blockPeak, std::memory_order_relaxed);
        if (clipped) clips.fetch_add(1, std::memory_order_relaxed);
    }

    // the AUTO LEVEL gain for a mode at a drive, from the measured table (linear)
    static float compGain(int mode, float drive) {
        float x = std::clamp(drive, 0.f, 1.f) * (kCompPoints - 1); int i = std::min((int)x, kCompPoints - 2); float t = x - i;
        float db = kCompDb[mode][i] + t * (kCompDb[mode][i + 1] - kCompDb[mode][i]);
        return std::pow(10.f, db / 20);
    }

private:
    struct Chan {
        Fir up1, up2, up3, dn3, dn2, dn1; std::vector<float> dly; int di = 0;
        float ring[kPad] = {}; int ri = 0;
        OnePole pre, de, dc, dcLo, toneLp; float hold = 0, holdPh = 1;
        Biquad hpA1, hpA2, lpB1, lpB2, hpB1, hpB2, hc;   // CLEAN LOWS' 4th-order Linkwitz-Riley split (highs now, lows kLatency late) and HIGH CUT
        float bEnv = 0, bRel = 0.9999f; int bHoldLeft = 0, bHoldN = 4800;   // BITS: the signal's own peak, held 0.1 s
        float prevS = 0, prevE = 0;   // the curve's last input, for ADAA
    };
    struct Shape {
        int mode = kSoft; bool os = true; float g = 1, k = 0, k2 = 1; double b = 0;   // b: BIAS, in the curve's units
        template <class F, class Fd> static float adaa(double u0, double u1, F f, Fd F1) {
            double du = u1 - u0;
            return (float)(std::fabs(du) > 1e-6 ? (F1(u1) - F1(u0)) / du : f(0.5 * (u0 + u1)));
        }
        // BIAS slides the curve sideways and back down, so silence stays silence: f(u + b) - f(b), and its antiderivative
        template <class F, class Fd> float adaaB(double u0, double u1, F f, Fd F1) const {
            if (b == 0) return adaa(u0, u1, f, F1);
            double bb = b, fb = f(bb);
            return adaa(u0, u1, [&](double u) { return f(u + bb) - fb; }, [&](double u) { return F1(u + bb) - fb * u; });
        }
        float run(float s, Chan &c) const {
            double u1 = (double)s * g, u0 = (double)c.prevS * g;
            switch (mode) {
                case kSoft: return adaaB(u0, u1, [](double u) { return std::tanh(u); }, logcosh);
                case kTube: return adaaB(u0, u1, [](double u) { return std::tanh(u + kTubeBias) - kTubeT; },
                                         [](double u) { return logcosh(u + kTubeBias) - kTubeT * u; });
                case kClip: return adaaB(u0, u1, clip1, clipF);
                case kFuzz: return adaaB(u0, u1, [](double u) { return clip1(u + kFuzzBias) - kFuzzBias; },
                                         [](double u) { return clipF(u + kFuzzBias) - kFuzzBias * u; });
                case kFlip: { double cn = 1 - 2.0 * k;   // the negative half is scaled by cn: 1 none, 0 half-wave, -1 full-wave
                    return adaaB(u0, u1, [cn](double u) { return std::tanh(u >= 0 ? u : cn * u); },
                                 [cn](double u) { return u >= 0 ? logcosh(u) : std::fabs(cn) < 1e-9 ? 0.0 : logcosh(cn * u) / cn; }); }
                case kTape: { float e1 = c.pre.run((float)u1), e0 = c.prevE; c.prevE = e1;
                    float y = adaaB(e0, e1, alg, algF);
                    return c.de.run(y); }
                case kGlue: return adaaB(u0, u1, alg, algF);
                case kDiode: return adaaB(u0, u1, diode, diodeF);
                case kFold: return adaaB(u0, u1, [](double u) { return std::sin(u); }, [](double u) { return 1 - std::cos(u); });
            }
            return s;
        }
    };
    static float db(float x) { return std::pow(10.f, x / 20); }
    static Shape shapeFor(int mode, float d, float bias) {
        Shape s; s.mode = mode; s.os = oversampled(mode);
        s.b = s.os ? 0.8 * bias : 0.5 * bias;
        switch (mode) {
            case kSoft: case kTube: case kTape: case kClip: s.g = db(d * 36); break;
            case kFuzz: s.g = db(12 + d * 36); break;
            case kFlip: s.g = db(d * 12); s.k = d; break;     // rectify first, then a soft clip: stays loud at full drive
            case kGlue: s.g = db(d * 18); break;
            case kDiode: s.g = db(6 + d * 30); break;
            case kFold: s.g = 1 + 15 * d * d; break;          // times the input: a few folds at full drive
            case kBits: s.k = 16 - 13 * d; break;              // bits
            case kRate: s.k = 1 + 40 * d * d; break;           // samples held
            case kCrush: s.k = 16 - 11 * d; s.k2 = 1 + 20 * d * d; break;
        }
        return s;
    }
    static float bits(float x, float nbits, float bias, Chan &c) {
        // the steps are a share of the signal's own peak, so a quiet track crunches like a loud one; BIAS moves the
        // step grid by up to half a step (lopsided rounding)
        float ax = std::fabs(x);
        if (ax >= c.bEnv) { c.bEnv = ax; c.bHoldLeft = c.bHoldN; } else if (c.bHoldLeft > 0) c.bHoldLeft--; else c.bEnv *= c.bRel;
        float top = std::exp2(std::ceil(std::log2(std::max(c.bEnv, 1e-4f)) * 4) / 4);   // 1.5 dB steps: a held note keeps one set of levels
        float q = std::pow(2.f, nbits - 1) / top;
        return bias == 0 ? std::round(x * q) / q : (std::round(x * q + bias) - bias) / q;
    }
    static float hold(float x, float every, Chan &c) {   // take a new sample every `every` samples (fractional), hold it between
        c.holdPh += 1.f / every; if (c.holdPh >= 1) { c.holdPh -= std::floor(c.holdPh); c.hold = x; }
        return c.hold;
    }
    static float lofi(const Shape &s, float x, Chan &c) {
        if (s.mode == kBits) { return bits(x, s.k, (float)s.b, c); }
        if (s.mode == kCrush) { float bx = bits(x, s.k, (float)s.b, c); return hold(bx, s.k2, c); }
        return hold(x, s.k, c);
    }
    void setFilters() {
        double fl = lowsHz(sLows), fh = highCutHz(sHigh);
        for (auto &c : ch) {
            for (Biquad *b : {&c.hpA1, &c.hpA2, &c.hpB1, &c.hpB2}) b->highpass(fl, M_SQRT1_2, fs, kBqLo, kBqHiFrac);
            for (Biquad *b : {&c.lpB1, &c.lpB2}) b->lowpass(fl, M_SQRT1_2, fs, kBqLo, kBqHiFrac);
            c.hc.lowpass(fh, M_SQRT1_2, fs, kBqLo, kBqHiFrac); }
    }

    double fs = 48000; int nch = 2, nIn = 2;
    std::vector<float> hu1, hu2, hu3, hd1, hd2, hd3;
    Chan ch[kMaxCh];
    int cur = kSoft, prev = kSoft, fade = 0, fadeLen = 480;
    float sDrive = 0, sTone = 0.5f, sWet = 1, sDry = 0, sOut = 0, sAuto = 1, smCoef = 0.999f, relCoef = 0.999f, env = 0;
    float sBias = 0, sLows = 0, sHigh = 0;
    // AUTO LEVEL, slow half: the table is right for a -18 dBFS signal; a quieter or hotter one distorts less or more, so
    // the distorted sound's loudness is matched to the input's over about a second (held in silence).
    // After a change of MODE or a big move of a knob (a STARTING POINT, say) the old match is wrong for the new sound -
    // carried over it came out up to 22 dB loud for a second (2026-11-20, seen as the new CLIP light flashing) - so it
    // starts listening again: for the first ~20 ms it may only turn DOWN, then a 50 ms match takes over and hands over
    // to the slow one across a second. A fresh start is the same (the distorted sound arrives kLatency late, so reading
    // the input before it came out ~5 dB hot for the first 10 ms).
    void retune() { eIn = eWet = 0; fIn = fWet = 0; warm = 0; warmF = 0; since = 0; held = std::min(1.f, corr);
        rDrive = p.drive; rBias = p.bias; rLows = p.lows; rHigh = p.highCut; }
    void matchLoudness(double inE, double wetE, float inPk, float wetPk) {
        pIn = std::max(inPk, pIn * pkRel); pWet = std::max(wetPk, pWet * pkRel);
        matchCorr(inE, wetE);
        // for half a second after a change the distorted sound may not peak more than 3 dB over the input (the table is
        // calibrated at -18 dBFS: switching a quiet track into FUZZ came out ~27 dB loud for the 20 ms before the match)
        if (p.warmup > 0 && since < (int)(0.5 * fs) && pWet > 1e-6f) corr = std::min(corr, 1.41f * pIn / pWet);
    }
    void matchCorr(double inE, double wetE) {
        eIn = adCoef * eIn + (1 - adCoef) * inE; eWet = adCoef * eWet + (1 - adCoef) * wetE;
        fIn = afCoef * fIn + (1 - afCoef) * inE; fWet = afCoef * fWet + (1 - afCoef) * wetE;
        int fastWarm = std::min(1024, p.warmup);
        if (inE > 0) { if (warm < p.warmup) warm++; if (warmF < fastWarm) warmF++; }
        if (since < (int)fs) since++;
        if (warmF < fastWarm || fIn <= 1e-7 * nch || fWet <= 1e-12) { corr = held; return; }
        double cf = std::clamp(std::sqrt(fIn / fWet), 0.125, 8.0);
        if (warm < p.warmup || eIn <= 1e-7 * nch || eWet <= 1e-12) { corr = (float)cf; return; }
        double cs = std::clamp(std::sqrt(eIn / eWet), 0.125, 8.0), k = std::min(1.0, since / fs);
        corr = (float)std::exp((1 - k) * std::log(cf) + k * std::log(cs));
    }
    double eIn = 0, eWet = 0, adCoef = 0.99998; float corr = 1; int warm = 0;
    double fIn = 0, fWet = 0, afCoef = 0.9996; int warmF = 0, since = 0; float held = 1;
    float pIn = 0, pWet = 0, pkRel = 0.9996f;
    float rDrive = 0, rBias = 0, rLows = 0, rHigh = 0;
    float scClean[kScopeN] = {}, scOut[kScopeN] = {}; std::atomic<int> scW{0};
};

}  // namespace frostdist
