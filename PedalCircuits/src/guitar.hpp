// THE GUITAR in front of a pedal: a pickup, its tone pot, its volume pot and the cable, as one closed-form filter.
// One owner for every Frost pedal and amp that cares how the guitar is loaded (the Fuzz Face, the wah, the Octavia,
// amp heads): #include this file, never copy it. Its knob table below is the ONE "Guitar volume" / "Guitar tone",
// so a chain shows the same names everywhere. Rules: FrostSuite/SUITE.md ("Circuits are guides").
//
// The network (Strat-style single coil; typical 60s figures, not one measured pickup):
//   emf -- coil (2.5 H in series with its 6 kohm winding) -- P;  100 pF across the pickup (P to ground);
//   tone: P -- tone pot (250k A, as a variable resistor) -- 47 nF -- ground;
//   volume: P -- 250k A pot -- J (the wiper) -- ground;  330 pF of cable at J;  the LOAD at J (what it plugs into):
//   a resistance, a resistance in series with a capacitance, or any second-order admittance (a Fuzz Face: its input
//   impedance, which moves with frequency, behind its 2.2 uF).
// That network is solved ONCE per knob change in closed form (nodal algebra on polynomials in s, exact), factored into
// second-order sections and turned digital with the bilinear transform. The audio path is up to four biquads; nothing is
// solved per sample. The circuit solver version of the same guitar lives only in the test tools, as the reference.
//
// Input: the pickup's voltage (emf). With the volume up into 1 Mohm the guitar passes the emf almost unchanged below
// its ~5 kHz resonance, so a DI recorded with the guitar's volume up is a fair stand-in for the emf.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad, the suite's one (SUITE.md rule 1)
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iterator>
#include <vector>

