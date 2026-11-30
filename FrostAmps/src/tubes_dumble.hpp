#pragma once
// Parts for the Dumble SSS #002 engine (src/dumble.hpp). Owner rule, 2026-11-22: "use the circuites as guides but we
// must make them work as normal in fl plugins so many can run at once" -- so NOTHING here solves a circuit per sample:
//   * tube curves are solved ONCE (Koren equations, real load-line values) into tables, then read with cubic interp;
//   * passive networks (tone stack, filters) are the documented parts turned into a fixed linear filter: the matrix
//     is inverted only when a knob moves, and each sample is one small matrix-vector product (state size <= 8).
#include "tubes.hpp"   // FrostAmps' one set of tube curves (owner: the Plexi session): 5751, 7025, 6L6GC live there
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace dumble {
namespace parts {

// ---------------------------------------------------------------- tube curves: names for the shared ones, no copies
using Triode = tubes::KorenTriode;
using Pentode = tubes::PentodeParams;
using tubes::k5751; using tubes::k7025; using tubes::k6L6GC;
inline double triodeIp(const Triode &t, double vpk, double vgk) { return tubes::plateCurrent(t, vpk, vgk); }
inline double pentodeIp(const Pentode &p, double va, double vg2, double vg1) { return tubes::plateCurrent(p, va, vg2, vg1); }

// scalar root of an increasing function f on [lo, hi] (bisection with secant steps; used offline only)
template <class F> double rootInc(F f, double lo, double hi, int iters = 80) {
    double flo = f(lo), fhi = f(hi);
    if (flo >= 0) return lo;
    if (fhi <= 0) return hi;
    for (int i = 0; i < iters; i++) {
        double x = lo - flo * (hi - lo) / (fhi - flo);
        double mid = 0.5 * (lo + hi);
        if (!(x > lo && x < hi) || i % 3 == 2) x = mid;     // keep it bracketed; every third step bisects
        double fx = f(x);
        if (fx < 0) { lo = x; flo = fx; } else { hi = x; fhi = fx; }
        if (hi - lo < 1e-13 * (1 + std::fabs(hi))) break;
    }
    return 0.5 * (lo + hi);
}

// A common-cathode triode stage at its DC point, and its small-signal numbers there.
struct Stage {
    Triode t; double vb, ra, rk;   // supply, plate resistor, total DC cathode resistance
    double ip = 0, vp = 0, vk = 0, gm = 0, rp = 0;
    void solveDC() {
        auto f = [&](double i) { return i - triodeIp(t, (vb - i * ra) - i * rk, -i * rk); };
        ip = rootInc(f, 0, vb / (ra + rk));
        vk = ip * rk; vp = vb - ip * ra;
        double h = 1e-3;
        gm = (triodeIp(t, vp - vk, -vk + h) - triodeIp(t, vp - vk, -vk - h)) / (2 * h);
        double gp = (triodeIp(t, vp - vk + h, -vk) - triodeIp(t, vp - vk - h, -vk)) / (2 * h);
        rp = 1.0 / gp;
    }
    double mu() const { return gm * rp; }
    double gainFixedK() const { return mu() * ra / (ra + rp); }     // |plate/grid| with the cathode held still
    double rOut() const { return ra * rp / (ra + rp); }             // Thevenin resistance of plate + Ra
    double millerC() const { return t.ccg + (1 + gainFixedK()) * t.cgp; }
};

// Plate swing for a grid swing, with the cathode held at its DC voltage (its own cathode network is in the linear net: Engine::plateOf).
// Grid above the cathode is soft-limited (grid conduction through the stage's grid stopper; bias shift not modelled).
struct Curve {
    static constexpr int N = 2048;
    double lo = -1, hi = 1, step = 1, inv = 1, y[N + 3];
    template <class F> void fill(double a, double b, F f) {
        lo = a; hi = b; step = (b - a) / (N - 1); inv = 1 / step;
        for (int i = 0; i < N; i++) y[i + 1] = f(a + i * step);
        y[0] = 2 * y[1] - y[2]; y[N + 1] = 2 * y[N] - y[N - 1]; y[N + 2] = y[N + 1];
    }
    void fillStage(const Stage &s, double range) {
        double y0 = 0;
        auto plate = [&](double x) {
            double vgk = x - s.vk;
            if (vgk > 0) vgk = 0.6 * std::tanh(vgk / 0.6);
            auto f = [&](double i) { return i - triodeIp(s.t, s.vb - i * s.ra - s.vk, vgk); };
            return s.vb - rootInc(f, 0, s.vb / s.ra) * s.ra;
        };
        y0 = plate(0);
        fill(-range, range, [&](double x) { return plate(x) - y0; });
    }
    inline float operator()(double x) const {            // Catmull-Rom; flat past the ends
        double p = (x - lo) * inv;
        if (p <= 0) return (float)y[1];
        if (p >= N - 1) return (float)y[N];
        int i = (int)p; double t = p - i; const double *q = y + i;   // q[1] is sample i
        double a = q[0], b = q[1], c = q[2], d = q[3];
        return (float)(b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))));
    }
};

