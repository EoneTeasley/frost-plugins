// The octave section, rebuilt digital and POLYPHONIC, the way the real MXR Poly Blue Octave makes its octaves.
// 2026-11-18, his report on the analog-circuit version: "the octave part is just messed up really bad and does not
// work" (measured on his take: -1 on its note 33% of the time, -2 38%, +1 3%, +2 0%: a flip-flop divider and a
// rectifier only follow ONE clean note, never a chord). He picked "Digital poly + MONO switch". The fuzz and the
// Phase 90 stay circuit simulations; this file replaces only the octave voices.
//
// How it works (a filterbank octaver, the method of the polyphonic octave pedals):
//  - The guitar is split into ~90 narrow bands, a semitone apart, 50 Hz - 9 kHz. Each band is a complex
//    resonator (two complex one-poles in a row), so its output z is a rotating arrow whose angle is the phase of
//    whatever note or harmonic sits in that band and whose length is its loudness.
//  - Each band's own filter turns that angle a little (more the further the note is from the band's centre), and
//    neighbouring bands would turn it opposite ways and cancel once the angle is doubled. So each band measures the
//    note's frequency from how fast its arrow turns and takes its filter's turn back out: every band holding the same
//    note then points the same way.
//  - +1 doubles each band's angle, +2 quadruples it (bands where that would pass the top of the audio are left
//    out); -1 halves it and -2 quarters it. A halved angle has two answers (half a turn apart), so each band follows
//    its own arrow smoothly, and a band that is not the loudest in its neighbourhood lines its answer up with the
//    loudest one, so the bands of one note never cancel each other.
//  - Every note in a chord lands in its own bands, so each note gets its own octaves (polyphonic).
//  - MONO: only the lowest strong note's own band makes octaves (its filter's loss divided back out using the
//    measured frequency, so it is as loud as POLY), for single-note lines: the other strings stay out.
// Each voice at 100% is about as loud as the dry guitar at 100% (calibrated with sine tones, tools/octtest.cpp poly).
// The values here (band spacing, widths, gate, tracking times) are OUR design, measured, not copied from a pedal.
//
// 2026-11-22, the light rebuild: the same arithmetic, laid out one array per quantity (structure of arrays) with no
// branches in the per-band loop, so the compiler runs two bands at once (NEON doubles); divisions by the same number
// are one reciprocal. The per-band results are those of the 2026-11-18 code to rounding (tools/octtest.cpp light
// grades it against that code, kept in tools/octaver_ref.hpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <arm_neon.h>

namespace pedals {

struct Octaver {
    // the bands, one array per quantity: f centre (Hz), a input gain 1-r, rr pole radius, pA pitch smoothing,
    // c = e^jw, rc = r e^jw; z1 z2 the two poles, zp the last output, ps the smoothed turn per sample; h q the half- and
    // quarter-angle arrows; env smoothed loudness, m this sample's loudness, inv 1/|H|, e the arrow; up1/up2 1 where
    // that octave up stays under the top; own the loudest neighbour
    std::vector<double> f, a, rr, pA, cr, ci, rcr, rci, z1r, z1i, z2r, z2i, zpr, zpi, psr, psi, hre, him, qre, qim,
        env, m, inv, er, ei, up1, up2, ia2, gw;   // gw: each band's gate weight this sample
    std::vector<int> own;
    double fs = 44100, envA = 0, gate2 = 0;
    int tick = 0, fund = -1, cand = -1, candN = 0, nb = 0, nbp = 0;   // nbp: nb rounded up to even (a silent pad band)
    bool mono = false;
    double perOct = kPerOct, width = kWidth, pitchCycles = 2;  // band spacing and width, pitch smoothing (in cycles: 2 cut the throb 20 dB; 4+ slows +1)
    double lo = kLo, hi = kHi;                                 // lowest/highest band; the bass pedal (src/bassmaker.hpp) uses a narrower range
    static constexpr double kPerOct = 12, kWidth = 0.037, kLo = 50, kHi = 9000;
    static constexpr double kGateV = 2e-4;                     // a band quieter than this (volts) fades out of the voices
    static constexpr int kEvery = 16;                          // samples between loudest-neighbour / MONO note updates