namespace guitar {

enum { kVolume = 0, kTone };   // only ever APPEND
inline constexpr frost::Param kParams[] = {
    {"Guitar volume", 0, 100, 100, frost::Unit::Percent},
    {"Guitar tone", 0, 100, 100, frost::Unit::Percent},
};

struct Parts { double L, Rcoil, Cp, volPot, tonePot, toneC, cable; };
inline constexpr Parts kStrat = {2.5, 6e3, 100e-12, 250e3, 250e3, 47e-9, 330e-12};

// fraction of an audio-taper (A) pot's track from lug 1 to the wiper; 10% at half rotation
inline double audioTaper(double r) {
    r = std::clamp(r, 0.0, 1.0); const double k = 2 * std::log(9.0);
    return (std::exp(k * r) - 1) / (std::exp(k) - 1);
}

// what the guitar plugs into: R in series with C (C = 0: R alone); or, when yd is not all zero, any admittance
// (yn0 + yn1 s + yn2 s^2) / (yd0 + yd1 s + yd2 s^2) -- a pedal whose input impedance moves with frequency
struct Load {
    double R = 1e6, C = 0;
    std::array<double, 3> yn{}, yd{};
    bool operator==(const Load &o) const { return R == o.R && C == o.C && yn == o.yn && yd == o.yd; }
};

using Poly = std::vector<double>;                      // coefficients, ascending powers of s
inline Poly padd(const Poly &a, const Poly &b) { Poly r(std::max(a.size(), b.size()), 0.0); for (size_t i = 0; i < a.size(); i++) r[i] += a[i]; for (size_t i = 0; i < b.size(); i++) r[i] += b[i]; return r; }
inline Poly pmul(const Poly &a, const Poly &b) { Poly r(a.size() + b.size() - 1, 0.0); for (size_t i = 0; i < a.size(); i++) for (size_t j = 0; j < b.size(); j++) r[i + j] += a[i] * b[j]; return r; }
inline Poly pscale(const Poly &a, double k) { Poly r = a; for (auto &v : r) v *= k; return r; }
inline void ptrim(Poly &a) { while (a.size() > 1 && a.back() == 0.0) a.pop_back(); }   // exact zeros only

struct Analog { Poly num, den; };                      // emf -> J

// The exact transfer function, from the parts. vol01 / tone01 are knob rotations 0..1.
inline Analog transfer(const Parts &p, double vol01, double tone01, const Load &ld) {
    double f = std::clamp(audioTaper(vol01), 1e-4, 1 - 1e-4);
    double Ga = 1 / (p.volPot * (1 - f)), Gb = 1 / (p.volPot * f);
    double Rt = std::max(p.tonePot * audioTaper(tone01), 10.0);
    Poly Nl, Dl;                                       // load admittance Nl / Dl
    if (ld.yd != std::array<double, 3>{}) { Nl.assign(ld.yn.begin(), ld.yn.end()); Dl.assign(ld.yd.begin(), ld.yd.end()); ptrim(Nl); ptrim(Dl); }
    else if (ld.C > 0) { Nl = {0, ld.C}; Dl = {1, ld.R * ld.C}; } else { Nl = {1}; Dl = {ld.R}; }
    Poly Nj = padd(Nl, pmul(Poly{Gb, p.cable}, Dl)), Dj = Dl;            // everything at J
    Poly Nt = {0, p.toneC}, Dt = {1, Rt * p.toneC};                       // the tone branch
    Poly Nv = pscale(Nj, Ga), Dv = padd(pscale(Dj, Ga), Nj);              // the volume pot + J, seen from P
    Poly Np = padd(padd(pmul(pmul(Poly{0, p.Cp}, Dt), Dv), pmul(Nt, Dv)), pmul(Nv, Dt));   // shunt at P over Dt*Dv
    Poly Dp = pmul(Dt, Dv);
    Analog a;
    a.num = pscale(pmul(Dj, Dt), Ga);                                     // H = Ga Dj Dt / (Dp + Zcoil Np)
    a.den = padd(Dp, pmul(Poly{p.Rcoil, p.L}, Np));
    ptrim(a.num); ptrim(a.den);
    return a;
}
inline std::complex<double> response(const Analog &a, double hz) {
    std::complex<double> s(0, 2 * M_PI * hz), n = 0, d = 0, sp = 1;
    for (size_t i = 0; i < std::max(a.num.size(), a.den.size()); i++, sp *= s) {
        if (i < a.num.size()) n += a.num[i] * sp; if (i < a.den.size()) d += a.den[i] * sp; }
    return n / d;
}

// roots of a real polynomial (Durand-Kerner on a frequency-scaled copy, then a few Newton polishes)
inline std::vector<std::complex<double>> roots(const Poly &p0, double w0) {
    using C = std::complex<double>;
    Poly p = p0; ptrim(p); int n = (int)p.size() - 1; std::vector<C> r;
    if (n < 1) return r;
    Poly q(n + 1); for (int i = 0; i <= n; i++) q[i] = p[i] * std::pow(w0, i) / (p[n] * std::pow(w0, n));   // monic in s/w0
    r.resize(n); for (int i = 0; i < n; i++) r[i] = std::polar(1.3, 0.4 + 2 * M_PI * i / n);
    auto ev = [&](C x) { C v = 0; for (int i = n; i >= 0; i--) v = v * x + q[i]; return v; };
    for (int it = 0; it < 2000; it++) {
        double m = 0;
        for (int i = 0; i < n; i++) { C d = 1; for (int j = 0; j < n; j++) if (j != i) d *= r[i] - r[j];
            C dx = ev(r[i]) / d; r[i] -= dx; m = std::max(m, std::abs(dx) / (1 + std::abs(r[i]))); }
        if (m < 1e-15) break;
    }
    for (auto &x : r) { if (std::fabs(x.imag()) < 1e-9 * (1 + std::abs(x))) x = x.real(); x *= w0; }
    return r;
}

using Biquad = frost::Biquad;   // the suite's one biquad; its old own copy: attic/guitar-own-biquad-2026-11-22.hpp

// The digital guitar: emf in, the voltage at the jack (loaded) out. Coefficients change only in set()/setLoad().
class Pickup {
public:
    static constexpr int kMaxSections = 4;
    void prepare(double sampleRate) { fs = sampleRate; design(); reset(); }
    void reset() { for (auto &b : sec) b.reset(); }
    void set(double vol01, double tone01) { if (vol01 == vol && tone01 == tone) return; vol = vol01; tone = tone01; design(); }
    void setLoad(const Load &l) { if (l == load) return; load = l; design(); }
    void setParts(const Parts &p) { parts = p; design(); }
    double process(double x) { for (int i = 0; i < n; i++) x = sec[i].run(x); return x; }
    Analog analog() const { return transfer(parts, vol, tone, load); }
    double volume() const { return vol; }
    double toneKnob() const { return tone; }
private:
    void design() {
        using C = std::complex<double>;
        Analog a = transfer(parts, vol, tone, load);
        double w0 = 2 * M_PI * 1000;
        auto zs = roots(a.num, w0), ps = roots(a.den, w0);
        double k = a.num.back() / a.den.back();
        // second-order factors: conjugate pairs first, then real roots two at a time
        auto factors = [](std::vector<C> rs) {
            std::vector<std::array<double, 3>> f;                   // (c2, c1, c0) of each factor
            std::vector<C> re, cx; for (auto &r : rs) (r.imag() != 0 ? cx : re).push_back(r);
            for (auto &r : cx) if (r.imag() > 0) f.push_back({1, -2 * r.real(), std::norm(r)});
            for (size_t i = 0; i < re.size(); i += 2) {
                if (i + 1 < re.size()) f.push_back({1, -(re[i].real() + re[i + 1].real()), re[i].real() * re[i + 1].real()});
                else f.push_back({0, 1, -re[i].real()});
            }
            return f;
        };
        auto fz = factors(zs), fp = factors(ps);
        n = (int)std::max(fz.size(), fp.size()); n = std::min(n, kMaxSections);
        for (int i = 0; i < n; i++) {
            std::array<double, 3> z = i < (int)fz.size() ? fz[i] : std::array<double, 3>{0, 0, 1};
            std::array<double, 3> p = i < (int)fp.size() ? fp[i] : std::array<double, 3>{0, 0, 1};
            // bilinear; a resonant pair (complex roots, below fs / 4) is pre-warped so it keeps its exact frequency --
            // the pickup's peak sits near 5 kHz, where plain bilinear at 88 kHz would pull it down by 1%
            auto cOf = [&](const std::array<double, 3> &q) {
                if (q[0] != 0 && q[1] * q[1] < 4 * q[0] * q[2]) { double w = std::sqrt(q[2] / q[0]); if (w < 0.5 * M_PI * fs) return w / std::tan(w / (2 * fs)); }
                return 2 * fs;
            };
            double g = i == 0 ? k : 1.0;
            sec[i].analogHiFirst(g * z[0], g * z[1], g * z[2], cOf(z), p[0], p[1], p[2], cOf(p));
        }
    }
    Parts parts = kStrat; Load load; double vol = 1, tone = 1, fs = 48000;
    Biquad sec[kMaxSections]; int n = 0;
};

}  // namespace guitar
