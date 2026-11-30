// WAV in/out (PCM 16/24/32, float 32, extensible) and an oversampling FIR (Kaiser windowed sinc).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>

// No fused multiply-add inside the streaming oversampler: whether the compiler fuses depends on what it inlines
// where, so the same engine rounded differently in a plugin and in its test (FrostCab presets 3-4 differed by 1e-3
// through a Plexi). Unfused, the loop gives the same bits in every binary.
#if defined(__clang__)
#define FROST_NO_FMA _Pragma("clang fp contract(off)")
#else
#define FROST_NO_FMA
#endif


namespace audio {

struct Wav { int rate = 44100, ch = 1; std::vector<float> mono; };

inline Wav readWav(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) throw std::runtime_error("open " + path);
    std::vector<uint8_t> b; uint8_t buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    auto u16 = [&](size_t o) { return (uint32_t)b[o] | (uint32_t)b[o + 1] << 8; };
    auto u32 = [&](size_t o) { return u16(o) | u16(o + 2) << 16; };
    if (b.size() < 12 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) throw std::runtime_error("not a wav");
    Wav w; int fmt = 0, bits = 0; size_t data = 0, dlen = 0;
    for (size_t o = 12; o + 8 <= b.size();) {
        uint32_t len = u32(o + 4);
        if (!memcmp(&b[o], "fmt ", 4)) {
            fmt = u16(o + 8); w.ch = u16(o + 10); w.rate = u32(o + 12); bits = u16(o + 22);
            if (fmt == 0xFFFE) fmt = u16(o + 8 + 24);
        } else if (!memcmp(&b[o], "data", 4)) { data = o + 8; dlen = std::min<size_t>(len, b.size() - data); }
        o += 8 + len + (len & 1);
    }
    int bps = bits / 8; size_t frames = dlen / (bps * w.ch);
    w.mono.resize(frames);
    for (size_t i = 0; i < frames; i++) {
        double s = 0;
        for (int c = 0; c < w.ch; c++) {
            size_t o = data + (i * w.ch + c) * bps; double v;
            if (fmt == 3 && bits == 32) { float x; memcpy(&x, &b[o], 4); v = x; }
            else if (bits == 16) v = (int16_t)u16(o) / 32768.0;
            else if (bits == 24) { int32_t x = (int32_t)(b[o] << 8 | b[o + 1] << 16 | b[o + 2] << 24) >> 8; v = x / 8388608.0; }
            else if (bits == 32) v = (int32_t)u32(o) / 2147483648.0;
            else throw std::runtime_error("wav format");
            s += v;
        }
        w.mono[i] = (float)(s / w.ch);
    }
    return w;
}

inline void writeWav(const std::string &path, const std::vector<float> &x, int rate) {   // mono float32
    FILE *f = fopen(path.c_str(), "wb"); if (!f) throw std::runtime_error("write " + path);
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    uint32_t dl = x.size() * 4;
    fwrite("RIFF", 1, 4, f); w32(36 + dl); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(1); w32(rate);
    w32(rate * 4); w16(4); w16(32); fwrite("data", 1, 4, f); w32(dl); fwrite(x.data(), 4, x.size(), f); fclose(f);
}

inline double besselI0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }

// lowpass FIR at cutoff fc (fraction of the high rate's Nyquist = 1), length L, Kaiser beta
inline std::vector<double> lowpass(int L, double fc, double beta) {
    std::vector<double> h(L); double m = (L - 1) / 2.0, sum = 0;
    for (int i = 0; i < L; i++) {
        double t = i - m, s = t == 0 ? fc : std::sin(M_PI * fc * t) / (M_PI * t);
        double r = 2.0 * i / (L - 1) - 1; h[i] = s * besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
        sum += h[i];
    }
    for (auto &v : h) v /= sum;
    return h;
}

struct Oversampler {
    int R; std::vector<double> h;
    explicit Oversampler(int r) : R(r) { h = lowpass(64 * r + 1, 0.9 / r, 10.0); }  // passband to 0.45 fs, -100 dB stop
    std::vector<double> up(const std::vector<float> &x) const {
        size_t n = x.size() * R; std::vector<double> y(n, 0.0); int L = h.size(), half = L / 2;
        for (size_t i = 0; i < n; i++) {
            double s = 0;
            // y[i] = R * sum_k h[k] * z[i - k + half], z nonzero every R samples
            long j0 = (long)i + half; int k0 = j0 % R;
            for (int k = k0; k < L; k += R) { long j = (j0 - k) / R; if (j >= 0 && j < (long)x.size()) s += h[k] * x[j]; }
            y[i] = s * R;
        }
        return y;
    }
    std::vector<float> down(const std::vector<double> &y) const {
        size_t n = y.size() / R; std::vector<float> x(n); int L = h.size(), half = L / 2;
        for (size_t i = 0; i < n; i++) {
            double s = 0; long c = (long)i * R + half;
            for (int k = 0; k < L; k++) { long j = c - k; if (j >= 0 && j < (long)y.size()) s += h[k] * y[j]; }
            x[i] = (float)s;
        }
        return x;
    }
};

