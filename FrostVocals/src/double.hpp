#pragma once
// FROST: VOCAL DOUBLE -- one voice made to sound like a stack of takes: two or four copies, each a few cents sharp or
// flat, each a little late, spread left and right around the untouched voice in the middle.
// Pedal shape (FrostSuite/kit/pedal.hpp): its own FL plugin AND the DOUBLE block of Frost Vocals, one source.
// Each copy is a short delay line read by two crossfading read points that slide (a slide = a steady few cents of
// pitch), plus a slow drift so no two words are doubled the same way. reset() restarts the slide and the drift.
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace vocaldouble {

inline constexpr const char *kVoices[] = {"Two", "Four"};
enum { kVoicesP, kDetune, kDelay, kWidth, kMix, kNumParams };
inline constexpr frost::Param kParams[] = {
    {"Voices", 0, 1, 0, frost::Unit::Indexed, kVoices},
    {"Detune", 0, 50, 10, frost::Unit::Generic},          // cents each copy sits off the voice
    {"Delay", 0, 200, 22, frost::Unit::Milliseconds},     // how late the first copy is; the others are spaced from it
    {"Width", 0, 100, 100, frost::Unit::Percent},
    {"Mix", 0, 100, 50, frost::Unit::Percent},            // 50 = copies as loud as the voice; 100 = copies only
};
inline constexpr frost::PedalInfo kInfo = {"Vocal Double", "FVDb", "VocalDouble", kParams, std::size(kParams), frost::Io::Stereo};

class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        sr = sampleRate; size = 1; while (size < (int)(sr * 0.5)) size <<= 1;
        line.assign(size, 0.f); win = 0.045 * sr; reset();
    }
    void reset() {
        std::fill(line.begin(), line.end(), 0.f); w = 0;
        for (int v = 0; v < 4; v++) { ph[v] = 0.13 * v; lfo[v] = 0.21 * v; }
        dSm = delayMs; detSm = detune; wSm = width; mSm = mix;
    }
    void set(int id, float v) {
        switch (id) {
            case kVoicesP: voices = v >= 0.5f ? 4 : 2; break;
            case kDetune: detune = std::clamp((double)v, 0.0, 50.0); break;
            case kDelay: delayMs = std::clamp((double)v, 0.0, 200.0); break;
            case kWidth: width = std::clamp(v * 0.01, 0.0, 1.0); break;
            case kMix: mix = std::clamp(v * 0.01, 0.0, 1.0); break;
        }
    }
    int latency() const { return 0; }
    double tail() const { return 0.4; }
    void process(float *L, float *R, int n) {
        static const double kSign[4] = {+1, -1, -0.62, +0.62}, kTime[4] = {1.0, 1.37, 0.71, 1.83}, kPan[4] = {-1, +1, +0.55, -0.55},
                            kRate[4] = {0.31, 0.43, 0.57, 0.23};
        const double a = 1 - std::exp(-1.0 / (0.03 * sr));
        for (int i = 0; i < n; i++) {
            dSm += (delayMs - dSm) * a; detSm += (detune - detSm) * a; wSm += (width - wSm) * a; mSm += (mix - mSm) * a;
            float in = 0.5f * (L[i] + R[i]);
            line[w] = in;
            double wl = 0, wr = 0;
            for (int v = 0; v < voices; v++) {
                double ratio = std::exp2(kSign[v] * detSm / 1200.0);
                ph[v] += (1.0 - ratio) / win; ph[v] -= std::floor(ph[v]);           // the slide, as a share of the window
                lfo[v] += kRate[v] / sr; lfo[v] -= std::floor(lfo[v]);
                double base = 2 + dSm * 0.001 * sr * kTime[v] + (0.0004 * sr) * (1 + std::sin(6.283185307179586 * lfo[v]));
                double p1 = ph[v], p2 = p1 + 0.5; if (p2 >= 1) p2 -= 1;
                double g1 = std::sin(3.141592653589793 * p1), g2 = std::sin(3.141592653589793 * p2);    // sin^2 pair sums to 1
                double y = g1 * g1 * read(base + p1 * win) + g2 * g2 * read(base + p2 * win);
                double pan = kPan[v] * wSm, gl = std::sqrt(0.5 * (1 - pan)), gr = std::sqrt(0.5 * (1 + pan));
                wl += y * gl; wr += y * gr;
            }
            double gw = std::min(1.0, 2 * mSm) * (voices == 4 ? 1.0 : 1.4142135623730951), gd = mSm <= 0.5 ? 1.0 : 2 * (1 - mSm);
            L[i] = (float)(gd * L[i] + gw * wl); R[i] = (float)(gd * R[i] + gw * wr);
            w = (w + 1) & (size - 1);
        }
    }

private:
    double read(double dl) const {
        double p = (double)w - dl; long i = (long)std::floor(p); double f = p - i; const int m = size - 1;
        double xm = line[(i - 1) & m], x0 = line[i & m], x1 = line[(i + 1) & m], x2 = line[(i + 2) & m];
        double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    double sr = 48000, win = 2160; int size = 1, w = 0, voices = 2;
    std::vector<float> line; double ph[4] = {0, 0, 0, 0}, lfo[4] = {0, 0, 0, 0};
    double detune = 10, delayMs = 22, width = 1, mix = 0.5, dSm = 22, detSm = 10, wSm = 1, mSm = 0.5;
};

}  // namespace vocaldouble
