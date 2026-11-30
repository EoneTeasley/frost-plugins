// THE FROST SUITE'S ONE BIQUAD (SUITE.md rule 1). Before 2026-11-22 ten plugins each wrote their own `struct Biquad`
// (FrostRoom, FrostCompressor, FrostDistortion, FrostTuner, FrostBoothFX, and the Tube Screamer, Spring Reverb, Bass
// Maker, Tape Echo and Uni-Vibe pedals); new code includes THIS file, and the old ones move onto it in the backfix.
// Designs are Robert Bristow-Johnson's "Audio EQ Cookbook". Transposed direct form II in double, so coefficients may
// change between blocks without a click. Plain numbers, no allocation: safe in any audio path.
//
// The pieces (2026-11-22 round 2: each addition reproduces a named old copy bit for bit, tests/biquad_parity.cpp):
//   BiquadDesign<T>   the coefficients and every design. Designs work in double and round to T once, in set().
//   BiquadT<T>        transposed direct form II (z1, z2).   frost::Biquad = BiquadT<double>, frost::BiquadF = <float>
//   BiquadDF1T<T>     direct form I (x1, x2, y1, y2) with the |y| < 1e-30 flush.   BiquadDF1 / BiquadDF1F
// The RBJ designs take an optional cutoff floor `lo` (Hz) and ceiling `hiFrac` (of sr); the defaults 1 Hz and 0.49 are
// what the kit always did. FrostCompressor: lo 5, hiFrac 0.45. FrostRoom: lo 5. FrostDistortion: lo 0, hiFrac 0.45.
#pragma once
#include <cmath>
#include <complex>