// THE ONE STREAMING OVERSAMPLER (FrostSuite/SUITE.md rule 1): one base-rate sample in, R sub-steps of core(u) at the
// high rate, one sample out. Before 2026-11-22 this run loop was written five times (octavia.hpp's fast one, and
// fuzzface.hpp, engine.hpp, ds1_circuit.hpp, octavia_circuit.hpp's plain ones); this is octavia's fast form, moved.
// core receives the upsampled value already scaled by R (as every copy did). Taps are float, the rings are doubled so a
// read never wraps, and the dot products are written so the compiler vectorises them. latency() is in base samples.
struct StreamOversampler {
    int R = 1, L = 1, np = 8, nd = 16, nx = 9, ny = 17, xi = 0, yi = 0;
    std::vector<double> h, ub; std::vector<float> hp, hd, xh, yh;

    // tapsPerR: 32 (the light pedals) or 64 (Oversampler's filter, the circuit references): passband to 0.45 fs
    // beta: the Kaiser window (10 = Oversampler's filter; the Plexi keeps its own 9)
    void prepare(int r, int tapsPerR = 32, double beta = 10.0) {
        R = std::max(1, r);
        h = R > 1 ? lowpass(tapsPerR * R + 1, 0.9 / R, beta) : std::vector<double>{1.0}; L = (int)h.size();
        np = ((L + R - 1) / R + 7) / 8 * 8; hp.assign((size_t)R * np, 0.f);     // each phase's taps reversed, padded old end
        for (int ph = 0; ph < R; ph++) for (int m = 0; ph + m * R < L; m++) hp[(size_t)ph * np + (np - 1 - m)] = (float)h[ph + m * R];
        nd = (L + 15) / 16 * 16; hd.assign(nd, 0.f);                            // the down filter reversed, padded in front
        for (int k = 0; k < L; k++) hd[nd - 1 - k] = (float)h[k];
        nx = np + 1; ny = nd + R; ub.assign(R, 0.0);
        xh.assign(2 * nx, 0.f); yh.assign(2 * ny, 0.f);
        reset();
    }
    void reset() { std::fill(xh.begin(), xh.end(), 0.f); std::fill(yh.begin(), yh.end(), 0.f); xi = yi = 0; }
    int latency() const { return (L - 1) / R; }

    template <class F> double process(double x, F &&core) {
        FROST_NO_FMA
        if (++xi == nx) xi = 0;
        xh[xi] = xh[xi + nx] = (float)x;
        const float *xp = &xh[xi + nx - (np - 1)];                               // the oldest of the np inputs a phase reads
        if (R == 4) dot4(hp.data(), np, xp, ub.data());
        else for (int ph = 0; ph < R; ph++) ub[ph] = dot(&hp[(size_t)ph * np], xp, np);
        for (int ph = 0; ph < R; ph++) {
            const double y = core(ub[ph] * R);
            if (++yi == ny) yi = 0;
            yh[yi] = yh[yi + ny] = (float)y;
        }
        return dot16(hd.data(), &yh[yi + ny - (R - 1) - (nd - 1)], nd);         // centred on this sample's phase 0
    }

    static double dot(const float *a, const float *b, int n) {                  // n a multiple of 8
        FROST_NO_FMA
        float s[8] = {};
        for (int i = 0; i < n; i += 8) for (int j = 0; j < 8; j++) s[j] += a[i + j] * b[i + j];
        return ((double)(s[0] + s[4]) + (s[1] + s[5])) + ((double)(s[2] + s[6]) + (s[3] + s[7]));
    }
    static double dot16(const float *a, const float *b, int n) {                // n a multiple of 16
        FROST_NO_FMA
        float s[16] = {};
        for (int i = 0; i < n; i += 16) for (int j = 0; j < 16; j++) s[j] += a[i + j] * b[i + j];
        double t = 0;
        for (int j = 0; j < 8; j++) t += (double)(s[j] + s[j + 8]);
        return t;
    }
    static void dot4(const float *h, int n, const float *x, double *u) {        // all four phases in one read (R = 4)
        FROST_NO_FMA
        float s[4][8] = {};
        for (int i = 0; i < n; i += 8)
            for (int j = 0; j < 8; j++) {
                const float v = x[i + j];
                s[0][j] += h[i + j] * v; s[1][j] += h[n + i + j] * v; s[2][j] += h[2 * n + i + j] * v; s[3][j] += h[3 * n + i + j] * v;
            }
        for (int k = 0; k < 4; k++)
            u[k] = ((double)(s[k][0] + s[k][4]) + (s[k][1] + s[k][5])) + ((double)(s[k][2] + s[k][6]) + (s[k][3] + s[k][7]));
    }
};

} // namespace audio