    int n() const { return nb; }
    void prepare(double rate) {
        fs = rate;
        std::vector<double> fl;
        for (double x = lo; x <= hi; x *= std::pow(2.0, 1.0 / perOct)) fl.push_back(x);
        nb = (int)fl.size(); nbp = (nb + 1) / 2 * 2;
        for (auto *v : {&f, &a, &rr, &pA, &cr, &ci, &rcr, &rci, &z1r, &z1i, &z2r, &z2i, &zpr, &zpi, &psr, &psi, &hre, &him, &qre, &qim,
                        &env, &m, &inv, &er, &ei, &up1, &up2, &ia2, &gw}) v->assign(nbp, 0.0);
        if (nbp > nb) { cr[nb] = 1; ia2[nb] = 1; }                    // the pad: no input, never heard
        own.assign(nb, 0);
        for (int k = 0; k < nb; k++) {
            f[k] = fl[k];
            double w = 2 * M_PI * f[k] / fs, half = width * w;  // a complex one-pole's -3 dB half-width ~ 1-r
            rr[k] = std::exp(-half); a[k] = 1 - rr[k];
            cr[k] = std::cos(w); ci[k] = std::sin(w); rcr[k] = rr[k] * cr[k]; rci[k] = rr[k] * ci[k];
            up1[k] = 2 * f[k] * 1.15 < 0.45 * fs; up2[k] = 4 * f[k] * 1.15 < 0.45 * fs;
            pA[k] = 1 - std::exp(-1.0 / (pitchCycles * fs / f[k] + 1));   // smooth the pitch reading over a few of this band's cycles
            own[k] = k; ia2[k] = 1 / (a[k] * a[k]);
        }
        envA = 1 - std::exp(-1.0 / (0.003 * fs)); gate2 = kGateV * kGateV;
        clear();
    }
    void clear() {
        for (int k = 0; k < nbp; k++) {
            z1r[k] = z1i[k] = z2r[k] = z2i[k] = zpr[k] = zpi[k] = 0; psr[k] = cr[k]; psi[k] = ci[k];
            hre[k] = qre[k] = er[k] = 1; him[k] = qim[k] = ei[k] = 0; env[k] = m[k] = 0;
        }
        fund = cand = -1; candN = 0; tick = 0;
    }

    // one sample: v in (volts), the four octave voices out (each ~ the input's loudness), sub2, sub1, up1, up2
    void process(double v, double *sub2, double *sub1, double *u1o, double *u2o) {
        bands(v);
        if (++tick >= kEvery) { tick = 0; owners(); }
        if (mono) {                                            // MONO: one band, its filter's loss taken out exactly
            if (fund < 0) { *sub2 = *sub1 = *u1o = *u2o = 0; return; }
            const int k = fund; double e2 = env[k] * env[k], g = m[k] * e2 / (e2 + gate2) * 2 * inv[k];
            double e2r = er[k] * er[k] - ei[k] * ei[k], e2i = 2 * er[k] * ei[k];
            *sub2 = g * qre[k]; *sub1 = g * hre[k]; *u1o = up1[k] * g * e2r; *u2o = up2[k] * g * (e2r * e2r - e2i * e2i);
            return;
        }
        // POLY: each band's gate weight and the octaves up (two bands at a time), then the half/quarter arrows lined
        // up with each band's loudest neighbour (compares only), then the octaves down
        const float64x2_t G2 = vdupq_n_f64(gate2), two = vdupq_n_f64(2.0);
        float64x2_t U1 = vdupq_n_f64(0), U2 = U1, S1 = U1, S2 = U1;
        for (int k = 0; k < nbp; k += 2) {
            float64x2_t en = vld1q_f64(&env[k]), e2 = vmulq_f64(en, en);
            float64x2_t g = vmulq_f64(vmulq_f64(vld1q_f64(&m[k]), e2), rcp(vaddq_f64(e2, G2)));
            vst1q_f64(&gw[k], g);
            float64x2_t r = vld1q_f64(&er[k]), i = vld1q_f64(&ei[k]);
            float64x2_t e2r = vfmsq_f64(vmulq_f64(r, r), i, i), e2i = vmulq_f64(two, vmulq_f64(r, i));
            U1 = vfmaq_f64(U1, vmulq_f64(vld1q_f64(&up1[k]), g), e2r);
            U2 = vfmaq_f64(U2, vmulq_f64(vld1q_f64(&up2[k]), g), vfmsq_f64(vmulq_f64(e2r, e2r), e2i, e2i));
        }
        for (int k = 0; k < nb; k++) {
            const int o = own[k];
            if (o == k || !(gw[k] > 0)) continue;
            if (hre[k] * hre[o] + him[k] * him[o] < 0) { hre[k] = -hre[k]; him[k] = -him[k]; double t = qre[k]; qre[k] = -qim[k]; qim[k] = t; }   // h -> -h means q -> j q
            if (qre[k] * qre[o] + qim[k] * qim[o] < 0) { qre[k] = -qre[k]; qim[k] = -qim[k]; }
        }
        for (int k = 0; k < nbp; k += 2) {
            float64x2_t g = vld1q_f64(&gw[k]);
            S1 = vfmaq_f64(S1, g, vld1q_f64(&hre[k])); S2 = vfmaq_f64(S2, g, vld1q_f64(&qre[k]));
        }
        *sub2 = kNorm[0] * vaddvq_f64(S2); *sub1 = kNorm[1] * vaddvq_f64(S1); *u1o = kNorm[2] * vaddvq_f64(U1); *u2o = kNorm[3] * vaddvq_f64(U2);
    }

