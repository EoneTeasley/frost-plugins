// Light-engine helpers for the pedals rebuilt from circuit sims (DS-1, Blue Box + Phase 90): his ruling 2026-11-22,
// FrostSuite/SUITE.md "Circuits are guides, not the engine". Nothing here solves a circuit per sample.
//
//  LinNet     a LINEAR resistor/capacitor network taken from the schematic, turned into a small state-space IIR
//             filter: its matrices are worked out from the part values once per knob change (a dense solve of at
//             most 12 nodes, no allocation), and each sample is then a few dot products over the capacitors' states
//             (bilinear / trapezoidal, the same discretisation the offline circuit reference uses). It may have ONE
//             nonlinear port (a diode pair, say): the per-sample code hands back that port's equation as
//             v + K i(v) = rhs, which the caller answers in closed form or from a table, never by iterating.
//             A second port is there for a transistor's two junctions (Ebers-Moll's forward and reverse
//             currents): v = rhs - K i over both, the 2x2 K.
//  OmegaTable the Wright omega function w(x) = W(e^x) as a table, for diode equations in closed form
//             (D'Angelo, Gabrielli & Turchet, DAFx-19, "Fast approximation of the Lambert W function for virtual
//             analog modelling": a diode in series with a resistor solves exactly in w).
//  Over2      a streaming 2x polyphase oversampler (Kaiser-windowed sinc, audio::lowpass), for the clipping stages only.
// One owner: this file (the light-rebuild of DS-1 / Blue Box + Phase 90 / Bass Maker, 2026-11-22).
#pragma once
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace lightnet {

// ---------------------------------------------------------------------------------------------------------------
// KC: the number of capacitors, fixed at compile time so the per-sample loops unroll (compile() checks it)
template <int KC>
struct LinNet {
    static constexpr int NMAX = 12, KMAX = KC, OMAX = 3;
    static constexpr int GND = -1, IN = -2, IN2 = -3;   // node ids: ground (AC ground), input, a second input (a rail that moves)

    // --- the schematic (filled by the owner, then compile()) ---
    int n = 0, k = 0, no = 0, np = 0;                          // np: ports in use (0..2)
    int pv[2][2] = {}, pn[2][3] = {}, pni[2] = {}; double pw[2][3] = {};   // each port: voltage nodes (+, -), injections
    double G[NMAX][NMAX] = {}, Gin[NMAX] = {}, Gin2[NMAX] = {};   // conductances; from each input source into each node
    int ca[KMAX] = {}, cb[KMAX] = {}; double cv[KMAX] = {}, gc[KMAX] = {};
    int on[OMAX] = {};

    void clear() { n = k = no = np = 0; pni[0] = pni[1] = 0; for (auto &r : G) std::fill(r, r + NMAX, 0.0); std::fill(Gin, Gin + NMAX, 0.0); std::fill(Gin2, Gin2 + NMAX, 0.0); }
    int node() { return n++; }
    void R(int a, int b, double ohms) { stampG(a, b, 1.0 / ohms); }
    void C(int a, int b, double farads) { ca[k] = a; cb[k] = b; cv[k] = farads; k++; }
    void port(int a, int b) { portV(0, a, b); inject(0, a, -1); inject(0, b, 1); }   // current i(v) flows a -> b, v = va - vb
    // port p's voltage is va - vb; its current puts w * i INTO node (a transistor's junction feeds two nodes at once)
    void portV(int p, int a, int b) { pv[p][0] = a; pv[p][1] = b; np = std::max(np, p + 1); }
    void inject(int p, int node, double w) { if (node >= 0) { pn[p][pni[p]] = node; pw[p][pni[p]] = w; pni[p]++; } }
    int out(int node) { on[no] = node; return no++; }

    // --- compiled: everything per sample is linear in (u, u2, J, i) ---
    double pu = 0, pu2 = 0, pj[KMAX] = {}, K = 0;                           // port voltage = pu u + pu2 u2 + pj.J - K i (- K12 i2)
    double qu = 0, qu2 = 0, qj[KMAX] = {}, K12 = 0, K21 = 0, K22 = 0;       // the second port: qu u + qu2 u2 + qj.J - K21 i - K22 i2
    double vu[KMAX] = {}, vu2[KMAX] = {}, vj[KMAX][KMAX] = {}, vi[KMAX] = {}, vi2[KMAX] = {};  // cap voltages
    double ou[OMAX] = {}, ou2[OMAX] = {}, oj[OMAX][KMAX] = {}, oi[OMAX] = {}, oi2[OMAX] = {};  // outputs
    double J[KMAX] = {};                                       // cap history currents (the state)

    bool compile(double fs) {
        if (k != KC) return false;
        double A[NMAX][NMAX], X[NMAX][KMAX + 4];               // columns: u, u2, J_0..J_k-1, i, i2
        for (int r = 0; r < n; r++) for (int c = 0; c < n; c++) A[r][c] = G[r][c];
        const int cols = k + 4, CJ = 2, CI = k + 2, CI2 = k + 3;
        for (int r = 0; r < n; r++) { std::fill(X[r], X[r] + cols, 0.0); X[r][0] = Gin[r]; X[r][1] = Gin2[r]; }
        for (int q = 0; q < k; q++) {
            gc[q] = 2.0 * cv[q] * fs;
            int a = ca[q], b = cb[q];
            // companion: current a -> b = gc v - J. Leaving a: gc(va - vb) - J -> rhs[a] += J, rhs[b] -= J
            if (a >= 0) A[a][a] += gc[q];
            if (b >= 0) A[b][b] += gc[q];
            if (a >= 0 && b >= 0) { A[a][b] -= gc[q]; A[b][a] -= gc[q]; }
            if (a == IN && b >= 0) X[b][0] += gc[q];
            if (b == IN && a >= 0) X[a][0] += gc[q];
            if (a == IN2 && b >= 0) X[b][1] += gc[q];
            if (b == IN2 && a >= 0) X[a][1] += gc[q];
            if (a >= 0) X[a][CJ + q] += 1; if (b >= 0) X[b][CJ + q] -= 1;
        }
        for (int p = 0; p < np; p++) for (int j = 0; j < pni[p]; j++) X[pn[p][j]][p ? CI2 : CI] += pw[p][j];
        // Gaussian elimination with partial pivoting, all right-hand sides at once
        for (int c = 0; c < n; c++) {
            int p = c; for (int r = c + 1; r < n; r++) if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
            if (p != c) { for (int j = 0; j < n; j++) std::swap(A[c][j], A[p][j]); for (int j = 0; j < cols; j++) std::swap(X[c][j], X[p][j]); }
            double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < n; r++) {
                double f = A[r][c] * inv; if (f == 0) continue;
                for (int j = c; j < n; j++) A[r][j] -= f * A[c][j];
                for (int j = 0; j < cols; j++) X[r][j] -= f * X[c][j];
            }
        }
        for (int c = n - 1; c >= 0; c--) {
            for (int j = 0; j < cols; j++) { double s = X[c][j]; for (int q = c + 1; q < n; q++) s -= A[c][q] * X[q][j]; X[c][j] = s / A[c][c]; }
        }
        auto row = [&](int a, int j) { return a >= 0 ? X[a][j] : ((a == IN && j == 0) || (a == IN2 && j == 1) ? 1.0 : 0.0); };
        auto diff = [&](int a, int b, int j) { return row(a, j) - row(b, j); };
        if (np > 0) { int a = pv[0][0], b = pv[0][1]; pu = diff(a, b, 0); pu2 = diff(a, b, 1); for (int q = 0; q < k; q++) pj[q] = diff(a, b, CJ + q);
                      K = -diff(a, b, CI); K12 = -diff(a, b, CI2); }
        if (np > 1) { int a = pv[1][0], b = pv[1][1]; qu = diff(a, b, 0); qu2 = diff(a, b, 1); for (int q = 0; q < k; q++) qj[q] = diff(a, b, CJ + q);
                      K21 = -diff(a, b, CI); K22 = -diff(a, b, CI2); }
        for (int q = 0; q < k; q++) {
            vu[q] = diff(ca[q], cb[q], 0); vu2[q] = diff(ca[q], cb[q], 1); vi[q] = -diff(ca[q], cb[q], CI); vi2[q] = -diff(ca[q], cb[q], CI2);
            for (int r = 0; r < k; r++) vj[q][r] = diff(ca[q], cb[q], CJ + r);
        }
        for (int o = 0; o < no; o++) {
            ou[o] = row(on[o], 0); ou2[o] = row(on[o], 1); oi[o] = -row(on[o], CI); oi2[o] = -row(on[o], CI2);
            for (int r = 0; r < k; r++) oj[o][r] = row(on[o], CJ + r);
        }
        return true;
    }
    void reset() { std::fill(J, J + KMAX, 0.0); }
    // start at the DC operating point for steady inputs (u, u2) with no port current: every capacitor open (a 1 nS
    // leak keeps a node held only by capacitors defined), then each capacitor's state set to carry that voltage with no
    // current. Call after compile(). Not real-time (a dense solve).
    void dcInit(double u, double u2) {
        double A[NMAX][NMAX], x[NMAX];
        for (int r = 0; r < n; r++) { for (int c = 0; c < n; c++) A[r][c] = G[r][c]; x[r] = Gin[r] * u + Gin2[r] * u2; }
        for (int q = 0; q < k; q++) {
            const double g = 1e-9; int a = ca[q], b = cb[q];
            if (a >= 0) A[a][a] += g;
            if (b >= 0) A[b][b] += g;
            if (a >= 0 && b >= 0) { A[a][b] -= g; A[b][a] -= g; }
            double ext = a == IN ? u : a == IN2 ? u2 : b == IN ? u : b == IN2 ? u2 : 0;
            if (a < 0 && b >= 0 && a != GND) x[b] += g * ext;
            if (b < 0 && a >= 0 && b != GND) x[a] += g * ext;
        }
        for (int c = 0; c < n; c++) {
            int p = c; for (int r = c + 1; r < n; r++) if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
            if (p != c) { for (int j = 0; j < n; j++) std::swap(A[c][j], A[p][j]); std::swap(x[c], x[p]); }
            for (int r = c + 1; r < n; r++) { double f = A[r][c] / A[c][c]; if (f == 0) continue; for (int j = c; j < n; j++) A[r][j] -= f * A[c][j]; x[r] -= f * x[c]; }
        }
        for (int c = n - 1; c >= 0; c--) { double s = x[c]; for (int q = c + 1; q < n; q++) s -= A[c][q] * x[q]; x[c] = s / A[c][c]; }
        auto volt = [&](int a) { return a >= 0 ? x[a] : a == IN ? u : a == IN2 ? u2 : 0.0; };
        for (int q = 0; q < k; q++) J[q] = gc[q] * (volt(ca[q]) - volt(cb[q]));
    }

    // per sample: (1) the port's right-hand side, (2) after the caller has the port current, outputs + state update
    // (sums may be reordered: these are short dot products, and in order they are one long chain of dependent adds)
    double portRhs(double u, double u2 = 0) const {
#pragma clang fp reassociate(on)
        double s = pu * u + pu2 * u2; for (int q = 0; q < KC; q++) s += pj[q] * J[q]; return s; }
    double portRhs2(double u, double u2 = 0) const {
#pragma clang fp reassociate(on)
        double s = qu * u + qu2 * u2; for (int q = 0; q < KC; q++) s += qj[q] * J[q]; return s; }
    double output(int o, double u, double i = 0, double u2 = 0, double i2 = 0) const {
#pragma clang fp reassociate(on)
        double s = ou[o] * u + ou2[o] * u2 - oi[o] * i - oi2[o] * i2; for (int q = 0; q < KC; q++) s += oj[o][q] * J[q]; return s; }
    void advance(double u, double i = 0, double u2 = 0, double i2 = 0) {
#pragma clang fp reassociate(on)
        double v[KMAX];
        for (int q = 0; q < KC; q++) { double s = vu[q] * u + vu2[q] * u2 - vi[q] * i - vi2[q] * i2; for (int r = 0; r < KC; r++) s += vj[q][r] * J[r]; v[q] = s; }
        for (int q = 0; q < KC; q++) J[q] = 2.0 * gc[q] * v[q] - J[q];
    }

private:
    void stampG(int a, int b, double g) {
        if (a >= 0) G[a][a] += g;
        if (b >= 0) G[b][b] += g;
        if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
        if (a == IN && b >= 0) Gin[b] += g;
        if (b == IN && a >= 0) Gin[a] += g;
        if (a == IN2 && b >= 0) Gin2[b] += g;
        if (b == IN2 && a >= 0) Gin2[a] += g;
    }
};

