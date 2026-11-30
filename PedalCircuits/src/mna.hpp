// A small SPICE-style circuit solver: Modified Nodal Analysis, trapezoidal capacitors, Newton-Raphson for the
// nonlinear parts. Every part of a pedal is added by name with its schematic value; step() advances one sample.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>

namespace mna {

constexpr double VT = 0.025852;           // thermal voltage at 27 C

inline double pnjlim(double vnew, double vold, double vt, double vcrit) {   // SPICE junction voltage limiting
    if (vnew > vcrit && std::fabs(vnew - vold) > 2 * vt) {
        if (vold > 0) {
            double arg = 1 + (vnew - vold) / vt;
            vnew = arg > 0 ? vold + vt * std::log(arg) : vcrit;
        } else vnew = vt * std::log(vnew / vt);
    }
    return vnew;
}
inline double safe_exp(double x) { return x > 80 ? std::exp(80.0) * (1 + x - 80) : std::exp(x); }

// Sparse LU for a circuit matrix whose PATTERN never changes: pick the elimination order once (Markowitz with
// threshold pivoting, on real values), record which rows and columns each step touches, then every solve just
// replays that list on a dense copy. Re-picks the order if a pivot collapses or the pattern grows.
struct SparseLU {
    int n = 0; bool ready = false;
    std::vector<int> pr, pc, Ls, Li, Us, Uj, active; std::vector<double> ref;
    std::vector<int> piv, lrow, lstart, upair, ustart, bsrc, bstart, prow, pcol; std::vector<double> inv;
    void analyze(const std::vector<double> &A, const std::vector<char> &pat, int N) {
        n = N; std::vector<double> V = A; std::vector<char> S = pat; std::vector<char> rd(n, 0), cd(n, 0);
        pr.assign(n, -1); pc.assign(n, -1); Ls.assign(1, 0); Us.assign(1, 0); Li.clear(); Uj.clear(); ref.assign(n, 0);
        for (int s = 0; s < n; s++) {
            std::vector<int> rc(n, 0), cc(n, 0); std::vector<double> cmax(n, 0);
            for (int i = 0; i < n; i++) if (!rd[i]) for (int j = 0; j < n; j++) if (!cd[j] && S[i * n + j]) {
                rc[i]++; cc[j]++; cmax[j] = std::max(cmax[j], std::fabs(V[i * n + j])); }
            long best = -1; double bestMag = 0; int bp = -1, bk = -1;
            for (int i = 0; i < n; i++) if (!rd[i]) for (int j = 0; j < n; j++) if (!cd[j] && S[i * n + j]) {
                double a = std::fabs(V[i * n + j]);
                if (a < 1e-300 || a < 0.01 * cmax[j]) continue;
                long cost = (long)(rc[i] - 1) * (cc[j] - 1); double mag = a / cmax[j];
                if (best < 0 || cost < best || (cost == best && mag > bestMag)) { best = cost; bestMag = mag; bp = i; bk = j; }
            }
            if (bp < 0) { ready = false; return; }
            pr[s] = bp; pc[s] = bk; rd[bp] = 1; cd[bk] = 1; ref[s] = std::fabs(V[bp * n + bk]);
            for (int i = 0; i < n; i++) if (!rd[i] && S[i * n + bk]) Li.push_back(i);
            for (int j = 0; j < n; j++) if (!cd[j] && S[bp * n + j]) Uj.push_back(j);
            for (int a = Ls.back(); a < (int)Li.size(); a++) {
                int i = Li[a]; double f = V[i * n + bk] / V[bp * n + bk];
                for (int b = Us.back(); b < (int)Uj.size(); b++) { int j = Uj[b]; V[i * n + j] -= f * V[bp * n + j]; S[i * n + j] = 1; }
            }
            Ls.push_back(Li.size()); Us.push_back(Uj.size());
        }
        active.clear(); for (int k = 0; k < n * n; k++) if (S[k]) active.push_back(k);   // pattern + fill
        // compile the replay into flat offset lists
        piv.clear(); lrow.clear(); lstart.assign(1, 0); upair.clear(); ustart.assign(1, 0); bsrc.clear(); bstart.assign(1, 0); prow.clear(); pcol.clear();
        for (int s = 0; s < n; s++) {
            int p = pr[s], k = pc[s]; piv.push_back(p * n + k); prow.push_back(p); pcol.push_back(k);
            for (int a = Ls[s]; a < Ls[s + 1]; a++) {
                int i = Li[a]; lrow.push_back(i); lrow.push_back(i * n + k);
                for (int b = Us[s]; b < Us[s + 1]; b++) { int j = Uj[b]; upair.push_back(i * n + j); upair.push_back(p * n + j); }
                ustart.push_back(upair.size());
            }
            lstart.push_back(lrow.size());
            for (int b = Us[s]; b < Us[s + 1]; b++) { bsrc.push_back(p * n + Uj[b]); bsrc.push_back(Uj[b]); }
            bstart.push_back(bsrc.size());
        }
        inv.assign(n, 0);
        ready = true;
    }
    // factor M in place (dense storage) and solve; false if a pivot collapsed
    bool solve(std::vector<double> &Mv, std::vector<double> &rv, std::vector<double> &xv) {
        double *M = Mv.data(), *r = rv.data(), *x = xv.data(), *iv = inv.data();
        const int *L = lrow.data(), *U = upair.data(); int u = 0, l = 0, us = 0;
        for (int s = 0; s < n; s++) {
            double pv = M[piv[s]];
            if (!(std::fabs(pv) > 1e-9 * ref[s])) return false;
            double ip = 1.0 / pv; iv[s] = ip; int p = prow[s];
            for (int le = lstart[s + 1]; l < le; l += 2) {
                int i = L[l]; double f = M[L[l + 1]] * ip; M[L[l + 1]] = f;
                for (int ue = ustart[++us]; u < ue; u += 2) M[U[u]] -= f * M[U[u + 1]];
                r[i] -= f * r[p];
            }
        }
        const int *B = bsrc.data();
        for (int s = n - 1; s >= 0; s--) {
            double sum = r[prow[s]];
            for (int b = bstart[s]; b < bstart[s + 1]; b += 2) sum -= M[B[b]] * x[B[b + 1]];
            x[pcol[s]] = sum * iv[s];
        }
        for (int i = 0; i < n; i++) if (!std::isfinite(x[i])) return false;
        return true;
    }
};

struct Circuit;

struct Element {
    virtual ~Element() {}
    virtual void stamp(Circuit &c) = 0;           // linear and companion stamps + Newton linearisation
    virtual void accept(Circuit &c) {}            // after a converged step: update history / digital state
    virtual bool nonlinear() const { return false; }
};

struct Circuit {
    std::map<std::string, int> idx;             // node name -> index (ground = -1)
    std::vector<std::string> names;
    std::vector<Element *> parts;
    int nNodes = 0, nExtra = 0;                  // extra unknowns: voltage-source branch currents
    std::vector<double> A, b, x, xprev;          // system, solution (this step), last accepted step
    double dt = 1.0 / 384000;
    bool be = false;                             // backward Euler (for settling the DC point fast)
    int maxIter = 60; double tol = 1e-6;
    int lastIters = 0; long failures = 0;

