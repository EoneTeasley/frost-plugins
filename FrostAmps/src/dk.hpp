// FrostAmps' ONE circuit solver (namespace dk). FrostSuite ruling 2026-11-22: one tube-curve owner (src/tubes.hpp) and
// one offline solver (this file). Owner: the Plexi session. Written by the Blackface AB763 session as
// tubes_blackface.hpp (kept verbatim in attic/ as the record); the Plexi session's own DK solver (tubes_plexi.hpp)
// was retired to attic/ in the same fold, and this one gained what the Plexi circuit needed, every addition OPT-IN so
// a circuit that does not ask for it runs bit for bit as before: backward-Euler parts (C/L with be = true), current-
// source inputs (I), source-current outputs (outI), a tube count on pentodes, and a fallback Newton (robust = true).
//
// USE: the *_circuit.hpp references (solved per sample, OFFLINE ONLY: his ruling 2026-11-22, SUITE.md "Circuits are
// guides, not the engine") and the linear-filter compilers in the plugins (a Net with no tubes is a plain state-space
// filter, recompiled only when a knob moves). Tube curves come from tubes.hpp; this file only adapts them to ports.
//
// How (the Blackface session's words): each stage is reduced ONCE (whenever a knob moves) to the nonlinear state-space
// form of the "DK method" (D. T. Yeh, "Automated physical modeling of nonlinear audio circuits for real-time audio
// effects", IEEE TASLP 2012; M. Holters & U. Zoelzer, "A generalized method for the derivation of non-linear
// state-space models from circuit schematics", EUSIPCO 2015): per sample only the tube currents are solved by Newton,
// in a space as small as the number of tube terminals. Same answer as solving the full circuit (trapezoidal rule,
// every part at its schematic value), a fraction of the work. PedalCircuits/src/mna.hpp re-solves the whole matrix
// every Newton iteration and is not used here.
//
// Tubes: NONE modelled here. Every curve is src/tubes.hpp's: the 7025/12AX7 is its Dempwolf triode tubes::k12AX7 (with
// its grid current), the 12AT7 its Koren tubes::k12AT7, the 6L6GC, 6V6GT and EL34 its Koren pentodes (the Koren
// triode's slopes are taken by central differences: tubes.hpp has no port form for it).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include "tubes.hpp"

namespace dk {

// ------------------------------------------------------------------ tubes (all from src/tubes.hpp)
// A TriodeModel names one tubes.hpp triode, Dempwolf form (dw) or Koren form (kt). A PentodeModel IS tubes.hpp's.
struct TriodeModel {
    tubes::TriodeParams dw{}; tubes::KorenTriode kt{}; bool koren = false;
    double mu() const { return koren ? kt.mu : dw.mu; }
};
using PentodeModel = tubes::PentodeParams;
// the AB763 sheets' preamp and vibrato tube is the 7025, a low-noise 12AX7 (the same curves)
inline const TriodeModel k12AX7{tubes::k12AX7, {}, false};
inline const TriodeModel k12AT7{{}, tubes::k12AT7, true};
inline constexpr PentodeModel k6L6GC = tubes::k6L6GC;
inline constexpr PentodeModel k6V6GT = tubes::k6V6GT;

using tubes::softplus; using tubes::sigmoid;

// plate current (plate -> cathode) and its slopes dIp/dVgk, dIp/dVpk
inline void triodePlate(const TriodeModel &m, double vg, double vp, double &ip, double &dg, double &dp) {
    if (!m.koren) {
        double v[2] = {vg, vp}, i[2], J[4]; tubes::triode(m.dw, 1, v, i, J);
        ip = i[1]; dg = J[2]; dp = J[3] + 1e-9; return;
    }
    const double h = 1e-4;
    ip = tubes::plateCurrent(m.kt, vp, vg);
    dg = (tubes::plateCurrent(m.kt, vp, vg + h) - tubes::plateCurrent(m.kt, vp, vg - h)) / (2 * h);
    dp = (tubes::plateCurrent(m.kt, vp + h, vg) - tubes::plateCurrent(m.kt, vp - h, vg)) / (2 * h) + 1e-9;
}
// grid current (grid -> cathode) and its slope
inline void gridCurrent(const TriodeModel &m, double vgk, double &i, double &g) {
    if (!m.koren) { tubes::gridCurrent(m.dw.Gg, m.dw.Cg, m.dw.xi, m.dw.Cg * vgk, i, g); i += m.dw.Ig0; return; }
    i = tubes::gridCurrent(m.kt, vgk);
    g = vgk > 0 && m.kt.gk > 0 ? m.kt.gx * m.kt.gk * std::pow(vgk, m.kt.gx - 1) : 0.0;
}
// conduction only, without Dempwolf's constant leakage Ig0 (80 nA): what clamps a grid's peaks. The leakage is a DC
// offset that a stage's coupling cap blocks; leaving it in a stage table puts a step where the table starts adding
// grid current (on the Deluxe, whose cathodes sit at 1.5 V, exactly at zero signal: 7% THD at every level).
inline void gridConduction(const TriodeModel &m, double vgk, double &i, double &g) {
    gridCurrent(m, vgk, i, g); if (!m.koren) i -= m.dw.Ig0;
}
inline void gridCurrent(const PentodeModel &p, double vgk, double &i, double &g) {
    tubes::gridCurrent(p.Gg, p.Cg, p.xi, p.Cg * vgk, i, g);
}
// pentode: plate and screen currents; J rows 1 (screen), 2 (plate), columns Vg1k, Vg2k, Vpk (row 0 left 0: grid 1 is
// gridCurrent's)
inline void pentode(const PentodeModel &m, double v1, double v2, double vp, double &ip, double &ig2, double J[3][3]) {
    double v[3] = {v1, v2, vp}, i[3], Jt[9]; tubes::pentode(m, 1, v, i, Jt);
    ig2 = i[1]; ip = i[2];
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) J[r][c] = r == 0 ? 0.0 : Jt[r * 3 + c];
    J[2][2] += 1e-9; J[1][1] += 1e-9;
}

