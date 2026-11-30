// FrostAmps' one set of tube curves (namespace tubes; owner: the Plexi session, 2026-11-22, on the FrostSuite session's
// word). Every Frost amp #includes THIS file for its tubes and writes none of its own; to add a tube type, ask the
// owner. The interface below stays stable: new tubes are added, existing names never change.
//
// These are for building tables, fitting filters and offline reference solves -- never called per sample in a plugin
// (his ruling 2026-11-22, FrostSuite/SUITE.md "Circuits are guides, not the engine").
//
// Offline API (volts in, amps out; k = cathode):
//   tubes::plateCurrent(k12AX7, vpk, vgk)            Dempwolf triode         (12AX7)
//   tubes::plateCurrent(k5751,  vpk, vgk)            Koren triode            (5751, 7025, 12AT7)
//   tubes::gridCurrent(k12AX7, vgk)                  triode grid conduction  (Dempwolf; Koren: gk*Vgk^gx, 0 if not given)
//   tubes::plateCurrent(kEL34, vpk, vg2k, vg1k)      Koren pentode           (EL34, 6L6GC, 6V6GT)
//   tubes::screenCurrent(kEL34, vpk, vg2k, vg1k)
//   k5751.ccg / .cgp / .ccp                          interelectrode capacitances, farads
// Port form with the Jacobian, for a Newton solver (dk.hpp, FrostAmps' one solver, uses it):
//   tubes::triode(TriodeParams, n, v, i, J), tubes::pentode(PentodeParams, n, v, i, J)
// Room for more: a PentodeParams or a KorenTriode each (12AY7, 5881, KT88 ...) -- add with a source cited.
#pragma once
#include <algorithm>
#include <cmath>