    int node(const std::string &n) {
        if (n == "0" || n == "gnd") return -1;
        auto it = idx.find(n);
        if (it != idx.end()) return it->second;
        idx[n] = nNodes++; names.push_back(n); return nNodes - 1;
    }
    int extra() { return nExtra++; }               // index offset applied after nodes are known
    int N() const { return nNodes + nExtra; }
    double v(int n) const { return n < 0 ? 0.0 : x[n]; }
    double vp(int n) const { return n < 0 ? 0.0 : xprev[n]; }
    double V(const std::string &n) { auto it = idx.find(n); return it == idx.end() ? 0 : x[it->second]; }
    // linear parts are stamped in two halves: their matrix once (until dt or a knob changes), their right-hand side
    // once per step; only the nonlinear parts are stamped on every Newton iteration
    enum { BOTH, MATRIX, RHS } mode = BOTH;
    void addA(int r, int c, double g) { if (mode != RHS && r >= 0 && c >= 0) { int k = r * N() + c; A[k] += g; if (!pat[k]) { pat[k] = 1; patGrew = true; } } }
    void addB(int r, double i) { if (mode != MATRIX && r >= 0) b[r] += i; }
    void G(int a, int k, double g) { addA(a, a, g); addA(k, k, g); addA(a, k, -g); addA(k, a, -g); }
    void I(int a, int k, double i) { addB(a, -i); addB(k, i); }        // current i flowing a -> k through the part
    int bi(int e) const { return nNodes + e; }      // row of extra unknown e