// ------------------------------------------------------------------ the solver
// A stage: resistors, capacitors, inductors, ideal transformers, voltage-source inputs, and nonlinear devices
// (triodes, pentodes, a time-varying conductance). Node "0" is ground.
class Net {
public:
    enum DevType { Triode, Pentode, VarG, Neon };
    int node(const std::string &n) {
        if (n == "0") return -1;
        for (size_t i = 0; i < names.size(); i++) if (names[i] == n) return (int)i;
        names.push_back(n); return (int)names.size() - 1;
    }
    int R(const std::string &a, const std::string &b, double ohms) { res.push_back({node(a), node(b), ohms}); dirty = true; return (int)res.size() - 1; }
    void setR(int id, double ohms) { if (res[id].r != ohms) { res[id].r = ohms; dirty = true; } }
    // be = true: backward Euler instead of the trapezoid rule, for a stiff parasitic whose time constant is far under
    // one step (the trapezoid would ring it at Nyquist)
    int C(const std::string &a, const std::string &b, double f, bool be = false) { caps.push_back({node(a), node(b), f, be}); return (int)caps.size() - 1; }
    int L(const std::string &a, const std::string &b, double h, bool be = false) { inds.push_back({node(a), node(b), h, be}); return (int)inds.size() - 1; }
    int V(const std::string &a, const std::string &b) {                     // input u[k]
        if (!isrcs.empty()) std::abort();                                     // every V before the first I (input order)
        srcs.push_back({node(a), node(b)}); return (int)srcs.size() - 1;
    }
    // current-source input: injects u[ns + k] amps INTO node a (inputs: every V source first, then the I sources)
    int I(const std::string &a) { isrcs.push_back(node(a)); return (int)(srcs.size() + isrcs.size()) - 1; }
    // ideal transformer: V(a1)-V(b1) = n (V(a2)-V(b2)), power conserved
    void X(const std::string &a1, const std::string &b1, const std::string &a2, const std::string &b2, double n) {
        xfs.push_back({node(a1), node(b1), node(a2), node(b2), n});
    }
    int out(const std::string &a, const std::string &b = "0") { outs.push_back({node(a), node(b)}); outSrc.push_back(-1); return (int)outs.size() - 1; }
    // output: the current V source s delivers into the circuit at its + node (the same sign as dcSourceCurrent)
    int outI(int s) { outs.push_back({-1, -1}); outSrc.push_back(s); return (int)outs.size() - 1; }
    int triode(const std::string &g, const std::string &p, const std::string &k, const TriodeModel *m, double count = 1) {
        Dev d{Triode, (int)ports.size(), 2, m, nullptr, count, 0};
        ports.push_back({node(g), node(k)}); ports.push_back({node(p), node(k)});
        devs.push_back(d); return (int)devs.size() - 1;
    }
    // count: matched tubes in parallel solved as one (exact for matched tubes; 1 multiplies by one, bit for bit)
    int pentode(const std::string &g1, const std::string &g2, const std::string &p, const std::string &k, const PentodeModel *m,
                double count = 1) {
        Dev d{Pentode, (int)ports.size(), 3, nullptr, m, count, 0};
        ports.push_back({node(g1), node(k)}); ports.push_back({node(g2), node(k)}); ports.push_back({node(p), node(k)});
        devs.push_back(d); return (int)devs.size() - 1;
    }
    int varG(const std::string &a, const std::string &b, double siemens) {
        Dev d{VarG, (int)ports.size(), 1, nullptr, nullptr, 1, siemens};
        ports.push_back({node(a), node(b)}); devs.push_back(d); return (int)devs.size() - 1;
    }
    void setG(int dev, double siemens) { devs[dev].g = siemens; }
    // a neon lamp a -> b: dark below its maintaining voltage vm, then a steep conductance g (no strike hysteresis)
    int neon(const std::string &a, const std::string &b, double vm, double g) {
        Dev d{Neon, (int)ports.size(), 1, nullptr, nullptr, vm, g};
        ports.push_back({node(a), node(b)}); devs.push_back(d); return (int)devs.size() - 1;
    }
    // state snapshots (no allocation after the first): the DC operating point is saved once and restored on reset
    void snapshot() { sx = x; sv = v; svp = vprev; si = i; }
    // (vprev2 follows vprev on restore: a reset starts the predictor flat)
    void restore() { x = sx; v = sv; vprev = svp; vprev2 = svp; i = si; }
    void kick(int state, double dx) { x[state] += dx; }
    void zero() { std::fill(x.begin(), x.end(), 0.0); std::fill(v.begin(), v.end(), 0.0); std::fill(vprev.begin(), vprev.end(), 0.0);
                  std::fill(vprev2.begin(), vprev2.end(), 0.0); std::fill(i.begin(), i.end(), 0.0); }
    int capState(int capIndex) const { return capIndex; }
    // DC current delivered by input source s (into the circuit at its + node), after operatingPoint
    double dcSourceCurrent(int s) const { return -z[nn + s]; }