    // every band, one sample, two bands at a time (NEON doubles). The algebra is the 2026-11-18 code's, rearranged so
    // each normalisation is ONE reciprocal square root: |zc| = |z2| (zc = z2 d^2 / |d|^2), e = unit(z2) unit(d)^2,
    // |1 + e|^2 = 2 + 2 Re e for a unit e. The reciprocal square roots and the one division are the hardware estimate
    // the hardware's own (on these Macs its vector square root and division beat estimate-and-refine).
    static inline float64x2_t rsq(float64x2_t x) {
        float64x2_t y = vrsqrteq_f64(x);
        y = vmulq_f64(y, vrsqrtsq_f64(vmulq_f64(x, y), y)); y = vmulq_f64(y, vrsqrtsq_f64(vmulq_f64(x, y), y));
        y = vmulq_f64(y, vrsqrtsq_f64(vmulq_f64(x, y), y)); return y;
    }
    static inline float64x2_t rcp(float64x2_t x) {
        float64x2_t y = vrecpeq_f64(x);
        y = vmulq_f64(y, vrecpsq_f64(x, y)); y = vmulq_f64(y, vrecpsq_f64(x, y)); y = vmulq_f64(y, vrecpsq_f64(x, y)); return y;
    }
    void bands(double v) {
        double *__restrict Z1r = z1r.data(), *__restrict Z1i = z1i.data(), *__restrict Z2r = z2r.data(), *__restrict Z2i = z2i.data();
        double *__restrict ZPr = zpr.data(), *__restrict ZPi = zpi.data(), *__restrict PSr = psr.data(), *__restrict PSi = psi.data();
        double *__restrict Hr = hre.data(), *__restrict Hi = him.data(), *__restrict Qr = qre.data(), *__restrict Qi = qim.data();
        double *__restrict Env = env.data(), *__restrict M = m.data(), *__restrict Inv = inv.data(), *__restrict Er = er.data(), *__restrict Ei = ei.data();
        const double *__restrict A = a.data(), *__restrict RCr = rcr.data(), *__restrict RCi = rci.data(), *__restrict Cr = cr.data(), *__restrict Ci = ci.data();
        const double *__restrict PA = pA.data(), *__restrict IA2 = ia2.data();
        const double eA = envA;
#pragma clang loop vectorize(enable) vectorize_width(2) interleave_count(2)
        for (int k = 0; k < nbp; k++) {
            const double rcr_ = RCr[k], rci_ = RCi[k], a_ = A[k];
            const double z1r_ = rcr_ * Z1r[k] - rci_ * Z1i[k] + a_ * v, z1i_ = rcr_ * Z1i[k] + rci_ * Z1r[k];
            const double z2r_ = rcr_ * Z2r[k] - rci_ * Z2i[k] + a_ * z1r_, z2i_ = rcr_ * Z2i[k] + rci_ * Z2r[k] + a_ * z1i_;
            Z1r[k] = z1r_; Z1i[k] = z1i_; Z2r[k] = z2r_; Z2i[k] = z2i_;
            // how fast the arrow turns: p = z2 conj(zp), smoothed
            const double pr0 = z2r_ * ZPr[k] + z2i_ * ZPi[k], pi0 = z2i_ * ZPr[k] - z2r_ * ZPi[k];
            ZPr[k] = z2r_; ZPi[k] = z2i_;
            const double sr = PSr[k] + PA[k] * (pr0 - PSr[k]), si = PSi[k] + PA[k] * (pi0 - PSi[k]);
            PSr[k] = sr; PSi[k] = si;
            const double s2 = sr * sr + si * si; const bool pok = s2 > 1e-60; const double ip = 1 / std::sqrt(pok ? s2 : 1.0);
            const double pr = pok ? sr * ip : Cr[k], pi = pok ? si * ip : Ci[k];
            // the band's filter's turn taken back out: d = 1 - rc conj(p); unit(d)^2 = d^2 / |d|^2
            const double dr = 1 - (rcr_ * pr + rci_ * pi), di = rcr_ * pi - rci_ * pr;
            const double dm = dr * dr + di * di, idm = 1 / dm;
            const double ur = (dr * dr - di * di) * idm, ui = 2 * dr * di * idm;
            const double zm2 = z2r_ * z2r_ + z2i_ * z2i_; const bool mok = zm2 > 1e-60; const double iz = 1 / std::sqrt(mok ? zm2 : 1.0);
            const double mm = mok ? zm2 * iz : 0.0;
            M[k] = mm; Env[k] += eA * (mm - Env[k]); Inv[k] = dm * IA2[k];   // 1/|H| = |d|^2 / a^2
            const double er_ = mok ? (z2r_ * ur - z2i_ * ui) * iz : Er[k], ei_ = mok ? (z2r_ * ui + z2i_ * ur) * iz : Ei[k];
            Er[k] = er_; Ei[k] = ei_;
            // halve the angle: +-(1+e)/|1+e|, the one nearest the last
            const double h1 = 1 + er_, hh = h1 * h1 + ei_ * ei_; const bool hok = hh > 1e-24; const double ih = 1 / std::sqrt(hok ? hh : 1.0);
            double h0r = hok ? h1 * ih : 0.0, h0i = hok ? ei_ * ih : 1.0;
            const double sh = h0r * Hr[k] + h0i * Hi[k] < 0 ? -1.0 : 1.0; h0r *= sh; h0i *= sh;
            Hr[k] = h0r; Hi[k] = h0i;
            const double q1 = 1 + h0r, qq = q1 * q1 + h0i * h0i; const bool qok = qq > 1e-24; const double iq = 1 / std::sqrt(qok ? qq : 1.0);
            const double q0r = qok ? q1 * iq : 0.0, q0i = qok ? h0i * iq : 1.0;
            const double sq = q0r * Qr[k] + q0i * Qi[k] < 0 ? -1.0 : 1.0;
            Qr[k] = q0r * sq; Qi[k] = q0i * sq;
        }
    }