namespace frost {

template <class T> struct BiquadDesign {
    T b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // normalised: a0 = 1

    void identity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    // ---- RBJ cookbook designs. f in Hz, sr in Hz, q the filter Q, db the gain of a peak or shelf.
    void lowpass(double f, double q, double sr, double lo = 1, double hiFrac = 0.49) { auto w = pre(f, sr, lo, hiFrac);
        double al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass(double f, double q, double sr, double lo = 1, double hiFrac = 0.49) { auto w = pre(f, sr, lo, hiFrac);
        double al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void peak(double f, double q, double db, double sr, double lo = 1, double hiFrac = 0.49) {
        auto w = pre(f, sr, lo, hiFrac); double A = std::pow(10, db / 40);
        double al = std::sin(w) / (2 * q), c = std::cos(w);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void lowshelf(double f, double q, double db, double sr, double lo = 1, double hiFrac = 0.49) {
        auto w = pre(f, sr, lo, hiFrac); double A = std::pow(10, db / 40);
        double al = std::sin(w) / (2 * q), c = std::cos(w), s = 2 * std::sqrt(A) * al;
        set(A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
            (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s); }
    void highshelf(double f, double q, double db, double sr, double lo = 1, double hiFrac = 0.49) {
        auto w = pre(f, sr, lo, hiFrac); double A = std::pow(10, db / 40);
        double al = std::sin(w) / (2 * q), c = std::cos(w), s = 2 * std::sqrt(A) * al;
        shelfHigh(A, c, s); }
    // the cookbook's shelf SLOPE form, alpha = sin(w)/2 * sqrt((A + 1/A)(1/S - 1) + 2). S = 1 is FrostRoom's
    // highShelf (alpha = sin(w)/2 * sqrt(2), not the same rounding as highshelf at q = 1/sqrt 2).
    void highshelfS(double f, double S, double db, double sr, double lo = 1, double hiFrac = 0.49) {
        auto w = pre(f, sr, lo, hiFrac); double A = std::pow(10.0, db / 40), c = std::cos(w);
        double al = std::sin(w) / 2 * std::sqrt((A + 1 / A) * (1 / S - 1) + 2), s = 2 * std::sqrt(A) * al;
        shelfHigh(A, c, s); }
    // all-pass (FrostCompressor's 3-band Splitter)
    void allpass(double f, double q, double sr, double lo = 1, double hiFrac = 0.49) { auto w = pre(f, sr, lo, hiFrac);
        double al = std::sin(w) / (2 * q), c = std::cos(w);
        set(1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void onepoleLow(double f, double sr) {   // first-order low-pass (bilinear), as a biquad
        double k = std::tan(M_PI * clampF(f, sr) / sr); set(k, k, 0, 1 + k, k - 1, 0); }
    void onepoleHigh(double f, double sr) {
        double k = std::tan(M_PI * clampF(f, sr) / sr); set(1, -1, 0, 1 + k, k - 1, 0); }

    // ---- WebAudio's BiquadFilterNode as Chromium's biquad.cc sets it (FrostBoothFX/src/webaudio.hpp): cutoff over
    // Nyquist clamped to 0..1 with Chromium's edge cases, Q in dB, alpha = 0.5 sin(w) 10^(-qDb/20). No 0.49 clamp.
    void webLowpass(double f, double qDb, double sr) {
        double cutoff = webCutoff(f, sr);
        if (cutoff >= 1) { b0 = 1; b1 = b2 = a1 = a2 = 0; return; }
        if (cutoff <= 0) { b0 = b1 = b2 = a1 = a2 = 0; return; }
        double g = std::pow(10.0, -0.05 * qDb), w0 = M_PI * cutoff, c = std::cos(w0), alpha = 0.5 * std::sin(w0) * g;
        double bb1 = 1.0 - c, bb0 = 0.5 * bb1, a0 = 1.0 + alpha;
        set(bb0, bb1, bb0, a0, -2.0 * c, 1.0 - alpha); }
    void webHighpass(double f, double qDb, double sr) {
        double cutoff = webCutoff(f, sr);
        if (cutoff >= 1) { b0 = b1 = b2 = a1 = a2 = 0; return; }
        if (cutoff <= 0) { b0 = 1; b1 = b2 = a1 = a2 = 0; return; }
        double g = std::pow(10.0, -0.05 * qDb), w0 = M_PI * cutoff, c = std::cos(w0), alpha = 0.5 * std::sin(w0) * g;
        double bb0 = 0.5 * (1.0 + c), bb1 = -(1.0 + c), a0 = 1.0 + alpha;
        set(bb0, bb1, bb0, a0, -2.0 * c, 1.0 - alpha); }

    // ---- analog H(s) = (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2) by bilinear at c (2 fs, or a prewarped c).
    // Summed in the Tube Screamer's order (n0 + n1 c + n2 c^2): bit-identical to tubescreamer.hpp bilinear() with
    // c = 2 fs. guitar.hpp's order (n2 c c + n1 c + n0) is analogHiFirst below; univibe.hpp trapezoid() sums differently.
    void analog(double n0, double n1, double n2, double d0, double d1, double d2, double c) {
        double K = c, K2 = K * K;
        double B0 = n0 + n1 * K + n2 * K2, B1 = 2 * n0 - 2 * n2 * K2, B2 = n0 - n1 * K + n2 * K2;
        double A0 = d0 + d1 * K + d2 * K2, A1 = 2 * d0 - 2 * d2 * K2, A2 = d0 - d1 * K + d2 * K2;
        set(B0, B1, B2, A0, A1, A2); }

    // ---- the same bilinear summed highest power first (n2 c^2 + n1 c + n0), the numerator mapped at cn and the
    // denominator at cd (a resonant pair pre-warped to its own frequency; cn = cd = 2 fs is plain bilinear): bit-identical
    // to guitar.hpp's old setAnalog, both forms (the pickup and the Fuzz Face; PedalCircuits/attic/guitar-own-biquad-*)
    void analogHiFirst(double n2, double n1, double n0, double cn, double d2, double d1, double d0, double cd) {
        double B0 = n2 * cn * cn + n1 * cn + n0, B1 = 2 * (n0 - n2 * cn * cn), B2 = n2 * cn * cn - n1 * cn + n0;
        double A0 = d2 * cd * cd + d1 * cd + d0, A1 = 2 * (d0 - d2 * cd * cd), A2 = d2 * cd * cd - d1 * cd + d0;
        set(B0, B1, B2, A0, A1, A2); }

    // ---- first-order sections at the 2 fs tan prewarp (the Tape Echo's warp, f held under 0.49 fs, no floor).
    // zeroPole: (1 + s/wz) / (1 + s/wp); lp1: 1 / (1 + s/wp); hp1: (s/wp) / (1 + s/wp).
    void zeroPole(double fz, double fp, double sr) {
        double K = 2 * sr, wz = warp2fs(fz, sr), wp = warp2fs(fp, sr);
        first(1 + K / wz, 1 - K / wz, 1 + K / wp, 1 - K / wp); }
    void lp1(double f, double sr) { double K = 2 * sr, wp = warp2fs(f, sr); first(1, 1, 1 + K / wp, 1 - K / wp); }
    void hp1(double f, double sr) { double K = 2 * sr, wp = warp2fs(f, sr); first(K / wp, -K / wp, 1 + K / wp, 1 - K / wp); }
    // H(s) = hfGain (s + wz) / (s + wp), plain bilinear (k = 2 / T, no prewarp): the Spring Reverb's firstOrder()
    void leadLag(double zeroHz, double poleHz, double hfGain, double sr) {
        double Ts = 1 / sr, wz = 2 * M_PI * zeroHz, wp = 2 * M_PI * poleHz, k = 2 / Ts;
        double n0 = hfGain * (k + wz), n1 = hfGain * (wz - k), d0 = k + wp, d1 = wp - k;
        b0 = T(n0 / d0); b1 = T(n1 / d0); b2 = 0; a1 = T(d1 / d0); a2 = 0; }

    // the magnitude of this filter at f (for tests and drawing a response curve)
    double magnitude(double f, double sr) const {
        double w = 2 * M_PI * f / sr, cr = std::cos(w), ci = -std::sin(w), c2r = std::cos(2 * w), c2i = -std::sin(2 * w);
        double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i, dr = 1 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
        return std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
    }
    // the complex response at w radians per sample (springreverb.hpp Biquad::at)
    std::complex<double> response(double w) const {
        std::complex<double> z1c = std::polar(1.0, -w), z2c = z1c * z1c;
        return ((double)b0 + (double)b1 * z1c + (double)b2 * z2c) / (1.0 + (double)a1 * z1c + (double)a2 * z2c);
    }

  protected:
    static double clampF(double f, double sr, double lo = 1, double hiFrac = 0.49) {
        return f < lo ? lo : (f > hiFrac * sr ? hiFrac * sr : f); }
    static double pre(double f, double sr, double lo = 1, double hiFrac = 0.49) {
        return 2 * M_PI * clampF(f, sr, lo, hiFrac) / sr; }
    static double warp2fs(double f, double sr) { double m = 0.49 * sr; return 2 * sr * std::tan(M_PI * (m < f ? m : f) / sr); }
    static double webCutoff(double f, double sr) { double v = f / (sr * 0.5); return v < 0.0 ? 0.0 : (1.0 < v ? 1.0 : v); }
    void set(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = T(B0 / A0); b1 = T(B1 / A0); b2 = T(B2 / A0); a1 = T(A1 / A0); a2 = T(A2 / A0); }
    void first(double B0, double B1, double A0, double A1) { b0 = T(B0 / A0); b1 = T(B1 / A0); b2 = 0; a1 = T(A1 / A0); a2 = 0; }
    void shelfHigh(double A, double c, double s) {
        set(A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
            (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s); }
};

// transposed direct form II: the state is z1, z2, so coefficients may change between blocks without a click
template <class T> struct BiquadT : BiquadDesign<T> {
    T z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline T run(T x) {
        T y = this->b0 * x + z1;
        z1 = this->b1 * x - this->a1 * y + z2;
        z2 = this->b2 * x - this->a2 * y;
        return y;
    }
};
using Biquad = BiquadT<double>;
using BiquadF = BiquadT<float>;   // float coefficients and state (FrostRoom, FrostDistortion)

// direct form I: the state is the last two inputs and outputs. A stored output under 1e-30 is flushed to 0.
//   run()       returns the flushed output too (FrostTuner's float Biquad)
//   runRawOut() returns the output before the flush, and flushes the stored y1, y2 (FrostBoothFX's wa::Biquad)
template <class T> struct BiquadDF1T : BiquadDesign<T> {
    T x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void reset() { x1 = x2 = y1 = y2 = 0; }
    inline T run(T x) {
        T y = this->b0 * x + this->b1 * x1 + this->b2 * x2 - this->a1 * y1 - this->a2 * y2;
        if (std::fabs(y) < T(1e-30)) y = 0;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
    inline T runRawOut(T x) {
        T y = this->b0 * x + this->b1 * x1 + this->b2 * x2 - this->a1 * y1 - this->a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        if (std::fabs(y1) < T(1e-30)) y1 = 0;
        if (std::fabs(y2) < T(1e-30)) y2 = 0;
        return y;
    }
};
using BiquadDF1 = BiquadDF1T<double>;
using BiquadDF1F = BiquadDF1T<float>;

}  // namespace frost