// ---------------------------------------------------------------------------------------------------------------
// w(x) = W(e^x), the solution of w + ln w = x. Tabled from -40 to 400 (beyond: e^x and x - ln x, both exact to
// working precision there); linear interpolation on a 0.02 step: worst relative error 7.4e-6, i.e. 0.3 uV on a 1N4148
// (tools/ds1test.cpp checks it).
struct OmegaTable {
    static constexpr double lo = -40, hi = 400, step = 0.02;
    std::vector<double> t; double inv = 1 / step;
    static double exact(double x) {                       // Newton from a good start, only used to fill the table
        double w = x < 1 ? std::exp(x) : x - std::log(x);
        for (int i = 0; i < 60; i++) {
            double f = w + std::log(w) - x, d = 1 + 1 / w, nw = w - f / d;
            if (nw <= 0) nw = w * 0.5;
            if (std::fabs(nw - w) < 1e-15 * std::max(1.0, w)) { w = nw; break; }
            w = nw;
        }
        return w;
    }
    void build() { if (!t.empty()) return; int m = (int)((hi - lo) / step) + 2; t.resize(m); for (int i = 0; i < m; i++) t[i] = exact(lo + i * step); }
    double operator()(double x) const {
        if (x <= lo) return std::exp(x);
        if (x >= hi) return x - std::log(x);
        double p = (x - lo) * inv; int i = (int)p; double f = p - i;
        return t[i] + f * (t[i + 1] - t[i]);
    }
};
inline const OmegaTable &omega() { static OmegaTable T = [] { OmegaTable o; o.build(); return o; }(); return T; }