    // every kEvery samples: each band's loudest neighbour (walk uphill), and in MONO the note to follow
    void owners() {
        const int n = nb;
        double mx = 0; for (int k = 0; k < n; k++) mx = std::max(mx, env[k]);
        for (int k = 0; k < n; k++) {
            int j = k;
            for (;;) {
                int b = j;
                if (j > 0 && env[j - 1] > env[b]) b = j - 1;
                if (j + 1 < n && env[j + 1] > env[b]) b = j + 1;
                if (b == j) break;
                j = b;
            }
            own[k] = j;
        }
        if (!mono) return;
        // the lowest band that is a local peak and at least a quarter of the loudest
        int c = -1;
        if (mx > kGateV)
            for (int k = 0; k < n; k++) if (own[k] == k && env[k] > 0.25 * mx) { c = k; break; }
        // a low string's fundamental is often weaker than its second harmonic: a quieter peak exactly an octave
        // below (one band either way) is the note itself
        if (c >= 0) {
            int oct = (int)std::lround(perOct);
            for (int j = std::max(0, c - oct - 1); j <= c - oct + 1 && j < n; j++)
                if (j >= 0 && own[j] == j && env[j] > 0.05 * mx) { c = j; break; }
        }
        if (c < 0) { if (fund >= 0 && env[fund] < 0.05 * mx) fund = -1; cand = -1; candN = 0; return; }
        if (fund < 0 || std::abs(c - fund) <= 1) { fund = c; cand = -1; candN = 0; return; }   // a bend or a first note
        if (c == cand) { if (++candN >= 3) { fund = c; cand = -1; candN = 0; } }              // a new note, held 3 looks
        else { cand = c; candN = 1; }
    }

    // POLY: 2 / (the sum over the bands of |H_k(f)| for a tone at f, averaged over 70-1200 Hz), per voice -2 -1 +1 +2,
    // measured by tools/polytest.cpp sines (MONO needs none: its one band is divided by its own |H|)
    static constexpr double kNorm[4] = {2 / 2.0746, 2 / 2.0756, 2 / 2.0668, 2 / 2.0078}, kOne[4] = {1, 1, 1, 1};
};

} // namespace pedals