struct OnePoleHP {                  // DC block / coupling: bilinear 1st-order high-pass
    double b0 = 1, a1 = 0, x1 = 0, y1 = 0;
    void design(double fc, double fs) { double K = std::tan(M_PI * fc / fs); b0 = 1 / (1 + K); a1 = (K - 1) / (K + 1); }
    void reset() { x1 = y1 = 0; }
    inline double operator()(double x) { double y = b0 * (x - x1) - a1 * y1; x1 = x; y1 = y; return y; }
};

// A passive network driven by one voltage source through Rs, read at up to two nodes. Elements keep their index
// for life, so a knob only changes values; a switch disables an element. Capacitor / inductor state survives a
// rebuild (trapezoidal companion currents), so turning a knob does not click.
struct LinNet {
    static constexpr int MAXN = 32, MAXE = 48, MAXK = 12;
    enum Kind { R, C, L };
    struct El { Kind kind; int a, b; double v; bool on; double ieq; };
    El el[MAXE]; int ne = 0, nn = 1;   // node 0 is ground
    int in = 0, out[2] = {0, 0}; double rs = 1;
    int K = 0, kel[MAXK]; double M[MAXK][MAXK], m[MAXK], ro[2][MAXK], r0[2], g[MAXK];
    double P[MAXK][MAXK], q[MAXK], st[MAXK] = {};   // per-sample update st' = P st + q u (the C/L companion rule folded in)
    double Gi[MAXN][MAXN];
    bool dirty = true;

    int node() { return nn++; }
    int add(Kind k, int a, int b, double v) { el[ne] = {k, a, b, v, true, 0.0}; return ne++; }
    void set(int i, double v) { if (el[i].v != v) { el[i].v = v; dirty = true; } }
    void enable(int i, bool on) {
        if (el[i].on != on) { el[i].on = on; if (!on) { el[i].ieq = 0; for (int k = 0; k < K; k++) if (kel[k] == i) st[k] = 0; } dirty = true; }
    }
    void reset() { for (int i = 0; i < ne; i++) el[i].ieq = 0; for (int k = 0; k < MAXK; k++) st[k] = 0; }