    // Reduce the circuit to state-space form at time step T. dc: capacitors open, inductors shorted (for the
    // operating point). Allocates only the first time it sees a size.
    void compile(double T, bool dc = false) {
        Tstep = T; dcMode = dc;
        nn = (int)names.size(); ns = (int)srcs.size(); nxf = (int)xfs.size(); nIndRows = dc ? (int)inds.size() : 0;
        Z = nn + ns + nxf + nIndRows; nx = (int)(caps.size() + inds.size()); nu = ns + (int)isrcs.size(); np = (int)ports.size(); no = (int)outs.size();
        if (nx > kMaxX || nu > kMaxU || np > kMaxP) std::abort();   // a circuit bigger than the fixed scratch arrays
        S.assign((size_t)Z * Z, 0.0);
        auto A = [&](int r, int c, double v) { if (r >= 0 && c >= 0) S[(size_t)r * Z + c] += v; };
        auto G = [&](int a, int b, double g) { A(a, a, g); A(b, b, g); A(a, b, -g); A(b, a, -g); };
        for (int i = 0; i < nn; i++) A(i, i, 1e-12);
        for (auto &r : res) G(r.a, r.b, 1.0 / r.r);
        gx.assign(nx, 0.0); sgn.assign(nx, 0.0); cf.assign(nx, 2.0);
        for (size_t c = 0; c < caps.size(); c++) {
            double g = dc ? 0.0 : (caps[c].be ? 1.0 : 2.0) * caps[c].c / T;
            G(caps[c].a, caps[c].b, g); gx[c] = g; sgn[c] = caps[c].be ? 0 : -1; if (caps[c].be) cf[c] = 1;
        }
        for (size_t l = 0; l < inds.size(); l++) {
            size_t k = caps.size() + l;
            if (dc) { gx[k] = 0; sgn[k] = 0; continue; }       // shorted by a source row below
            double g = inds[l].be ? T / inds[l].h : T / (2.0 * inds[l].h);
            G(inds[l].a, inds[l].b, g); gx[k] = g; sgn[k] = +1; if (inds[l].be) cf[k] = 1;
        }
        int row = nn;
        for (auto &s : srcs) { A(s.a, row, 1); A(s.b, row, -1); A(row, s.a, 1); A(row, s.b, -1); row++; }
        for (auto &x : xfs) {
            A(x.a1, row, 1); A(x.b1, row, -1); A(x.a2, row, -x.n); A(x.b2, row, x.n);
            A(row, x.a1, 1); A(row, x.b1, -1); A(row, x.a2, -x.n); A(row, x.b2, x.n); row++;
        }
        if (dc) for (auto &l : inds) { A(l.a, row, 1); A(l.b, row, -1); A(row, l.a, 1); A(row, l.b, -1); row++; }
        // right-hand sides: one column per state, input, port
        const int nr = nx + nu + np;
        W.assign((size_t)Z * nr, 0.0);
        auto Bv = [&](int r, int col, double v) { if (r >= 0) W[(size_t)r * nr + col] += v; };
        for (size_t c = 0; c < caps.size(); c++) { Bv(caps[c].a, (int)c, +1); Bv(caps[c].b, (int)c, -1); }
        for (size_t l = 0; l < inds.size(); l++) { int k = (int)(caps.size() + l); Bv(inds[l].a, k, -1); Bv(inds[l].b, k, +1); }
        for (int s = 0; s < ns; s++) Bv(nn + s, nx + s, 1);
        for (size_t s = 0; s < isrcs.size(); s++) Bv(isrcs[s], nx + ns + (int)s, 1);
        for (int p = 0; p < np; p++) { Bv(ports[p].a, nx + nu + p, -1); Bv(ports[p].b, nx + nu + p, +1); }
        Sw = S; luSolve(Sw, W, Z, nr);   // W <- S^-1 W (Sw is scratch: no allocation after the first compile)
        auto rowOf = [&](int a, int b, int col) {   // (V(a) - V(b)) entry of column col
            double v = 0; if (a >= 0) v += W[(size_t)a * nr + col]; if (b >= 0) v -= W[(size_t)b * nr + col]; return v;
        };
        Ax.assign((size_t)nx * nx, 0); Bu.assign((size_t)nx * nu, 0); Ci.assign((size_t)nx * np, 0);
        Dx.assign((size_t)np * nx, 0); Eu.assign((size_t)np * nu, 0); F.assign((size_t)np * np, 0);
        Ox.assign((size_t)no * nx, 0); Ou.assign((size_t)no * nu, 0); Oi.assign((size_t)no * np, 0);
        for (int k = 0; k < nx; k++) {
            int a, b; endpoints(k, a, b);
            for (int j = 0; j < nx; j++) Ax[(size_t)k * nx + j] = cf[k] * gx[k] * rowOf(a, b, j) + (j == k ? sgn[k] : 0);
            for (int j = 0; j < nu; j++) Bu[(size_t)k * nu + j] = cf[k] * gx[k] * rowOf(a, b, nx + j);
            for (int j = 0; j < np; j++) Ci[(size_t)k * np + j] = cf[k] * gx[k] * rowOf(a, b, nx + nu + j);
        }
        for (int p = 0; p < np; p++) {
            for (int j = 0; j < nx; j++) Dx[(size_t)p * nx + j] = rowOf(ports[p].a, ports[p].b, j);
            for (int j = 0; j < nu; j++) Eu[(size_t)p * nu + j] = rowOf(ports[p].a, ports[p].b, nx + j);
            for (int j = 0; j < np; j++) F[(size_t)p * np + j] = rowOf(ports[p].a, ports[p].b, nx + nu + j);
        }
        for (int o = 0; o < no; o++) {
            if (outSrc[o] >= 0) {   // current delivered = -(the source row's unknown)
                const size_t r = (size_t)(nn + outSrc[o]) * nr;
                for (int j = 0; j < nx; j++) Ox[(size_t)o * nx + j] = -W[r + j];
                for (int j = 0; j < nu; j++) Ou[(size_t)o * nu + j] = -W[r + nx + j];
                for (int j = 0; j < np; j++) Oi[(size_t)o * np + j] = -W[r + nx + nu + j];
                continue;
            }
            for (int j = 0; j < nx; j++) Ox[(size_t)o * nx + j] = rowOf(outs[o].a, outs[o].b, j);
            for (int j = 0; j < nu; j++) Ou[(size_t)o * nu + j] = rowOf(outs[o].a, outs[o].b, nx + j);
            for (int j = 0; j < np; j++) Oi[(size_t)o * np + j] = rowOf(outs[o].a, outs[o].b, nx + nu + j);
        }
        // the same matrices fused row by row over z = [x, u, i], so each update is one contiguous dot product
        const int nz = nx + nu + np;
        AX.assign((size_t)nx * nz, 0); OX.assign((size_t)no * nz, 0); DX.assign((size_t)np * (nx + nu), 0);
        for (int k = 0; k < nx; k++) {
            for (int j = 0; j < nx; j++) AX[(size_t)k * nz + j] = Ax[(size_t)k * nx + j];
            for (int j = 0; j < nu; j++) AX[(size_t)k * nz + nx + j] = Bu[(size_t)k * nu + j];
            for (int j = 0; j < np; j++) AX[(size_t)k * nz + nx + nu + j] = Ci[(size_t)k * np + j];
        }
        for (int o = 0; o < no; o++) {
            for (int j = 0; j < nx; j++) OX[(size_t)o * nz + j] = Ox[(size_t)o * nx + j];
            for (int j = 0; j < nu; j++) OX[(size_t)o * nz + nx + j] = Ou[(size_t)o * nu + j];
            for (int j = 0; j < np; j++) OX[(size_t)o * nz + nx + nu + j] = Oi[(size_t)o * np + j];
        }
        for (int q = 0; q < np; q++) {
            for (int j = 0; j < nx; j++) DX[(size_t)q * (nx + nu) + j] = Dx[(size_t)q * nx + j];
            for (int j = 0; j < nu; j++) DX[(size_t)q * (nx + nu) + nx + j] = Eu[(size_t)q * nu + j];
        }
        // node voltages (for the operating point / tests): keep the full W
        Wfull = W; nrFull = nr;
        if ((int)x.size() != nx) x.assign(nx, 0.0);
        if ((int)v.size() != np) { v.assign(np, 0.0); vprev.assign(np, 0.0); vprev2.assign(np, 0.0); i.assign(np, 0.0); }
        if ((int)y.size() != no) y.assign(no, 0.0);
        p.assign(np, 0.0);
        for (auto &d : devs) for (int k = d.p0; k < d.p0 + d.n; k++) { blk0[k] = d.p0; blk1[k] = d.p0 + d.n; }   // each port's device block
        dirty = false;
    }