namespace tubes {

inline double softplus(double x) { return x > 30 ? x : (x < -30 ? std::exp(x) : std::log1p(std::exp(x))); }
inline double sigmoid(double x) { return x > 30 ? 1.0 : (x < -30 ? std::exp(x) : 1.0 / (1.0 + std::exp(-x))); }

// ---- triode: Dempwolf's smooth form (Dempwolf & Zolzer, "A physically-motivated triode model for circuit
// simulations", DAFx-11), cathode current Ik = G * (softplus(C*(Vpk/mu + Vgk + Vc))/C)^gamma, grid current
// Ig = Gg * (softplus(Cg*Vgk)/Cg)^xi + Ig0, plate current Ip = Ik - Ig.
// The plate-current numbers are fitted HERE to the 12AX7 datasheet's two published operating points (RCA/GE:
// Vp 250 V, Vg -2 V: 1.2 mA, gm 1.6 mA/V, rp 62.5k; Vp 100 V, Vg -1 V: 0.5 mA, gm 1.25 mA/V, rp 80k), which need the
// contact-potential offset Vc (a pure 3/2-power law with mu 100 puts 0 mA at the second point). The grid numbers are
// Dempwolf's measured 12AX7 values. tools/plexitest.cpp checks all six datasheet numbers.
struct TriodeParams { double G, C, mu, gamma, Vc, Gg, Cg, xi, Ig0; };
inline constexpr TriodeParams k12AX7 = {1.085e-3, 6.0, 100.0, 1.4, 0.575, 6.177e-4, 9.901, 1.314, 8.025e-8};

// softplus and its derivative (the sigmoid) from one exp
inline void softplus2(double x, double &sp, double &sg) {
    if (x > 30) { sp = x; sg = 1; return; }
    double e = std::exp(x); sp = x < -30 ? e : std::log1p(e); sg = e / (1 + e);
}
// a grid's conduction (x = Cg*Vgk): under Cg*Vgk = -20 it is below 1e-15 A and is skipped (most of the time, the grid
// sits negative)
inline void gridCurrent(double Gg, double Cg, double xi, double x, double &I, double &dI) {
    if (x < -20) { I = 0; dI = 0; return; }
    double sp, sg; softplus2(x, sp, sg);
    double Eg = sp / Cg; I = Gg * std::pow(Eg, xi); dI = xi * I / std::max(Eg, 1e-300) * sg;
}

// ports: v[0] = Vgk, v[1] = Vpk ; currents i[0] = grid->cathode, i[1] = plate->cathode ; J row-major 2x2 di/dv
inline void triode(const TriodeParams &t, double n, const double *v, double *i, double *J) {
    double a = t.C * (v[1] / t.mu + v[0] + t.Vc), sp, s; softplus2(a, sp, s);
    double E = sp / t.C;
    double Ik = t.G * std::pow(E, t.gamma), dIk = E > 1e-200 ? t.gamma * Ik / E : 0.0;   // = G*gamma*E^(gamma-1)
    double Igp, dIg; gridCurrent(t.Gg, t.Cg, t.xi, t.Cg * v[0], Igp, dIg);
    double Ig = Igp + t.Ig0;
    i[0] = n * Ig; i[1] = n * (Ik - Ig);
    J[0] = n * dIg; J[1] = 0;
    J[2] = n * (dIk * s - dIg); J[3] = n * dIk * s / t.mu;
}

// ---- pentode: Koren ("Improved vacuum tube models for SPICE simulations", 1996/2003) plate current
// Ip = 2*E1^ex/kg1 * atan(Vpk/kvb), E1 = Vg2k/kp * ln(1 + exp(kp*(1/mu + Vg1k/Vg2k))); screen current = Koren's
// (Vg1k + Vg2k/mu)^ex/kg2 PLUS the share of the space current the plate does not take at low plate voltage
// (2*E1^ex/kg1 * (pi/2 - atan(Vpk/kvb))): Koren's own atan already says how much the plate takes, the rest lands on the
// screen, which is what makes a real pentode's screen current jump when the plate swings low. EL34 numbers are
// Koren's published set except kg1, refitted from 650 to 737 so the plate current meets the Philips point below (Koren's
// 650 gives 113 mA there). Grid-1 conduction uses the triode's Dempwolf form with a power-tube Gg (assumed: no
// published EL34 grid-current curve was found). Checked in plexitest against the Philips EL34 datasheet class-A point
// (Va = Vg2 = 250 V, Vg1 = -12.2 V: Ia 100 mA, Ig2 14.9 mA).
struct PentodeParams { double mu, ex, kg1, kg2, kp, kvb, Gg, Cg, xi; };
inline constexpr PentodeParams kEL34 = {11.0, 1.35, 737.0, 4200.0, 60.0, 24.0, 1.5e-3, 9.901, 1.314};

// ports: v[0] = Vg1k, v[1] = Vg2k, v[2] = Vpk ; currents g1->k, g2->k, p->k ; J row-major 3x3
inline void pentode(const PentodeParams &p, double n, const double *v, double *i, double *J) {
    const double hp = 1.5707963267948966;
    double vg1 = v[0], vg2 = std::max(v[1], 1.0), dg2 = v[1] > 1.0 ? 1.0 : 0.0;
    double z = p.kp * (1.0 / p.mu + vg1 / vg2), spz, sz; softplus2(z, spz, sz);
    double E1 = vg2 / p.kp * spz;
    double dE1g1 = sz, dE1g2 = (spz / p.kp - sz * vg1 / vg2) * dg2;
    double A = 2 * std::pow(E1, p.ex) / p.kg1, dA = p.ex * A / std::max(E1, 1e-300);
    double vp = v[2], at = std::atan(vp / p.kvb), dat = (1 / p.kvb) / (1 + (vp / p.kvb) * (vp / p.kvb));   // Koren unclamped: smooth through 0
    double Ip = A * at, Idv = A * (hp - at);
    double q = vg1 + v[1] / p.mu, sq, sgq; softplus2(q, sq, sgq);
    double Isk = std::pow(sq, p.ex) / p.kg2, dIsk = p.ex * Isk / std::max(sq, 1e-300) * sgq;
    double Ig1, dIg1; gridCurrent(p.Gg, p.Cg, p.xi, p.Cg * vg1, Ig1, dIg1);
    i[0] = n * Ig1; i[1] = n * (Isk + Idv); i[2] = n * Ip;
    J[0] = n * dIg1; J[1] = 0; J[2] = 0;
    J[3] = n * (dIsk + dA * dE1g1 * (hp - at)); J[4] = n * (dIsk / p.mu + dA * dE1g2 * (hp - at)); J[5] = n * (-A * dat);
    J[6] = n * dA * dE1g1 * at; J[7] = n * dA * dE1g2 * at; J[8] = n * A * dat;
}

// 6L6GC: Koren's PENTODE1 set as carried by the Dumble #002 drawing's Koren_Tubes.INC (Colgan / The Amp Garage).
// Grid-1 conduction numbers are the EL34's (assumed). plexitest checks the GE class-A1 point (Va = Vg2 = 250 V,
// Vg1 -14 V: 72 mA; reads 72.2); its screen current reads 11 mA against GE's 5 (Koren's screen form).
inline constexpr PentodeParams k6L6GC = {9.88, 1.442, 1686.6, 4500.0, 30.98, 19.4, 1.5e-3, 9.901, 1.314};

// 6V6GT: Koren published none. FITTED by the Blackface AB763 session to the RCA 6V6GT sheet: mu(g1-g2) 9.8; class A1
// Vp 250 / Vg2 250 / Vg1 -12.5 V: Ip 45 mA, Ig2 4.5 mA; Vp 315 / Vg2 225 / Vg1 -13 V: Ip 34 mA (kp from the ratio of the two plate
// currents, kg1 from the first). kg2 refitted 7090 -> 10360 by the Plexi session for THIS file's screen (which adds the plate's
// unused share, 1.42 mA at that point) so Ig2 reads 4.5 mA. Grid-1 conduction: the EL34's numbers (assumed). plexitest checks both points.
inline constexpr PentodeParams k6V6GT = {9.8, 1.35, 2630.0, 10360.0, 27.0, 12.0, 1.5e-3, 9.901, 1.314};

// ---- triode, Koren form (the same 1996/2003 paper): E1 = Vpk/kp * ln(1 + exp(kp*(1/mu + (Vgk+vct)/sqrt(kvb + Vpk^2)))),
// Ip = 2*E1^ex/kg1 for E1 > 0. No grid current in Koren's triode. Capacitances in farads.
// Grid conduction (optional, appended 2026-11-22): Ig = gk * Vgk^gx for Vgk > 0; gk = 0 means none (as in Koren).
// Capacitances 0 mean not given.
struct KorenTriode { double mu, ex, kg1, kp, kvb, vct, ccg, cgp, ccp, gk = 0, gx = 1.5; };
// both from the Dumble #002 drawing's Koren_Tubes.INC (Colgan / The Amp Garage), capacitances as listed there
inline constexpr KorenTriode k5751 = {84.75, 1.291, 1137.3, 415.4, 1515.2, 0.4, 2.3e-12, 2.4e-12, 0.9e-12};
inline constexpr KorenTriode k7025 = {102.5, 1.409, 1598.8, 813.82, 44.9, 0.5, 2.3e-12, 2.4e-12, 0.9e-12};
// 12AT7: mu, ex, kp, kvb from the circulated Koren-style table; kg1 refitted 460 -> 590 by the Blackface AB763 session so
// the RCA sheet point comes out (Vp 250 V, Vg -2 V: 10 mA; 460 gives 12.8). Grid conduction gk 1.2e-3, power 1.5: their
// ESTIMATE. Capacitances not supplied (0). plexitest checks the RCA point.
inline constexpr KorenTriode k12AT7 = {60.0, 1.35, 590.0, 300.0, 300.0, 0.0, 0.0, 0.0, 0.0, 1.2e-3, 1.5};

// ---- the offline API -------------------------------------------------------------------------------------------
inline double plateCurrent(const TriodeParams &t, double vpk, double vgk) {
    double v[2] = {vgk, vpk}, i[2], J[4]; triode(t, 1, v, i, J); return i[1];
}
inline double gridCurrent(const TriodeParams &t, double vgk) {
    double v[2] = {vgk, 0}, i[2], J[4]; triode(t, 1, v, i, J); return i[0];
}
inline double plateCurrent(const KorenTriode &t, double vpk, double vgk) {
    double z = t.kp * (1.0 / t.mu + (vgk + t.vct) / std::sqrt(t.kvb + vpk * vpk));
    double E1 = vpk / t.kp * softplus(z);
    return E1 > 0 ? 2 * std::pow(E1, t.ex) / t.kg1 : 0.0;
}
inline double gridCurrent(const KorenTriode &t, double vgk) { return vgk > 0 && t.gk > 0 ? t.gk * std::pow(vgk, t.gx) : 0.0; }
inline double plateCurrent(const PentodeParams &p, double vpk, double vg2k, double vg1k) {
    double v[3] = {vg1k, vg2k, vpk}, i[3], J[9]; pentode(p, 1, v, i, J); return i[2];
}
inline double screenCurrent(const PentodeParams &p, double vpk, double vg2k, double vg1k) {
    double v[3] = {vg1k, vg2k, vpk}, i[3], J[9]; pentode(p, 1, v, i, J); return i[1];
}

}  // namespace tubes