    std::vector<double> M_, r_, xold_;              // scratch (no allocation per step)
    std::vector<char> pat; bool patGrew = true; SparseLU lu; bool sparse = true; long reorders = 0, iters = 0, steps = 0;
    std::vector<int> patList; bool patListOk = false;
    bool predict = true; std::vector<double> xprev2; double dtPrev = 0; std::vector<long> *blame = nullptr, *failBlame = nullptr;
    bool oneIterOk = true;      // the predicted start already solves the circuit (Newton moved it < tol): accept it
    std::vector<double> Alin, blin; double linDt = -1; bool linBe = false, linDirty = true;
    std::vector<Element *> lin, nl;
    void invalidate() { linDirty = true; }          // call after changing a part's value (a knob)
    void buildLinear() {
        lin.clear(); nl.clear(); for (auto *p : parts) (p->nonlinear() ? nl : lin).push_back(p);
        std::fill(A.begin(), A.end(), 0.0); mode = MATRIX;
        for (int i = 0; i < nNodes; i++) addA(i, i, 1e-12);       // gmin
        for (auto *p : lin) p->stamp(*this);
        mode = BOTH; Alin = A; linDt = dt; linBe = be; linDirty = false;
    }
    void finalize() { A.assign(N() * N(), 0); b.assign(N(), 0); x.assign(N(), 0); xprev.assign(N(), 0);
                      M_.assign(N() * N(), 0); r_.assign(N(), 0); xold_.assign(N(), 0); pat.assign(N() * N(), 0); patGrew = true; }

    bool solveLinear() {
        if (sparse) {
            for (int attempt = 0; attempt < 2; attempt++) {
                if (patGrew || !lu.ready) {
                    lu.analyze(A, pat, N()); patGrew = false; reorders++;
                    patList.clear(); for (int k = 0; k < N() * N(); k++) if (pat[k]) patList.push_back(k);
                    patListOk = true; if (!lu.ready) break;
                }
                for (int k : lu.active) M_[k] = A[k];
                r_ = b;
                if (lu.solve(M_, r_, x)) return true;
                lu.ready = false;                       // a pivot collapsed: re-pick the order on these values
            }
        }
        return solveDense();
    }
    bool solveDense() {                              // dense LU with partial pivoting, in place on A/b -> x
        int n = N();
        std::vector<double> &M = M_, &r = r_; M = A; r = b;
        for (int k = 0; k < n; k++) {
            int p = k; double best = std::fabs(M[k * n + k]);
            for (int i = k + 1; i < n; i++) if (std::fabs(M[i * n + k]) > best) { best = std::fabs(M[i * n + k]); p = i; }
            if (best < 1e-30) return false;
            if (p != k) { for (int j = 0; j < n; j++) std::swap(M[k * n + j], M[p * n + j]); std::swap(r[k], r[p]); }
            double d = M[k * n + k];
            for (int i = k + 1; i < n; i++) {
                double f = M[i * n + k] / d; if (f == 0) continue;
                M[i * n + k] = 0;
                for (int j = k + 1; j < n; j++) M[i * n + j] -= f * M[k * n + j];
                r[i] -= f * r[k];
            }
        }
        for (int i = n - 1; i >= 0; i--) {
            double s = r[i];
            for (int j = i + 1; j < n; j++) s -= M[i * n + j] * x[j];
            x[i] = s / M[i * n + i];
        }
        return true;
    }