    // one sample: u = inputs (volts), returns outputs in y
    int lastIters = 0; long totalIters = 0, steps = 0, misses = 0, fails = 0;   // fails: samples that ended unconverged (any cause)
    // Newton stops when its last correction is under tol volts (per 1 + 1% of the port voltage); the currents then take
    // that correction to first order, leaving ~curvature x tol^2: < 1e-9 A on a 12AX7, -100 dB on a 100k plate load
    double tol = 1e-3;
    void step(const double *u) {
        const int nz = nx + nu + np;
        std::array<double, kMaxX + kMaxU + kMaxP> zz;
        for (int j = 0; j < nx; j++) zz[j] = x[j];
        for (int j = 0; j < nu; j++) zz[nx + j] = u[j];
        for (int k = 0; k < np; k++) p[k] = dot(&DX[(size_t)k * (nx + nu)], zz.data(), nx + nu);
        // start from the quadratic extrapolation of the last three solutions (error ~ amplitude x (w T)^3, so a
        // guitar-band signal is usually inside tol after the first Newton correction)
        std::array<double, kMaxP> vg;
        for (int k = 0; k < np; k++) vg[k] = 3 * (v[k] - vprev[k]) + vprev2[k];
        if (np > 0) solvePorts(vg.data());   // a linear network (no tube) is a plain state-space filter
        for (int k = 0; k < np; k++) { vprev2[k] = vprev[k]; vprev[k] = v[k]; v[k] = vg[k]; }
        for (int k = 0; k < np; k++) zz[nx + nu + k] = i[k];
        for (int o = 0; o < no; o++) y[o] = dot(&OX[(size_t)o * nz], zz.data(), nz);
        for (int k = 0; k < nx; k++) x[k] = dot(&AX[(size_t)k * nz], zz.data(), nz);
        steps++;
    }