    void build(double dt) {
        for (int k = 0; k < K; k++) el[kel[k]].ieq = st[k];   // keep each part's state across a rebuild
        const int n = nn - 1;                              // unknowns: nodes 1..nn-1
        double A[MAXN][2 * MAXN];
        for (int i = 0; i < n; i++) { for (int j = 0; j < 2 * n; j++) A[i][j] = 0; A[i][n + i] = 1; A[i][i] = 1e-12; }
        auto G = [&](int a, int b, double c) {
            if (a) A[a - 1][a - 1] += c;
            if (b) A[b - 1][b - 1] += c;
            if (a && b) { A[a - 1][b - 1] -= c; A[b - 1][a - 1] -= c; }
        };
        K = 0;
        for (int i = 0; i < ne; i++) {
            const El &e = el[i]; if (!e.on) continue;
            double c = e.kind == R ? 1 / e.v : e.kind == C ? 2 * e.v / dt : dt / (2 * e.v);
            G(e.a, e.b, c);
            if (e.kind != R) { g[K] = c; kel[K++] = i; }
        }
        G(in, 0, 1 / rs);
        for (int c = 0; c < n; c++) {                      // Gauss-Jordan with partial pivoting
            int p = c; for (int r = c + 1; r < n; r++) if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
            if (p != c) for (int j = 0; j < 2 * n; j++) std::swap(A[p][j], A[c][j]);
            double d = 1 / A[c][c];
            for (int j = 0; j < 2 * n; j++) A[c][j] *= d;
            for (int r = 0; r < n; r++) if (r != c && A[r][c] != 0) {
                double f = A[r][c]; for (int j = 0; j < 2 * n; j++) A[r][j] -= f * A[c][j];
            }
        }
        for (int i = 0; i < nn; i++) for (int j = 0; j < nn; j++) Gi[i][j] = (i && j) ? A[i - 1][n + j - 1] : 0;
        for (int j = 0; j < K; j++) {
            const El &ej = el[kel[j]];
            for (int k = 0; k < K; k++) {
                const El &ek = el[kel[k]];
                M[j][k] = (Gi[ej.a][ek.b] - Gi[ej.b][ek.b]) - (Gi[ej.a][ek.a] - Gi[ej.b][ek.a]);
            }
            m[j] = (Gi[ej.a][in] - Gi[ej.b][in]) / rs;
        }
        for (int o = 0; o < 2; o++) {
            for (int k = 0; k < K; k++) { const El &ek = el[kel[k]]; ro[o][k] = Gi[out[o]][ek.b] - Gi[out[o]][ek.a]; }
            r0[o] = Gi[out[o]][in] / rs;
        }
        for (int j = 0; j < K; j++) {
            double a = el[kel[j]].kind == C ? -2 * g[j] : 2 * g[j], d = el[kel[j]].kind == C ? -1 : 1;
            for (int k = 0; k < K; k++) P[j][k] = a * M[j][k] + (j == k ? d : 0);
            q[j] = a * m[j]; st[j] = el[kel[j]].ieq;
        }
        dirty = false;
    }
    // one sample; returns the voltage at out[0], writes out[1] to *o1 when asked
    inline double step(double u, double *o1 = nullptr) {
        double s[MAXK];
        for (int k = 0; k < K; k++) s[k] = st[k];
        double y0 = r0[0] * u, y1 = r0[1] * u;
        for (int k = 0; k < K; k++) { y0 += ro[0][k] * s[k]; y1 += ro[1][k] * s[k]; }
        for (int j = 0; j < K; j++) {
            double v = q[j] * u; const double *pj = P[j];
            for (int k = 0; k < K; k++) v += pj[k] * s[k];
            st[j] = v;
        }
        if (o1) *o1 = y1;
        return y0;
    }
    // exact analog response (for the test tool): voltage at node `o` per volt of source
    std::complex<double> analog(double f, int o) const {
        const int n = nn - 1; using cd = std::complex<double>;
        std::vector<cd> A(n * (n + 1), cd(0));
        auto G = [&](int a, int b, cd c) {
            if (a) A[(a - 1) * (n + 1) + a - 1] += c;
            if (b) A[(b - 1) * (n + 1) + b - 1] += c;
            if (a && b) { A[(a - 1) * (n + 1) + b - 1] -= c; A[(b - 1) * (n + 1) + a - 1] -= c; }
        };
        cd s(0, 2 * M_PI * f);
        for (int i = 0; i < n; i++) A[i * (n + 1) + i] += 1e-12;
        for (int i = 0; i < ne; i++) { const El &e = el[i]; if (!e.on) continue;
            G(e.a, e.b, e.kind == R ? cd(1 / e.v) : e.kind == C ? s * e.v : 1.0 / (s * e.v)); }
        G(in, 0, 1 / rs); A[(in - 1) * (n + 1) + n] = 1 / rs;
        for (int c = 0; c < n; c++) {
            int p = c; for (int r = c + 1; r < n; r++) if (std::abs(A[r * (n + 1) + c]) > std::abs(A[p * (n + 1) + c])) p = r;
            if (p != c) for (int j = 0; j <= n; j++) std::swap(A[p * (n + 1) + j], A[c * (n + 1) + j]);
            for (int r = c + 1; r < n; r++) { cd f = A[r * (n + 1) + c] / A[c * (n + 1) + c];
                for (int j = c; j <= n; j++) A[r * (n + 1) + j] -= f * A[c * (n + 1) + j]; }
        }
        std::vector<cd> x(n);
        for (int i = n - 1; i >= 0; i--) { cd t = A[i * (n + 1) + n];
            for (int j = i + 1; j < n; j++) t -= A[i * (n + 1) + j] * x[j]; x[i] = t / A[i * (n + 1) + i]; }
        return o ? x[o - 1] : cd(0);
    }
};

// 2x oversampling: one linear-phase FIR (designed by PedalCircuits' audio::lowpass, included by path) used
// polyphase for the way up and decimating for the way down. Latency (L-1)/2 base-rate samples.
struct Os2 {
    static constexpr int L = 39;
    // each history is written twice (at p and p + L) so a tap loop reads L values in a row without wrapping
    double h[L]; double xu[2 * L] = {}, xd[2 * L] = {}; int pu = 0, pd = 0;
    template <class Design> void design(Design lowpass) {
        auto v = lowpass(L, 0.45, 8.0);
        for (int i = 0; i < L; i++) h[i] = v[i];
    }
    void reset() { std::fill(xu, xu + 2 * L, 0.0); std::fill(xd, xd + 2 * L, 0.0); pu = pd = 0; }
    // one base sample in -> two high-rate samples out (gain 2 restores the level lost to the inserted zeros)
    inline void up(double x, double &o0, double &o1) {
        pu = pu ? pu - 1 : L - 1; xu[pu] = xu[pu + L] = x;   // newest input at xu[pu]
        const double *xp = xu + pu; double s0 = 0, s1 = 0;
        for (int k = 0; k < L / 2; k++) { s0 += h[2 * k] * xp[k]; s1 += h[2 * k + 1] * xp[k]; }
        if (L & 1) s0 += h[L - 1] * xp[L / 2];
        o0 = 2 * s0; o1 = 2 * s1;
    }
    inline double down(double a, double b) {     // two high-rate samples in (a first) -> one base sample
        pd = pd ? pd - 1 : L - 1; xd[pd] = xd[pd + L] = a; pd = pd ? pd - 1 : L - 1; xd[pd] = xd[pd + L] = b;
        const double *xp = xd + pd; double s = 0;
        for (int k = 0; k < L; k++) s += h[k] * xp[k];
        return s;
    }
};

}  // namespace parts
}  // namespace dumble