// A pair of identical diodes back to back (anti-parallel) on a node whose linear surroundings are v + K i(v) = rhs,
// i(v) = Is (e^{v/nVt} - 1) - Is (e^{-v/nVt} - 1). Solved in closed form: the diode facing the sign of rhs exactly,
// the other one by its saturation current (it carries at most Is = nanoamps, against microamps at the knee).
struct DiodePair {
    double is = 2.52e-9, nvt = 1.752 * 0.025852;
    double Kset = -1, kis = 0, lnc = 0, invNvt = 1;
    void setK(double K) { if (K == Kset) return; Kset = K; kis = K * is; lnc = std::log(kis / nvt); invNvt = 1 / nvt; }   // per knob move
    double solve(double rhs) const {                       // returns v (setK first)
        double u = std::fabs(rhs) + kis;                   // the forward diode (+ the other's saturation current)
        // v + K Is e^{v/nvt} = u  ->  v = u - nvt w(u/nvt + ln(K Is / nvt))
        double v = u - nvt * omega()(u * invNvt + lnc);
        return rhs < 0 ? -v : v;
    }
    double current(double v) const { return is * (std::exp(v / nvt) - std::exp(-v / nvt)); }
};

// ONE diode (or a transistor's base-emitter junction, is = Is / beta) on a port whose linear surroundings are
// v + K i(v) = rhs, i(v) = Is (e^{v/nVt} - 1): exact in closed form for either sign of rhs.
struct Diode1 {
    double is = 2.52e-9, nvt = 1.752 * 0.025852;
    double Kset = -1, kis = 0, lnc = 0, invNvt = 1;
    void setK(double K) { if (K == Kset) return; Kset = K; kis = K * is; lnc = std::log(kis / nvt); invNvt = 1 / nvt; }
    double solve(double rhs) const {                       // returns v (setK first)
        double u = rhs + kis;                              // v + K Is e^{v/nvt} = rhs + K Is
        return u - nvt * omega()(u * invNvt + lnc);
    }
};