    // DC operating point with inputs u: caps open, inductors shorted; ramps the inputs up (source stepping) so Newton
    // never starts far from an answer. Leaves the state ready for compile(T) + step(). Not for the audio thread.
    void operatingPoint(const double *u) {
        compile(1.0, true);
        std::vector<double> uu(nu);
        std::fill(v.begin(), v.end(), 0.0);
        for (int s = 1; s <= 40; s++) {
            for (int j = 0; j < nu; j++) uu[j] = u[j] * s / 40.0;
            for (int k = 0; k < np; k++) { double q = 0; for (int j = 0; j < nu; j++) q += Eu[(size_t)k * nu + j] * uu[j]; p[k] = q; }
            std::array<double, kMaxP> vg; for (int k = 0; k < np; k++) vg[k] = v[k];
            for (int rep = 0; rep < 20; rep++) solvePorts(vg.data());
            for (int k = 0; k < np; k++) v[k] = vg[k];
        }
        // node voltages at DC
        z.assign(Z, 0.0);
        for (int r = 0; r < Z; r++) {
            double s = 0;
            for (int j = 0; j < nu; j++) s += Wfull[(size_t)r * nrFull + nx + j] * u[j];
            for (int j = 0; j < np; j++) s += Wfull[(size_t)r * nrFull + nx + nu + j] * i[j];
            z[r] = s;
        }
        dcI.assign(inds.size(), 0.0);
        for (size_t l = 0; l < inds.size(); l++) dcI[l] = z[nn + ns + nxf + l];   // source-row current = inductor current
        haveDC = true;
    }
    // after operatingPoint: compile at the audio step and load the capacitor/inductor states from the DC answer
    void startFromDC(double T) {
        compile(T, false);
        for (size_t c = 0; c < caps.size(); c++) { double vc = vnode(caps[c].a) - vnode(caps[c].b); x[c] = gx[c] * vc; }   // i = g v - h = 0
        for (size_t l = 0; l < inds.size(); l++) x[caps.size() + l] = dcI[l];                                       // i = g v + h, v = 0
        for (int k = 0; k < np; k++) vprev[k] = vprev2[k] = v[k];
    }
    double vnode(int n) const { return n < 0 ? 0.0 : z[n]; }
    double dcNode(const std::string &n) const { for (size_t k = 0; k < names.size(); k++) if (names[k] == n) return z[k]; return 0; }
    double portV(int k) const { return v[k]; }
    double portI(int k) const { return i[k]; }
    int states() const { return nx; } int portCount() const { return np; } int outCount() const { return no; } int nodeCount() const { return Z; }
    // A LINEAR network (no tube or other device) as its plain matrices, for an engine that runs it itself at a high
    // rate (opt-in, added 2026-11-23 for the Bassbreaker 15, whose four networks cost 3 % of a core through step();
    // step() and every other user are unchanged). After compile(T): with z = [x (states), u (inputs)],
    //   outputs  y[o] = sum_j O[o * (nx + nu) + j] * z[j]     (from the states BEFORE the update, as step() does)
    //   states   x'[k] = sum_j A[k * (nx + nu) + j] * z[j]
    // Returns false (and fills nothing) if the network has devices.
    bool linearMatrices(std::vector<double> &A, std::vector<double> &O) const {
        if (np != 0) return false;
        const int nz = nx + nu; A.assign(AX.begin(), AX.begin() + (size_t)nx * nz); O.assign(OX.begin(), OX.begin() + (size_t)no * nz);
        return true;
    }