    int depth = 0; long substeps = 0;
    bool step() {                                    // one time step; if Newton does not converge, halve the step
        if (stepOnce(depth >= 6)) return true;
        double saved = dt; dt /= 2; depth++; substeps++;
        bool ok = step(); ok = step() && ok;
        depth--; dt = saved; return ok;
    }
    bool stepOnce(bool force) {                      // Newton until converged; unconverged is accepted only if forced
        steps++;
        if (predict && xprev2.size() == x.size() && dtPrev == dt) for (size_t i = 0; i < x.size(); i++) x[i] = 2 * xprev[i] - xprev2[i];
        else x = xprev;
        if (linDirty || linDt != dt || linBe != be) buildLinear();
        std::fill(b.begin(), b.end(), 0.0); mode = RHS;
        for (auto *p : lin) p->stamp(*this);
        mode = BOTH; blin = b;
        for (int it = 0; it < maxIter; it++) {
            if (sparse && patListOk && !patGrew) { for (int k : patList) A[k] = Alin[k]; }
            else A = Alin;
            b = blin; iters++;
            std::vector<double> &xold = xold_; xold = x;
            for (auto *p : nl) p->stamp(*this);
            if (!solveLinear()) { x = xold; break; }
            double err = 0;                               // scaled: 1 uV / 1 uA floor + 10 ppm of the value (-100 dB)
            for (int i = 0; i < N(); i++) err = std::max(err, std::fabs(x[i] - xold[i]) / (1 + 10 * std::fabs(x[i])));
            lastIters = it + 1;
            if (blame && it == 1 && err >= tol) { int w = 0; auto e = [&](int i) { return std::fabs(x[i] - xold[i]) / (1 + 10 * std::fabs(x[i])); };
                for (int i = 1; i < N(); i++) if (e(i) > e(w)) w = i; (*blame)[w]++; }
            if (err < tol && (it > 0 || oneIterOk)) { for (auto *p : parts) p->accept(*this); xprev2 = xprev; dtPrev = dt; xprev = x; return true; }
        }
        if (failBlame) { int w = 0; auto e = [&](int i) { return std::fabs(x[i] - xold_[i]) / (1 + 10 * std::fabs(x[i])); };
                         for (int i = 1; i < N(); i++) if (e(i) > e(w)) w = i; (*failBlame)[w]++; }   // diagnostics only
        if (!force) { x = xprev; return false; }
        failures++;
        for (auto *p : parts) p->accept(*this); xprev2 = xprev; dtPrev = dt; xprev = x; return false;
    }