// ---------------------------------------------------------------------------------------------------------------
// streaming 2x oversampler: up() gives the two fast samples for one host sample, down() takes two fast samples
// back to one. Linear phase; latency (L-1)/2 host samples in total. Taps 64 R + 1 (audio::lowpass, as every other
// pedal here): passband to 0.45 fs, -100 dB stop.
struct Over2 {
    static constexpr int R = 2;
    std::vector<double> h, hp0, hp1; int L = 0, nP = 0;
    std::vector<double> xh, yh; int xi = 0, yi = 0;
    void prepare() {
        h = audio::lowpass(64 * R + 1, 0.9 / R, 10.0); L = (int)h.size(); nP = (L + R - 1) / R;
        hp0.assign(nP, 0.0); hp1.assign(nP, 0.0);
        for (int m = 0; m < nP; m++) { if (m * R < L) hp0[m] = h[m * R] * R; if (1 + m * R < L) hp1[m] = h[1 + m * R] * R; }
        xh.assign(2 * nP, 0.0); yh.assign(2 * L, 0.0); reset();
    }
    void reset() { std::fill(xh.begin(), xh.end(), 0.0); std::fill(yh.begin(), yh.end(), 0.0); xi = yi = 0; }
    int latency() const { return (L - 1) / R; }
    void up(double x, double &a, double &b) {
#pragma clang fp reassociate(on)
        xi = xi == 0 ? nP - 1 : xi - 1; xh[xi] = xh[xi + nP] = x;
        const double *xp = &xh[xi]; double s0 = 0, s1 = 0;
        for (int m = 0; m < nP; m++) { s0 += hp0[m] * xp[m]; s1 += hp1[m] * xp[m]; }
        a = s0; b = s1;
    }
    double down(double a, double b) {
#pragma clang fp reassociate(on)
        yi = yi == 0 ? L - 1 : yi - 1; yh[yi] = yh[yi + L] = a;
        yi = yi == 0 ? L - 1 : yi - 1; yh[yi] = yh[yi + L] = b;
        const double *yp = &yh[yi + 1]; double o = 0;        // centred on the first fast sample of this host sample
        for (int j = 0; j < L; j++) o += h[j] * yp[j];
        return o;
    }
};

} // namespace lightnet