    bool dirty = true;
    std::vector<double> y;
    static constexpr int kMaxP = 16, kMaxX = 48, kMaxU = 8;

private:
    struct Res { int a, b; double r; };
    struct Cap { int a, b; double c; bool be; };
    struct Ind { int a, b; double h; bool be; };
    struct Src { int a, b; };
    struct Xf { int a1, b1, a2, b2; double n; };
    struct Port { int a, b; };
    struct Dev { DevType type; int p0, n; const TriodeModel *tm; const PentodeModel *pm; double count; double g; };
    std::vector<std::string> names;
    std::vector<Res> res; std::vector<Cap> caps; std::vector<Ind> inds; std::vector<Src> srcs; std::vector<Xf> xfs;
    std::vector<Port> ports, outs; std::vector<Dev> devs; std::vector<int> isrcs, outSrc;
    int nn = 0, ns = 0, nxf = 0, nIndRows = 0, Z = 0, nx = 0, nu = 0, np = 0, no = 0, nrFull = 0;
    double Tstep = 1; bool dcMode = false, haveDC = false;
    std::vector<double> sx, sv, svp, si;
    std::array<int, kMaxP> blk0{}, blk1{};
    std::vector<double> S, Sw, W, Wfull, gx, sgn, cf, Ax, Bu, Ci, Dx, Eu, F, Ox, Ou, Oi, x, v, vprev, vprev2, i, p, z, dcI, AX, OX, DX;