    // DC operating point: ramp time steps with large dt until steady (caps open-ish), then restore dt
    void settle(double seconds) {
        long n = (long)(seconds / dt);
        for (long i = 0; i < n; i++) step();
    }
};

// ---------------- parts ----------------
struct Res : Element {
    int a, k; double R;
    Res(Circuit &c, std::string A_, std::string K, double r) : a(c.node(A_)), k(c.node(K)), R(r) {}
    void stamp(Circuit &c) override { c.G(a, k, 1.0 / R); }
};

struct Cap : Element {                               // trapezoidal companion
    int a, k; double C, ihist = 0;
    Cap(Circuit &c, std::string A_, std::string K, double cap) : a(c.node(A_)), k(c.node(K)), C(cap) {}
    void stamp(Circuit &c) override {
        double vprev = c.vp(a) - c.vp(k);
        if (c.be) { double g = C / c.dt; c.G(a, k, g); c.I(a, k, -g * vprev); return; }
        double g = 2 * C / c.dt;
        c.G(a, k, g);
        double ieq = -(g * vprev + ihist);            // i = g*v + ieq
        c.I(a, k, ieq);
    }
    void accept(Circuit &c) override {
        double vnow = c.v(a) - c.v(k), vprev = c.vp(a) - c.vp(k);
        if (c.be) { ihist = C / c.dt * (vnow - vprev); return; }
        double g = 2 * C / c.dt;
        ihist = g * (vnow - vprev) - ihist;           // capacitor current at this step
    }
};

// Inductor (trapezoidal companion), current flows a -> k. Added 2026-11-22 by the FrostSuite session as the ONE
// inductor for every circuit (the Fuzz Face's guitar pickup, the wah's inductor, transformer magnetising
// inductance): include mna.hpp, never write another. Since his ruling of 2026-11-22 (FrostSuite/SUITE.md,
// "Circuits are guides") this solver is for OFFLINE reference renders in test tools, never a plugin's audio path. R is the winding's series resistance (0 = ideal);
// with R > 0 the part is the series pair, stamped as one companion. Check: FrostSuite/tools/mna_ind_test.cpp.
struct Ind : Element {
    int a, k; double L, R, iprev = 0, vprev = 0, gUsed = 0, ieqUsed = 0;
    Ind(Circuit &c, std::string A_, std::string K, double henry, double ohms = 0)
        : a(c.node(A_)), k(c.node(K)), L(henry), R(ohms) {}
    void stamp(Circuit &c) override {
        // i' = (v - R i) / L. Trapezoidal: i_n = i_p + dt/(2L) (v_n - R i_n + v_p - R i_p)
        //   => i_n = g v_n + ieq, g = h/(1 + h R), ieq = (i_p (1 - h R) + h v_p) / (1 + h R), h = dt/(2L).
        // Backward Euler (c.be): i_n = (i_p + (dt/L) v_n) / (1 + dt R / L).
        double h = c.be ? c.dt / L : c.dt / (2 * L), d = 1 + h * R;
        gUsed = h / d;
        ieqUsed = c.be ? iprev / d : (iprev * (1 - h * R) + h * vprev) / d;
        c.G(a, k, gUsed); c.I(a, k, ieqUsed);
    }
    void accept(Circuit &c) override {
        double vnow = c.v(a) - c.v(k);
        iprev = gUsed * vnow + ieqUsed; vprev = vnow;
    }
    double current() const { return iprev; }
};

// Ideal transformer with a centre-tapped (split) secondary, for OFFLINE reference circuits only (SUITE.md,
// "Circuits are guides"). Added 2026-11-22 by the FrostSuite session for the Octavia's phase splitter; the one
// transformer for every reference circuit (amp output transformers too). Only the turns ratio lives here:
// magnetising inductance, leakage and winding resistances are separate mna::Ind / mna::Res parts.
// Nodes: primary ap-kp, secondary halves a1-k1 and a2-k2, dots on ap, a1, a2. n = (Ns/2)/Np (each half's ratio).
//   v(a1)-v(k1) = n (v(ap)-v(kp)),  v(a2)-v(k2) = n (v(ap)-v(kp)),  i_primary(into ap) = -n (i1 + i2)
// where i1, i2 are the currents flowing into a1 and a2 (two extra unknowns). For a plain two-winding transformer,
// tie k1 to a2 and use the outer ends, or leave the second half open. Check: FrostSuite/tools/mna_ind_test.cpp.
struct Xfmr : Element {
    int ap, kp, a1, k1, a2, k2, e1, e2; double n;
    Xfmr(Circuit &c, std::string Ap, std::string Kp, std::string A1, std::string K1, std::string A2, std::string K2, double ratio)
        : ap(c.node(Ap)), kp(c.node(Kp)), a1(c.node(A1)), k1(c.node(K1)), a2(c.node(A2)), k2(c.node(K2)),
          e1(c.extra()), e2(c.extra()), n(ratio) {}
    static Xfmr *turns(Circuit &c, std::string Ap, std::string Kp, std::string A1, std::string K1, std::string A2,
                       std::string K2, double Np, double Ns) { return new Xfmr(c, Ap, Kp, A1, K1, A2, K2, (Ns / 2) / Np); }
    void stamp(Circuit &c) override {
        int r1 = c.bi(e1), r2 = c.bi(e2);
        c.addA(a1, r1, 1); c.addA(k1, r1, -1);          // i1 leaves node a1 into the winding, returns at k1
        c.addA(a2, r2, 1); c.addA(k2, r2, -1);
        c.addA(ap, r1, -n); c.addA(ap, r2, -n);         // the primary carries -n (i1 + i2) into ap
        c.addA(kp, r1, n);  c.addA(kp, r2, n);
        c.addA(r1, a1, 1); c.addA(r1, k1, -1); c.addA(r1, ap, -n); c.addA(r1, kp, n);
        c.addA(r2, a2, 1); c.addA(r2, k2, -1); c.addA(r2, ap, -n); c.addA(r2, kp, n);
    }
    double i1(const Circuit &c) const { return c.x[c.nNodes + e1]; }
    double i2(const Circuit &c) const { return c.x[c.nNodes + e2]; }
};

struct VSrc : Element {                              // ideal voltage source a(+) k(-), value settable
    int a, k, e; double Vv;
    VSrc(Circuit &c, std::string A_, std::string K, double v) : a(c.node(A_)), k(c.node(K)), e(c.extra()), Vv(v) {}
    void stamp(Circuit &c) override {
        int r = c.bi(e);
        c.addA(a, r, 1); c.addA(k, r, -1); c.addA(r, a, 1); c.addA(r, k, -1); c.addB(r, Vv);
    }
};

struct ISrc : Element {                              // draws current I out of node a (to ground)
    int a; double I = 0;
    ISrc(Circuit &c, std::string A_) : a(c.node(A_)) {}
    void stamp(Circuit &c) override { c.addB(a, -I); }
};

struct Diode : Element {                             // Shockley diode, anode a, cathode k (+ optional reverse breakdown)
    int a, k; double Is, n, Vbr = 0, vd = 0, vcrit = 0;
    Diode(Circuit &c, std::string A_, std::string K, double is, double nn, double bv = 0)
        : a(c.node(A_)), k(c.node(K)), Is(is), n(nn), Vbr(bv) {}
    bool nonlinear() const override { return true; }
    void stamp(Circuit &c) override {
        double nvt = n * VT; if (vcrit == 0) vcrit = nvt * std::log(nvt / (std::sqrt(2.0) * Is));
        double vnew = c.v(a) - c.v(k);
        vd = pnjlim(vnew, vd, nvt, vcrit);
        double e = safe_exp(vd / nvt), id = Is * (e - 1), gd = Is * e / nvt;
        if (Vbr > 0) {                               // zener: reverse conduction past -Vbr
            double er = safe_exp((-vd - Vbr) / nvt);
            id -= Is * 1e3 * er; gd += Is * 1e3 * er / nvt;
        }
        gd += 1e-12;
        c.G(a, k, gd); c.I(a, k, id - gd * vd);
    }
};

struct BJT : Element {                               // Ebers-Moll (transport form), NPN or PNP
    int C_, B_, E_; double Is, Bf, Br; bool pnp; double vbe = 0, vbc = 0, vcrit = 0;
    BJT(Circuit &c, std::string col, std::string base, std::string em, double is, double bf, double br, bool p)
        : C_(c.node(col)), B_(c.node(base)), E_(c.node(em)), Is(is), Bf(bf), Br(br), pnp(p) {}
    bool nonlinear() const override { return true; }
    void stamp(Circuit &c) override {
        double s = pnp ? -1 : 1;
        if (vcrit == 0) vcrit = VT * std::log(VT / (std::sqrt(2.0) * Is));
        double nbe = s * (c.v(B_) - c.v(E_)), nbc = s * (c.v(B_) - c.v(C_));
        vbe = pnjlim(nbe, vbe, VT, vcrit); vbc = pnjlim(nbc, vbc, VT, vcrit);
        double ebe = safe_exp(vbe / VT), ebc = safe_exp(vbc / VT);
        double ict = Is * (ebe - ebc);                     // transport current C->E
        double ibe = Is / Bf * (ebe - 1), ibc = Is / Br * (ebc - 1);
        double gbe = Is / Bf * ebe / VT + 1e-12, gbc = Is / Br * ebc / VT + 1e-12;
        double gmf = Is * ebe / VT, gmr = Is * ebc / VT;
        // terminal currents (into device, NPN sense): ic = ict - ibc, ib = ibe + ibc, ie = -(ict + ibe)
        double ic = ict - ibc, ib = ibe + ibc;
        // linearise in (vbe, vbc):
        double dic_dvbe = gmf, dic_dvbc = -gmr - gbc;
        double dib_dvbe = gbe, dib_dvbc = gbc;
        double icEq = ic - dic_dvbe * vbe - dic_dvbc * vbc;
        double ibEq = ib - dib_dvbe * vbe - dib_dvbc * vbc;
        // in node terms (NPN): vbe = vB - vE, vbc = vB - vC ; for PNP signs flip: currents and voltages by s
        auto stampCurr = [&](int node, double sign, double eq, double dvbe, double dvbc) {
            // current INTO device at `node` = sign * (eq + dvbe*vbe + dvbc*vbc) with vbe = s(vB-vE), vbc = s(vB-vC)
            // KCL: current leaving the node into the device -> row adds +current
            double k1 = sign * dvbe * s, k2 = sign * dvbc * s;
            c.addA(node, B_, k1 + k2); c.addA(node, E_, -k1); c.addA(node, C_, -k2);
            c.addB(node, -sign * eq);
        };
        double sg = s;                                   // PNP currents are the negatives of NPN ones
        stampCurr(C_, sg, icEq, dic_dvbe, dic_dvbc);
        stampCurr(B_, sg, ibEq, dib_dvbe, dib_dvbc);
        stampCurr(E_, -sg, icEq + ibEq, dic_dvbe + dib_dvbe, dic_dvbc + dib_dvbc);
    }
};

struct JFET : Element {                              // N-channel Shichman-Hodges, symmetric (drain/source swap)
    int D, Gt, S; double Vto, Beta, Lambda;
    JFET(Circuit &c, std::string d, std::string g, std::string s, double vto, double beta, double lam)
        : D(c.node(d)), Gt(c.node(g)), S(c.node(s)), Vto(vto), Beta(beta), Lambda(lam) {}
    bool nonlinear() const override { return true; }
    static void ids(double vgs, double vds, double Vto, double B, double L, double &i, double &gm, double &gds) {
        double vov = vgs - Vto;
        if (vov <= 0) { i = 0; gm = 0; gds = 0; return; }
        if (vds < vov) { i = B * (2 * vov - vds) * vds * (1 + L * vds); gm = B * 2 * vds * (1 + L * vds);
                         gds = B * (2 * vov - 2 * vds) * (1 + L * vds) + B * (2 * vov - vds) * vds * L; }
        else { i = B * vov * vov * (1 + L * vds); gm = 2 * B * vov * (1 + L * vds); gds = B * vov * vov * L; }
    }
    void stamp(Circuit &c) override {
        int d = D, s = S; double vd = c.v(D), vs = c.v(S);
        if (vd < vs) { std::swap(d, s); std::swap(vd, vs); }     // the lower terminal acts as source
        double vg = c.v(Gt), vgs = vg - vs, vds = vd - vs, i, gm, gds;
        ids(vgs, vds, Vto, Beta, Lambda, i, gm, gds);
        gds += 1e-12;
        // i flows d -> s ; i = i0 + gm*(dvgs) + gds*(dvds)
        double ieq = i - gm * vgs - gds * vds;
        c.addA(d, d, gds); c.addA(d, s, -gds - gm); c.addA(d, Gt, gm);
        c.addA(s, d, -gds); c.addA(s, s, gds + gm); c.addA(s, Gt, -gm);
        c.addB(d, -ieq); c.addB(s, ieq);
    }
};

// Op-amp macromodel: input gm into an internal node y (dominant pole Rp||Cp, slew-limited current), y clamped
// softly inside the output swing, output = y through Rout. Datasheet numbers per type.
struct OpAmp : Element {
    int P, Nn, O, y, mid; double gm, Rp, Cp, Imax, vlo, vhi, Rout; double iy = 0; double ycap_hist = 0;
    int ey; double knee = 0.02;   // output VCVS extra; width of the soft output clip (V)
    OpAmp(Circuit &c, std::string p, std::string n, std::string o, std::string id, double A0, double gbw,
          double slew, double lo, double hi, double rout, std::string midNode)
        : P(c.node(p)), Nn(c.node(n)), O(c.node(o)), y(c.node(id + ".y")), mid(c.node(midNode)) {
        Rp = 1e6; gm = A0 / Rp; Cp = gm / (2 * M_PI * gbw); Imax = slew * Cp; vlo = lo; vhi = hi; Rout = rout;
        ey = c.extra();
    }
    bool nonlinear() const override { return true; }
    void stamp(Circuit &c) override {
        // transconductance with slew limit: i_y = Imax*tanh(gm*vd/Imax), injected into y (relative to mid)
        double vd = c.v(P) - c.v(Nn), arg = gm * vd / Imax, t = std::tanh(arg);
        double i = Imax * t, g = gm * (1 - t * t);
        double ieq = i - g * vd;
        // current INTO node y from source: stamp as  -> y row gets -(i) on b side as injection
        c.addA(y, P, -g); c.addA(y, Nn, g); c.addB(y, ieq);
        c.addA(mid, P, g); c.addA(mid, Nn, -g); c.addB(mid, -ieq);
        c.G(y, mid, 1.0 / Rp);
        // Cp (trapezoidal) between y and mid
        double vprev = c.vp(y) - c.vp(mid);
        if (c.be) { double gb = Cp / c.dt; c.G(y, mid, gb); c.I(y, mid, -gb * vprev); }
        else { double gc = 2 * Cp / c.dt; c.G(y, mid, gc); c.I(y, mid, -(gc * vprev + ycap_hist)); }
        // soft clamp of y to [vlo, vhi]: steep exponential conductances
        double vy = c.v(y), ks = knee, Gc = 1.0;
        auto clamp = [&](double over, double sign) {           // current out of y = sign*Gc*ks*softplus(over/ks)
            double z = over / ks; double sp = z > 30 ? z : std::log1p(std::exp(z)); double ds = z > 30 ? 1 : 1 / (1 + std::exp(-z));
            double ic = sign * Gc * ks * sp, gcl = Gc * ds;
            // ic depends on vy: d(ic)/d(vy) = gcl (both directions since over = sign*(vy - lim))
            c.addA(y, y, gcl); c.addB(y, -(ic - gcl * vy));
        };
        clamp(vy - vhi, +1); clamp(vlo - vy, -1);
        // output VCVS: v(O) - Rout*io = v(y)  -> branch current io leaving into O
        int r = c.bi(ey);
        c.addA(O, r, -1);                       // current io flows out of the source INTO node O
        c.addA(r, O, 1); c.addA(r, y, -1); c.addA(r, r, Rout);
    }
    void accept(Circuit &c) override {
        double vnow = c.v(y) - c.v(mid), vprev = c.vp(y) - c.vp(mid);
        if (c.be) { ycap_hist = Cp / c.dt * (vnow - vprev); return; }
        double gc = 2 * Cp / c.dt;
        ycap_hist = gc * (vnow - vprev) - ycap_hist;
    }
};

// An op-amp used as a comparator (the Blue Box's Schmitt trigger Z1B): its output snaps rail to rail at the slew rate
// when + crosses -. Solving it as a full op-amp makes Newton bounce between the two stable states at the snap (at
// 2x oversampling it failed ~100 times a second on his take, and each failure cost 60 iterations and a split step:
// the plugin's CPU spikes, 2026-11-18). Here the switching is decided once per accepted step, like the CD4013 below:
// the crossing time is interpolated inside the step and the output ramps from there at the slew rate, so the edge
// keeps its sub-step timing. Hysteresis still comes from the real feedback network around it.
struct Comparator : Element {
    int P, Nn, O, e; double vlo, vhi, slew, Rout; bool high = false; double out = 0, from = 0, tc = -1, vdPrev = 0; bool init = false;
    Comparator(Circuit &c, std::string p, std::string n, std::string o, double lo, double hi, double sl, double rout)
        : P(c.node(p)), Nn(c.node(n)), O(c.node(o)), vlo(lo), vhi(hi), slew(sl), Rout(rout) { e = c.extra(); out = lo; }
    void stamp(Circuit &c) override {
        int r = c.bi(e);
        c.addA(O, r, -1); c.addA(r, O, 1); c.addA(r, r, Rout); c.addB(r, out);
    }
    void accept(Circuit &c) override {
        double vd = c.v(P) - c.v(Nn);
        if (!init) { high = vd > 0; out = high ? vhi : vlo; init = true; vdPrev = vd; return; }
        if ((vd > 0) != high) {                                  // crossed during this step
            double f = (vdPrev != vd) ? vdPrev / (vdPrev - vd) : 1;  // fraction of the step before the crossing
            f = std::min(1.0, std::max(0.0, f));
            high = vd > 0; from = out; tc = (1 - f) * c.dt;      // time since the crossing, at the end of this step
        } else if (tc >= 0) tc += c.dt;
        if (tc >= 0) {                                           // next step's value: the slewed ramp one step on
            double target = high ? vhi : vlo, t = tc + c.dt, d = target - from, mv = slew * t;
            out = std::fabs(d) <= mv ? target : from + (d > 0 ? mv : -mv);
            if (out == target) tc = -1;
        }
        vdPrev = vd;
    }
};

// CD4013 D flip-flop half: rising clock edge latches D. Outputs Q / notQ are voltage sources through Rout.
struct DFF : Element {
    int clk, d, q, nq; int eq, enq; double vdd, Rout; bool state = false; double lastClk = 0; bool armed = false;
    DFF(Circuit &c, std::string ck, std::string D_, std::string Q, std::string NQ, double vd, double rout)
        : clk(c.node(ck)), d(c.node(D_)), q(c.node(Q)), nq(c.node(NQ)), vdd(vd), Rout(rout) { eq = c.extra(); enq = c.extra(); }
    void stamp(Circuit &c) override {
        auto src = [&](int node, int e, double val) { int r = c.bi(e);
            c.addA(node, r, -1); c.addA(r, node, 1); c.addA(r, r, Rout); c.addB(r, val); };
        src(q, eq, state ? vdd : 0); src(nq, enq, state ? 0 : vdd);
    }
    void accept(Circuit &c) override {
        double vc = c.v(clk), th = vdd * 0.5;
        if (lastClk < th && vc >= th) state = c.vp(d) > th;     // D sampled just before the edge
        lastClk = vc;
    }
};

} // namespace mna
