// THE OCTAVER AS IT WAS ON 2026-11-18 (src/octaver.hpp before the 2026-11-22 light rebuild), kept OFFLINE as the
// reference that tools/octtest.cpp light grades the rebuilt one against. Test code only, never a plugin's audio path.
// The only change: namespace octref (so both can be built into one test).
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
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace octref {

struct Octaver {
    struct C { double r = 0, i = 0; };
    static C mul(C a, C b) { return {a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r}; }
    static C mulc(C a, C b) { return {a.r * b.r + a.i * b.i, a.i * b.r - a.r * b.i}; }   // a * conj(b)
    static double abs2(C a) { return a.r * a.r + a.i * a.i; }

    struct Band {
        double f = 0, a = 0, rr = 0, pA = 1; C c, rc;          // centre (Hz), input gain 1-r, pole radius, pitch smoothing, e^jw, r*e^jw
        C z1, z2, zp, ps;                                      // the two poles' states, last output, smoothed turn per sample
        C h{1, 0}, q{1, 0};                                    // the half-angle and quarter-angle arrows (unit)
        double env = 0, m = 0, inv = 1; C e{1, 0};             // smoothed loudness, this sample's loudness, 1/|H|, arrow
        bool up1 = true, up2 = true; int owner = 0;            // octave-up allowed (below the top); loudest neighbour
    };
    std::vector<Band> b;
    double fs = 44100, envA = 0, gate2 = 0;
    int tick = 0, fund = -1, cand = -1, candN = 0;
    bool mono = false;
    double perOct = kPerOct, width = kWidth, pitchCycles = 2;  // band spacing and width, pitch smoothing (in cycles: 2 cut the throb 20 dB; 4+ slows +1)
    double lo = kLo, hi = kHi;                                 // lowest/highest band; the bass pedal (src/bassmaker.hpp) uses a narrower range
    // tuning (see the header): bands per octave, band half-width as a fraction of its centre, lowest/highest band
    static constexpr double kPerOct = 12, kWidth = 0.037, kLo = 50, kHi = 9000;
    static constexpr double kGateV = 2e-4;                     // a band quieter than this (volts) fades out of the voices
    static constexpr int kEvery = 16;                          // samples between loudest-neighbour / MONO note updates

    void prepare(double rate) {
        fs = rate; b.clear();
        for (double f = lo; f <= hi; f *= std::pow(2.0, 1.0 / perOct)) {
            Band x; x.f = f;
            double w = 2 * M_PI * f / fs, half = width * w;  // a complex one-pole's -3 dB half-width ~ 1-r
            x.rr = std::exp(-half); x.a = 1 - x.rr;
            x.c = {std::cos(w), std::sin(w)}; x.rc = {x.rr * x.c.r, x.rr * x.c.i};
            x.up1 = 2 * f * 1.15 < 0.45 * fs; x.up2 = 4 * f * 1.15 < 0.45 * fs;
            x.pA = 1 - std::exp(-1.0 / (pitchCycles * fs / f + 1));   // smooth the pitch reading over a few of this band's cycles
            b.push_back(x);
        }
        for (size_t k = 0; k < b.size(); k++) b[k].owner = (int)k;
        envA = 1 - std::exp(-1.0 / (0.003 * fs)); gate2 = kGateV * kGateV;

        clear();
    }
    void clear() {
        for (auto &x : b) { x.z1 = x.z2 = x.zp = C{}; x.ps = x.c; x.h = x.q = C{1, 0}; x.env = x.m = 0; x.e = C{1, 0}; }
        fund = cand = -1; candN = 0; tick = 0;
    }

    // one sample: v in (volts), the four octave voices out (each ~ the input's loudness), sub2, sub1, up1, up2
    void process(double v, double *sub2, double *sub1, double *up1, double *up2) {
        const int n = (int)b.size();
        for (int k = 0; k < n; k++) {
            Band &x = b[k];
            C z1 = mul(x.rc, x.z1); z1.r += x.a * v; x.z1 = z1;
            C z2 = mul(x.rc, x.z2); z2.r += x.a * z1.r; z2.i += x.a * z1.i; x.z2 = z2;
            // how fast the arrow turns = the note's frequency: p = e^{j w_note}
            C p = mulc(z2, x.zp); x.zp = z2;
            // smoothed: a louder neighbouring harmonic leaking into this narrow band jiggles the reading at the beat
            // rate, and the filter correction below magnifies that into a throb at the guitar's own pitch (2026-11-18,
            // measured on his take: MONO +1 carried the note itself 13 dB under the octave)
            x.ps.r += x.pA * (p.r - x.ps.r); x.ps.i += x.pA * (p.i - x.ps.i); p = x.ps;
            double pm = std::sqrt(abs2(p));
            if (pm > 1e-30) { p.r /= pm; p.i /= pm; } else p = x.c;
            // this band's filter turned the note by arg H = -2 arg(1 - r e^{j(wc - w)}); take it back out
            C d = mulc(x.rc, p); d.r = 1 - d.r; d.i = -d.i;
            C d2 = mul(d, d); double dm = abs2(d);
            C zc = mul(z2, d2); zc.r /= dm; zc.i /= dm;
            double m = std::sqrt(abs2(zc));
            x.m = m; x.env += envA * (m - x.env); x.inv = dm / (x.a * x.a);   // 1/|H| = |d|^2 / a^2
            if (m > 1e-30) x.e = {zc.r / m, zc.i / m};
            // halve the angle: the two square roots are +-(1+e)/|1+e|; keep the one nearest the last (smooth)
            C h{1 + x.e.r, x.e.i}; double hm = std::sqrt(abs2(h));
            if (hm > 1e-12) { h.r /= hm; h.i /= hm; } else h = {0, 1};
            if (h.r * x.h.r + h.i * x.h.i < 0) { h.r = -h.r; h.i = -h.i; }
            x.h = h;
            C q{1 + h.r, h.i}; double qm = std::sqrt(abs2(q));
            if (qm > 1e-12) { q.r /= qm; q.i /= qm; } else q = {0, 1};
            if (q.r * x.q.r + q.i * x.q.i < 0) { q.r = -q.r; q.i = -q.i; }
            x.q = q;
        }
        if (++tick >= kEvery) { tick = 0; owners(); }
        double s2 = 0, s1 = 0, u1 = 0, u2 = 0;
        int k0 = 0, k1 = n - 1;
        if (mono) { if (fund < 0) { *sub2 = *sub1 = *up1 = *up2 = 0; return; } k0 = k1 = fund; }
        for (int k = k0; k <= k1; k++) {
            Band &x = b[k];
            double e2 = x.env * x.env, g = x.m * e2 / (e2 + gate2);
            if (g <= 0) continue;
            if (mono) g *= 2 * x.inv;                          // MONO: one band, its filter's loss taken out exactly
            int o = mono ? fund : x.owner;
            if (o != k) {                                      // line the half/quarter arrows up with the loudest band
                const Band &y = b[o];
                bool flip = x.h.r * y.h.r + x.h.i * y.h.i < 0;
                if (flip) { x.h.r = -x.h.r; x.h.i = -x.h.i; x.q = {-x.q.i, x.q.r}; }   // h -> -h means q -> j q
                if (x.q.r * y.q.r + x.q.i * y.q.i < 0) { x.q.r = -x.q.r; x.q.i = -x.q.i; }
            }
            s1 += g * x.h.r; s2 += g * x.q.r;
            C e2c = mul(x.e, x.e);
            if (x.up1) u1 += g * e2c.r;
            if (x.up2) u2 += g * (e2c.r * e2c.r - e2c.i * e2c.i);
        }
        const double *nv = mono ? kOne : kNorm;
        *sub2 = nv[0] * s2; *sub1 = nv[1] * s1; *up1 = nv[2] * u1; *up2 = nv[3] * u2;
    }

    // every kEvery samples: each band's loudest neighbour (walk uphill), and in MONO the note to follow
    void owners() {
        const int n = (int)b.size();
        double mx = 0; for (auto &x : b) mx = std::max(mx, x.env);
        for (int k = 0; k < n; k++) {
            int j = k;
            for (;;) {
                int nb = j;
                if (j > 0 && b[j - 1].env > b[nb].env) nb = j - 1;
                if (j + 1 < n && b[j + 1].env > b[nb].env) nb = j + 1;
                if (nb == j) break;
                j = nb;
            }
            b[k].owner = j;
        }
        if (!mono) return;
        // the lowest band that is a local peak and at least a quarter of the loudest
        int c = -1;
        if (mx > kGateV)
            for (int k = 0; k < n; k++) if (b[k].owner == k && b[k].env > 0.25 * mx) { c = k; break; }
        // a low string's fundamental is often weaker than its second harmonic: a quieter peak exactly an octave
        // below (one band either way) is the note itself
        if (c >= 0) {
            int oct = (int)std::lround(perOct);
            for (int j = std::max(0, c - oct - 1); j <= c - oct + 1 && j < n; j++)
                if (j >= 0 && b[j].owner == j && b[j].env > 0.05 * mx) { c = j; break; }
        }
        if (c < 0) { if (fund >= 0 && b[fund].env < 0.05 * mx) fund = -1; cand = -1; candN = 0; return; }
        if (fund < 0 || std::abs(c - fund) <= 1) { fund = c; cand = -1; candN = 0; return; }   // a bend or a first note
        if (c == cand) { if (++candN >= 3) { fund = c; cand = -1; candN = 0; } }              // a new note, held 3 looks
        else { cand = c; candN = 1; }
    }

    // POLY: 2 / (the sum over the bands of |H_k(f)| for a tone at f, averaged over 70-1200 Hz), per voice -2 -1 +1 +2,
    // measured by tools/polytest.cpp sines (MONO needs none: its one band is divided by its own |H|)
    static constexpr double kNorm[4] = {2 / 2.0746, 2 / 2.0756, 2 / 2.0668, 2 / 2.0078}, kOne[4] = {1, 1, 1, 1};
};

} // namespace octref