    void endpoints(int k, int &a, int &b) const {
        if (k < (int)caps.size()) { a = caps[k].a; b = caps[k].b; }
        else { a = inds[k - caps.size()].a; b = inds[k - caps.size()].b; }
    }
    // currents of every device at port voltages vv, and the (block diagonal) Jacobian dI/dV
    void currents(const double *vv, double *ii, double *J) const {
        for (int a = 0; a < np * np; a++) J[a] = 0;
        for (auto &d : devs) {
            const int b = d.p0;
            if (d.type == Triode) {
                double ig, gg, ip, dg, dp;
                gridCurrent(*d.tm, vv[b], ig, gg);
                triodePlate(*d.tm, vv[b], vv[b + 1], ip, dg, dp);
                ii[b] = ig * d.count; ii[b + 1] = ip * d.count;
                J[b * np + b] = gg * d.count; J[(b + 1) * np + b] = dg * d.count; J[(b + 1) * np + b + 1] = dp * d.count;
            } else if (d.type == Pentode) {
                double ig1, gg, ip, ig2, PJ[3][3];
                gridCurrent(*d.pm, vv[b], ig1, gg);
                dk::pentode(*d.pm, vv[b], vv[b + 1], vv[b + 2], ip, ig2, PJ);
                ii[b] = ig1 * d.count; ii[b + 1] = ig2 * d.count; ii[b + 2] = ip * d.count;
                J[b * np + b] = gg * d.count;
                for (int r = 1; r < 3; r++) for (int c = 0; c < 3; c++) J[(b + r) * np + b + c] = PJ[r][c] * d.count;
            } else if (d.type == VarG) {
                ii[b] = d.g * vv[b]; J[b * np + b] = d.g;
            } else {   // Neon: count holds vm, g the lit conductance; 1 V wide knee
                const double a = vv[b] - d.count;
                ii[b] = d.g * softplus(a); J[b * np + b] = d.g * sigmoid(a) + 1e-12;
            }
        }
    }
    // Newton on the port voltages: v = p + F i(v)
    // Newton on v = p + F i(v). A port whose device draws no current and has no slope there (a grid below its knee,
    // a dark neon) has an all-zero Jacobian column, so it cannot couple back into the others: the system is solved
    // over the live ports only and the dead ones follow by substitution. Exact, and most of the time it halves np.
    // 400: the 25 V step limit below keeps Newton off the tubes' corners, but a transformer's flyback can move a plate
    // 2 kV in one sample (the reverb driver cut off by a 1 V note); it must be allowed to get there. Normal samples take 2-5.
    static constexpr int kMaxIters = 400;
    void solvePorts(double *vv) {
        std::array<double, kMaxP> ii, res, dv; std::array<double, kMaxP * kMaxP> J, M, Mr;
        std::array<int, kMaxP> act; std::array<bool, kMaxP> live;
        int it = 0; bool done = false;
        for (; it < kMaxIters; it++) {
            currents(vv, ii.data(), J.data());
            int na = 0;
            for (int c = 0; c < np; c++) {
                bool any = false; for (int k = blk0[c]; k < blk1[c]; k++) any |= J[k * np + c] != 0.0;
                live[c] = any; if (any) act[na++] = c;
            }
            for (int a = 0; a < np; a++) {
                res[a] = p[a] + dot(&F[(size_t)a * np], ii.data(), np) - vv[a];
                for (int q = 0; q < na; q++) {
                    const int c = act[q]; double m = 0;
                    for (int k = blk0[c]; k < blk1[c]; k++) m += F[(size_t)a * np + k] * J[k * np + c];
                    M[a * np + c] = m;
                }
            }
            // live block: (FJ - I) dv = -res
            for (int r = 0; r < na; r++) {
                for (int q = 0; q < na; q++) Mr[r * na + q] = M[act[r] * np + act[q]] - (r == q ? 1.0 : 0.0);
                dv[r] = -res[act[r]];
            }
            if (na > 0 && !gauss(Mr.data(), dv.data(), na)) break;
            std::array<double, kMaxP> d;
            for (int r = 0; r < na; r++) d[act[r]] = dv[r];
            for (int k = 0; k < np; k++) if (!live[k]) {   // dead port: dv_k = res_k + sum over live c of (FJ)[k][c] dv_c
                double s = res[k]; for (int q = 0; q < na; q++) s += M[k * np + act[q]] * dv[q];
                d[k] = s;
            }
            double step = 0;
            for (int a = 0; a < np; a++) {
                const double dd = std::max(-25.0, std::min(25.0, d[a]));   // no port moves more than 25 V per iteration
                vv[a] += dd; d[a] = dd; step = std::max(step, std::fabs(dd) / (1.0 + 0.01 * std::fabs(vv[a])));
            }
            if (step < tol) {
                // converged: the currents at the final voltages to first order (i + J dv), not a fresh evaluation
                for (int a = 0; a < np; a++) { double s = ii[a]; for (int k = blk0[a]; k < blk1[a]; k++) s += J[a * np + k] * d[k]; i[a] = s; }
                it++; done = true; break;
            }
        }
        if (it >= kMaxIters) misses++;
        if (!done) fails++;
        lastIters = it; totalIters += it;
        if (!done) { currents(vv, ii.data(), J.data()); for (int a = 0; a < np; a++) i[a] = ii[a]; }
    }
    // 4 accumulators: lets the core overlap the multiply-adds of a short row (no reassociation flags needed)
    static double dot(const double *a, const double *b, int n) {
        double s0 = 0, s1 = 0, s2 = 0, s3 = 0; int j = 0;
        for (; j + 4 <= n; j += 4) { s0 += a[j] * b[j]; s1 += a[j + 1] * b[j + 1]; s2 += a[j + 2] * b[j + 2]; s3 += a[j + 3] * b[j + 3]; }
        for (; j < n; j++) s0 += a[j] * b[j];
        return (s0 + s1) + (s2 + s3);
    }
    // Gaussian elimination with partial pivoting, M row-major n x n. Sized at compile time (n <= kMaxP) so each size
    // is fully unrolled: on the per-sample path this was a third of the run time as a loop over a runtime n.
    template <int N> static bool gaussN(double *M, double *b) {
        for (int k = 0; k < N; k++) {
            int piv = k; double best = std::fabs(M[k * N + k]);
            for (int r = k + 1; r < N; r++) { const double a = std::fabs(M[r * N + k]); if (a > best) { best = a; piv = r; } }
            if (!(best > 1e-300)) return false;
            if (piv != k) { for (int c = k; c < N; c++) std::swap(M[k * N + c], M[piv * N + c]); std::swap(b[k], b[piv]); }
            const double inv = 1.0 / M[k * N + k]; M[k * N + k] = inv;
            for (int r = k + 1; r < N; r++) {
                const double f = M[r * N + k] * inv;
                for (int c = k + 1; c < N; c++) M[r * N + c] -= f * M[k * N + c];
                b[r] -= f * b[k];
            }
        }
        for (int k = N - 1; k >= 0; k--) { double s = b[k]; for (int c = k + 1; c < N; c++) s -= M[k * N + c] * b[c]; b[k] = s * M[k * N + k]; }
        return true;
    }
    template <int... I> static bool gaussDispatch(double *M, double *b, int n, std::integer_sequence<int, I...>) {
        bool ok = false; (void)((n == I + 1 ? (ok = gaussN<I + 1>(M, b), true) : false) || ...); return ok;
    }
    static bool gauss(double *M, double *b, int n) {
        return gaussDispatch(M, b, n, std::make_integer_sequence<int, kMaxP>{});
    }
    // dense LU with partial pivoting: X <- A^-1 X (A n x n, X n x m)
    static void luSolve(std::vector<double> &A, std::vector<double> &X, int n, int m) {
        for (int k = 0; k < n; k++) {
            int piv = k; double best = std::fabs(A[(size_t)k * n + k]);
            for (int r = k + 1; r < n; r++) if (std::fabs(A[(size_t)r * n + k]) > best) { best = std::fabs(A[(size_t)r * n + k]); piv = r; }
            if (piv != k) {
                for (int c = 0; c < n; c++) std::swap(A[(size_t)k * n + c], A[(size_t)piv * n + c]);
                for (int c = 0; c < m; c++) std::swap(X[(size_t)k * m + c], X[(size_t)piv * m + c]);
            }
            const double inv = 1.0 / A[(size_t)k * n + k];
            for (int r = k + 1; r < n; r++) {
                const double f = A[(size_t)r * n + k] * inv; if (f == 0) continue;
                for (int c = k + 1; c < n; c++) A[(size_t)r * n + c] -= f * A[(size_t)k * n + c];
                for (int c = 0; c < m; c++) X[(size_t)r * m + c] -= f * X[(size_t)k * m + c];
            }
        }
        for (int k = n - 1; k >= 0; k--) {
            const double inv = 1.0 / A[(size_t)k * n + k];
            for (int c = 0; c < m; c++) {
                double s = X[(size_t)k * m + c];
                for (int j = k + 1; j < n; j++) s -= A[(size_t)k * n + j] * X[(size_t)j * m + c];
                X[(size_t)k * m + c] = s * inv;
            }
        }
    }
};

}  // namespace dk
