// biquad_parity: is each round-2 addition to kit/biquad.hpp (2026-11-22) the SAME arithmetic as the old copy it was
// made for? Every case runs the old copy itself (its plugin header, included by path, never pasted) and the kit side by
// side: the same input, the same settings, the coefficients moved the way the old code moves them, at 44.1 / 48 / 96
// kHz. A case is "ok" only when every coefficient and every output sample is bit-identical (memcmp, not a tolerance).
// "info" lines measure known differences that are NOT claimed identical. Silent: numbers only, nothing is played.
//
//   1  allpass + floor/ceiling (double)   FrostCompressor/src/frostcomp.hpp  Biquad lp/hp/ap, Splitter, the sidechain cut
//   2  BiquadF + ceiling (float)          FrostDistortion/src/frost_distortion.hpp  Biquad::set (CLEAN LOWS, HIGH CUT)
//   3  BiquadF + floor, highshelfS        FrostRoom/src/frost_room.hpp  Biquad lp/hp/peak/highShelf/off
//   4  BiquadDF1F run()                   FrostTuner/src/frost_tuner.hpp  Biquad (direct form I, flushed output)
//   5  BiquadDF1 runRawOut + webLowpass/webHighpass   FrostBoothFX/src/webaudio.hpp  wa::Biquad
//   6  analog()                           PedalCircuits/src/tubescreamer.hpp  bilinear()  (+ info: guitar, univibe)
//   7  zeroPole / lp1 / hp1               PedalCircuits/src/tapeecho.hpp  zeroPole / lp1 / hp1
//   8  leadLag()                          PedalCircuits/src/springreverb.hpp  firstOrder()
//   9  response(w)                        PedalCircuits/src/springreverb.hpp  Biquad::at, Cascade::at
//  10  analogHiFirst()                    PedalCircuits/src/guitar.hpp  Biquad::setAnalog, both forms (pickup, Fuzz Face)
//  11  the Spring Reverb's designs        PedalCircuits/src/springreverb.hpp  bqLowpass/bqHighpass/onePoleLP/onePoleHP/
//                                         firstOrder as the file now writes them (kit designs) against its old own copy
// Since 2026-11-22 the Spring Reverb and guitar.hpp are ON the kit: cases 6 (info), 8-11 read their old own copies from
// PedalCircuits/attic/*-own-biquad-2026-11-22.hpp (namespaces springreverb_old, guitar_old), verbatim.
// Since round 2 (2026-11-22) Distortion, Room, Tuner and the booth are ON the kit too: cases 2-5 run their old copies
// from each plugin's attic (frostdist_old, froom, frosttune, wa_old::wa). A plugin that moves onto the kit keeps its
// case here, pointed at its attic copy, so the proof stays runnable.
// Build: tests/README.md.
#include "../kit/biquad.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>
#include "../../FrostCompressor/attic/frostcomp.hpp.own-biquad-2026-11-22"   // its own Biquad, moved onto the kit 2026-11-22
#include "../../FrostDistortion/src/frost_distortion.hpp"
#include "../../FrostRoom/src/frost_room.hpp"
#include "../../FrostTuner/src/frost_tuner.hpp"
#include "../../FrostBoothFX/src/webaudio.hpp"
// The old own copies of the plugins that moved onto the kit in round 2 (2026-11-22), from their attics:
#include "../../FrostDistortion/attic/frostdist-biquad-before-kit.hpp"   // frostdist_old::Biquad
namespace room_old {        // room_old::froom::Biquad
#include "../../FrostRoom/attic/froom-biquad-before-kit.hpp"
}
namespace tune_old {   // tune_old::frosttune::Biquad
#include "../../FrostTuner/attic/frosttune-biquad-before-kit.hpp"
}
namespace wa_old {   // the old webaudio.hpp whole (its std headers are already in, so only its own code lands here)
#include "../../FrostBoothFX/attic/webaudio.hpp"
}
#include "../../PedalCircuits/src/tubescreamer.hpp"
#include "../../PedalCircuits/src/tapeecho.hpp"
#include "../../PedalCircuits/src/springreverb.hpp"
#include "../../PedalCircuits/attic/springreverb-own-biquad-2026-11-22.hpp"   // springreverb_old
#include "../../PedalCircuits/attic/guitar-own-biquad-2026-11-22.hpp"         // guitar_old
#include "../../PedalCircuits/src/parts.hpp"
#define private public   // univibe's trapezoid() is a private static of its Engine: read-only access for this test
#include "../../PedalCircuits/src/univibe.hpp"
#undef private

static int oks = 0, fails = 0;
static const double kRates[3] = {44100, 48000, 96000};

template <class V> static bool same(V a, V b) { return std::memcmp(&a, &b, sizeof a) == 0; }
struct Tally {   // counts values compared and the ones whose bits differ
    long n = 0, diff = 0; double maxd = 0;
    template <class V> void add(V a, V b) {
        n++; if (same(a, b)) return;
        diff++; double d = std::fabs((double)a - (double)b); if (!(d <= maxd)) maxd = d;   // NaN-safe: a NaN counts too
    }
    void add(std::complex<double> a, std::complex<double> b) { add(a.real(), b.real()); add(a.imag(), b.imag()); }
};
template <class A, class B> static void coeffs(Tally &t, const A &a, const B &b) {
    t.add(a.b0, b.b0); t.add(a.b1, b.b1); t.add(a.b2, b.b2); t.add(a.a1, b.a1); t.add(a.a2, b.a2);
}
static void verdict(const char *what, double sr, const Tally &c, const Tally &o) {
    bool ok = c.diff == 0 && o.diff == 0 && c.n > 0 && o.n > 0;
    (ok ? oks : fails)++;
    if (ok) std::printf("ok    %-44s %6.0f Hz: bit-identical (%ld coefficients, %ld outputs)\n", what, sr, c.n, o.n);
    else std::printf("FAIL  %-44s %6.0f Hz: %ld/%ld coefficients and %ld/%ld outputs differ, max |diff| %.3g / %.3g\n",
                     what, sr, c.diff, c.n, o.diff, o.n, c.maxd, o.maxd);
}
static void info(const char *what, double sr, const Tally &t) {
    std::printf("info  %-44s %6.0f Hz: %ld of %ld values differ, max |diff| %.3g\n", what, sr, t.diff, t.n, t.maxd);
}
struct Noise {   // xorshift, -1..1
    uint64_t s; explicit Noise(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
    double next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return ((s >> 11) * (1.0 / 9007199254740992.0)) * 2 - 1; }
    double logU(double lo, double hi) { return lo * std::pow(hi / lo, 0.5 * (next() + 1)); }
};
static double sweep(double t, double lo, double hi) { return lo * std::pow(hi / lo, t); }   // t 0..1, log

// ---------------------------------------------------------------------------------------------- 1 FrostCompressor
struct KitSplitter {   // the compressor's Splitter graph on the kit: floor 5 Hz, ceiling 0.45 fs
    frost::Biquad lp1[2], hp1[2], lp2[2], hp2[2], ap2;
    void set(double f1, double f2, double fs) {
        const double q = M_SQRT1_2;
        for (int i = 0; i < 2; i++) { lp1[i].lowpass(f1, q, fs, 5, 0.45); hp1[i].highpass(f1, q, fs, 5, 0.45);
                                      lp2[i].lowpass(f2, q, fs, 5, 0.45); hp2[i].highpass(f2, q, fs, 5, 0.45); }
        ap2.allpass(f2, q, fs, 5, 0.45);
    }
    void split(double x, double out[3]) {
        double l = lp1[1].run(lp1[0].run(x)), h = hp1[1].run(hp1[0].run(x));
        out[0] = ap2.run(l); out[1] = lp2[1].run(lp2[0].run(h)); out[2] = hp2[1].run(hp2[0].run(h));
    }
};
static void compressor() {
    for (double fs : kRates) {
        {   // the Splitter as configure() drives it: split_lo 30..1000, split_hi f1*2..12000, re-set every 64 samples
            Tally c, o; frostcomp::Splitter a; KitSplitter b; Noise n(1);
            for (int i = 0; i < 96000; i++) {
                if (i % 64 == 0) {
                    double t = i / 96000.0, lo = sweep(t, 10, 1500), hi = sweep(1 - t, 40, 30000);
                    double f1 = std::clamp(lo, 30.0, 1000.0), f2 = std::clamp(hi, f1 * 2, 12000.0);
                    a.set(f1, f2, fs); b.set(f1, f2, fs);
                    for (int k = 0; k < 2; k++) { coeffs(c, a.lp1[k], b.lp1[k]); coeffs(c, a.hp1[k], b.hp1[k]); coeffs(c, a.lp2[k], b.lp2[k]); coeffs(c, a.hp2[k], b.hp2[k]); }
                    coeffs(c, a.ap2, b.ap2);
                }
                double x = n.next(), oa[3], ob[3]; a.split(x, oa); b.split(x, ob);
                for (int k = 0; k < 3; k++) o.add(oa[k], ob[k]);
            }
            verdict("allpass: compressor Splitter (3 bands)", fs, c, o);
        }
        for (int kind = 0; kind < 3; kind++) {   // each design alone, f gliding 1 Hz .. 0.6 fs: past the 5 Hz floor and the 0.45 fs ceiling
            Tally c, o; Noise n(2 + kind);
            for (double q : {M_SQRT1_2, 0.5412, 1.3066, 0.5}) {
                frostcomp::Biquad a; frost::Biquad b;
                for (int i = 0; i < 24000; i++) {
                    if (i % 32 == 0) {
                        double f = sweep(i / 24000.0, 1, 0.6 * fs);
                        if (kind == 0) { a.lp(f, q, fs); b.lowpass(f, q, fs, 5, 0.45); }
                        else if (kind == 1) { a.hp(f, q, fs); b.highpass(f, q, fs, 5, 0.45); }
                        else { a.ap(f, q, fs); b.allpass(f, q, fs, 5, 0.45); }
                        coeffs(c, a, b);
                    }
                    double x = n.next(); o.add(a(x), b.run(x));
                }
            }
            verdict(kind == 0 ? "floor 5/ceiling .45: compressor lp" : kind == 1 ? "floor 5/ceiling .45: compressor hp"
                                                                                : "allpass: compressor ap, 1 Hz..0.6 fs", fs, c, o);
        }
        {   // the sidechain low cut: 4th-order Butterworth hp at max(20, cut), q 0.5412 then 1.3066
            Tally c, o; frostcomp::Biquad a[2]; frost::Biquad b[2]; Noise n(9);
            for (int i = 0; i < 48000; i++) {
                if (i % 64 == 0) {
                    double cut = std::max(20.0, sweep(i / 48000.0, 5, 0.55 * fs));
                    a[0].hp(cut, 0.5412, fs); a[1].hp(cut, 1.3066, fs); b[0].highpass(cut, 0.5412, fs, 5, 0.45); b[1].highpass(cut, 1.3066, fs, 5, 0.45);
                    coeffs(c, a[0], b[0]); coeffs(c, a[1], b[1]);
                }
                double x = n.next(); o.add(a[1](a[0](x)), b[1].run(b[0].run(x)));
            }
            verdict("floor/ceiling: compressor sidechain cut", fs, c, o);
        }
    }
}

// ---------------------------------------------------------------------------------------------- 2 FrostDistortion
static void distortion() {
    for (double fs : kRates) {
        {   // setFilters() as the plugin calls it, every 64 samples, both knobs gliding 0..1 (CLEAN LOWS 5..400 Hz, HIGH CUT 20 k..1.5 k)
            Tally c, o; Noise n(11);
            frostdist_old::Biquad a[7]; frost::BiquadF b[7];
            for (int i = 0; i < 96000; i++) {
                if (i % 64 == 0) {
                    float t = (float)(i / 96000.0);
                    double fl = frostdist::lowsHz(t), fh = frostdist::highCutHz(1 - t);
                    for (int k : {0, 1, 4, 5}) { a[k].set(fl, fs, true); b[k].highpass(fl, M_SQRT1_2, fs, 0, 0.45); }
                    for (int k : {2, 3}) { a[k].set(fl, fs); b[k].lowpass(fl, M_SQRT1_2, fs, 0, 0.45); }
                    a[6].set(fh, fs); b[6].lowpass(fh, M_SQRT1_2, fs, 0, 0.45);
                    for (int k = 0; k < 7; k++) coeffs(c, a[k], b[k]);
                }
                float x = (float)n.next();
                o.add(a[1].run(a[0].run(x)), b[1].run(b[0].run(x)));
                o.add(a[3].run(a[2].run(x)), b[3].run(b[2].run(x)));
                o.add(a[5].run(a[4].run(x)), b[5].run(b[4].run(x)));
                o.add(a[6].run(x), b[6].run(x));
            }
            verdict("BiquadF: distortion setFilters (7 filters)", fs, c, o);
        }
        {   // the ceiling: f gliding 1 Hz .. 0.6 fs, low and high
            Tally c, o; Noise n(12);
            for (int high = 0; high < 2; high++) {
                frostdist_old::Biquad a; frost::BiquadF b;
                for (int i = 0; i < 24000; i++) {
                    if (i % 32 == 0) {
                        double f = sweep(i / 24000.0, 1, 0.6 * fs);
                        a.set(f, fs, high); if (high) b.highpass(f, M_SQRT1_2, fs, 0, 0.45); else b.lowpass(f, M_SQRT1_2, fs, 0, 0.45);
                        coeffs(c, a, b);
                    }
                    float x = (float)n.next(); o.add(a.run(x), b.run(x));
                }
            }
            verdict("BiquadF ceiling .45: distortion 1 Hz..0.6 fs", fs, c, o);
        }
    }
}

// ---------------------------------------------------------------------------------------------- 3 FrostRoom
static void room() {
    for (double fs : kRates) {
        const char *names[5] = {"BiquadF floor 5: room lp", "BiquadF floor 5: room hp", "BiquadF floor 5: room peak",
                                "highshelfS(S=1): room highShelf", "BiquadF identity: room off"};
        Tally shelfAtQ;   // info: the kit's q-form highshelf at q = 1/sqrt 2 against the room's slope-form highShelf
        for (int kind = 0; kind < 5; kind++) {
            Tally c, o; Noise n(20 + kind);
            for (double q : {0.7071, 0.5412, 1.3066, 0.6, 1.0}) {
                room_old::froom::Biquad a; frost::BiquadF b;
                for (int i = 0; i < 24000; i++) {
                    if (i % 32 == 0) {
                        double t = i / 24000.0, f = sweep(t, 1, 0.6 * fs), db = -15 + 30 * t;
                        switch (kind) {
                        case 0: a.lp(fs, f, q); b.lowpass(f, q, fs, 5); break;
                        case 1: a.hp(fs, f, q); b.highpass(f, q, fs, 5); break;
                        case 2: a.peak(fs, f, db, q); b.peak(f, q, db, fs, 5); break;
                        case 3: { a.highShelf(fs, f, db); b.highshelfS(f, 1, db, fs, 5);
                                  frost::BiquadF z; z.highshelf(f, M_SQRT1_2, db, fs, 5); coeffs(shelfAtQ, a, z); break; }
                        case 4: a.off(); b.identity(); break;
                        }
                        coeffs(c, a, b);
                    }
                    float x = (float)n.next(); o.add(a.run(x), b.run(x));
                }
            }
            verdict(names[kind], fs, c, o);
        }
        info("kit highshelf(q=1/sqrt2) vs room (not exact by construction)", fs, shelfAtQ);
    }
}

// ---------------------------------------------------------------------------------------------- 4 FrostTuner
static void tuner() {
    bool same30 = same(float(1e-30), 1e-30f);
    std::printf("%s  float(1e-30) == 1e-30f (the tuner's flush threshold)\n", same30 ? "ok   " : "FAIL ");
    (same30 ? oks : fails)++;
    for (double fs : kRates) {
        Tally c, o; long zeros = 0;
        for (double fc : {std::min(2400.0, fs * 0.2), 100.0, 1000.0, 5000.0}) {
            tune_old::frosttune::Biquad a1, a2; frost::BiquadDF1F b1, b2; Noise n(30);
            for (int i = 0; i < 2 * (int)fs; i++) {
                if (i == 0 || i == (int)fs / 2) {   // prepare() designs (and clears) both; a second prepare mid-run
                    a1.lowpass(fc, fs); a2.lowpass(fc, fs);
                    b1.lowpass(fc, M_SQRT1_2, fs); b1.reset(); b2.lowpass(fc, M_SQRT1_2, fs); b2.reset();
                    coeffs(c, a1, b1); coeffs(c, a2, b2);
                    c.add(a1.x1, b1.x1); c.add(a1.y1, b1.y1); c.add(a2.x2, b2.x2); c.add(a2.y2, b2.y2);
                }
                // noise for the first half second, then silence: the tail decays through the 1e-30 flush
                float x = i < (int)fs / 2 + 2000 ? (float)(n.next() * std::exp(-i / fs)) : 0.f;
                float ya = a2.run(a1.run(x)), yb = b2.run(b1.run(x));
                o.add(ya, yb); if (yb == 0 && i > (int)fs) zeros++;
            }
        }
        verdict("BiquadDF1F run(): tuner 2x Butterworth lp", fs, c, o);
        std::printf("      (the tail reached the flush: %ld exact-zero outputs after 1 s)\n", zeros);
    }
}

// ---------------------------------------------------------------------------------------------- 5 FrostBoothFX
static void booth() {
    for (double fs : kRates) {
        for (double qDb : {1.0, -3.0103, 12.0}) {
            Tally c, o; Noise n(40); long zeros = 0;
            wa_old::wa::Biquad lo, hi; frost::BiquadDF1 klo, khi;
            const int N = (int)(1.5 * fs);
            for (int i = 0; i < N; i++) {
                if ((i & 15) == 0) {   // the booth re-designs every 16 samples while its cutoffs glide
                    double t = (double)i / N;
                    double loF = -200 + 2400 * t;                 // starts below 0 Hz (Chromium's <= 0 edge), rises to 2.2 kHz
                    double hiF = sweep(t, 1.3 * fs, 15.0);        // starts above Nyquist (Chromium's >= 1 edge), falls to 15 Hz
                    if (i == 16 * 40) hiF = 0.5 * fs; if (i == 16 * 41) loF = 0;   // the edges exactly
                    lo.set(wa_old::wa::Biquad::Highpass, loF, qDb, fs); hi.set(wa_old::wa::Biquad::Lowpass, hiF, qDb, fs);
                    klo.webHighpass(loF, qDb, fs); khi.webLowpass(hiF, qDb, fs);
                    coeffs(c, lo, klo); coeffs(c, hi, khi);
                }
                double x = i < N / 3 ? n.next() : 0.0;   // then silence: the state decays through the 1e-30 flush
                double ya = hi.run(lo.run(x)), yb = khi.runRawOut(klo.runRawOut(x));
                o.add(ya, yb); if (i > N / 3 && yb == 0) zeros++;
                o.add(lo.y1, klo.y1); o.add(lo.y2, klo.y2);
            }
            char w[64]; std::snprintf(w, sizeof w, "DF1 runRawOut+web lp/hp: booth qDb %g", qDb);
            verdict(w, fs, c, o);
            if (qDb == 1.0) std::printf("      (the tail reached the flush: %ld exact-zero outputs)\n", zeros);
        }
    }
}

// ---------------------------------------------------------------------------------------------- 6 analog()
static void analogCase() {
    for (double fs : kRates) {
        Tally c, o, cg, cu; Noise n(50);
        for (int k = 0; k < 4000; k++) {
            double num[3], den[3];
            for (int i = 0; i < 3; i++) {   // typical circuit polynomials: s^i terms around RC^i, signs mixed on the numerator
                num[i] = n.logU(1e-4, 1e1) * std::pow(n.logU(1e-6, 1e-2), i) * (n.next() < -0.6 ? -1 : 1);
                den[i] = n.logU(1e-2, 1e1) * std::pow(n.logU(1e-6, 1e-2), i);
            }
            if (k % 7 == 0) num[2] = 0; if (k % 11 == 0) num[0] = 0;
            frost::Biquad a, b; tubescreamer::bilinear(a, num[0], num[1], num[2], den[0], den[1], den[2], fs);
            b.analog(num[0], num[1], num[2], den[0], den[1], den[2], 2 * fs);
            coeffs(c, a, b);
            for (int i = 0; i < 64; i++) { double x = n.next(); o.add(a.run(x), b.run(x)); }
            guitar_old::Biquad g; g.setAnalog(num[2], num[1], num[0], den[2], den[1], den[0], 2 * fs); coeffs(cg, g, b);
            frost::Biquad u; univibe::Engine::trapezoid(u, num, den, 2 * fs); coeffs(cu, u, b);
        }
        verdict("analog(): tubescreamer bilinear", fs, c, o);
        info("analog() vs guitar.hpp setAnalog", fs, cg);
        info("analog() vs univibe.hpp trapezoid", fs, cu);
    }
}

// ---------------------------------------------------------------------------------------------- 7 Tape Echo
static void tape() {
    for (double fs : kRates) {
        const char *names[3] = {"zeroPole: tape echo", "lp1: tape echo", "hp1: tape echo"};
        for (int kind = 0; kind < 3; kind++) {
            Tally c, o; Noise n(60 + kind); frost::Biquad a, b;
            for (int i = 0; i < 48000; i++) {
                if (i % 32 == 0) {
                    double t = i / 48000.0, f = sweep(t, 0.5, 0.6 * fs), f2 = sweep(1 - t, 3, 0.55 * fs);
                    if (kind == 0) { tapeecho::zeroPole(a, f, f2, fs); b.zeroPole(f, f2, fs); }
                    else if (kind == 1) { tapeecho::lp1(a, f, fs); b.lp1(f, fs); }
                    else { tapeecho::hp1(a, f, fs); b.hp1(f, fs); }
                    coeffs(c, a, b);
                }
                double x = n.next(); o.add(a.run(x), b.run(x));
            }
            verdict(names[kind], fs, c, o);
        }
    }
}

// ---------------------------------------------------------------------------------------------- 8, 9 Spring Reverb
static void spring() {
    for (double fs : kRates) {
        {
            Tally c, o; Noise n(70);
            for (int k = 0; k < 3000; k++) {
                double z = n.logU(5, 20000), p = n.logU(5, 20000), g = n.logU(0.05, 8);
                springreverb_old::Biquad a = springreverb_old::firstOrder(fs, z, p, g); frost::Biquad b; b.leadLag(z, p, g, fs);
                coeffs(c, a, b);
                for (int i = 0; i < 32; i++) { double x = n.next(); o.add(a.tick(x), b.run(x)); }
            }
            verdict("leadLag(): spring firstOrder", fs, c, o);
        }
        {
            Tally c, r; Noise n(80);
            std::vector<springreverb_old::Biquad> designs;
            for (int k = 0; k < 40; k++) {
                double f = n.logU(20, 0.45 * fs), q = n.logU(0.3, 5);
                designs.push_back(springreverb_old::bqLowpass(fs, f, q)); designs.push_back(springreverb_old::bqHighpass(fs, f, q));
                designs.push_back(springreverb_old::onePoleLP(fs, f)); designs.push_back(springreverb_old::onePoleHP(fs, f));
                designs.push_back(springreverb_old::firstOrder(fs, f, n.logU(20, 0.45 * fs), n.logU(0.1, 4)));
            }
            for (auto &a : designs) {
                frost::Biquad b; b.b0 = a.b0; b.b1 = a.b1; b.b2 = a.b2; b.a1 = a.a1; b.a2 = a.a2; coeffs(c, a, b);
                for (int i = 0; i <= 2000; i++) { double w = M_PI * i / 2000; r.add(a.at(w), b.response(w)); }
            }
            springreverb_old::Cascade cas = springreverb_old::butterLP(fs, 4500, 8);   // Cascade::at = the product of the sections' at()
            std::vector<frost::Biquad> ks;
            for (auto &a : cas.s) { frost::Biquad b; b.b0 = a.b0; b.b1 = a.b1; b.b2 = a.b2; b.a1 = a.a1; b.a2 = a.a2; ks.push_back(b); }
            for (int i = 0; i <= 2000; i++) {
                double w = M_PI * i / 2000; std::complex<double> h = 1; for (auto &b : ks) h *= b.response(w);
                r.add(cas.at(w), h);
            }
            verdict("response(w): spring Biquad::at, Cascade::at", fs, c, r);
        }
        {   // 11: the designs the Spring Reverb now calls (kit) against its old own ones, coefficients and output
            Tally c, o; Noise n(85);
            for (int k = 0; k < 2000; k++) {
                double f = n.logU(20, 0.45 * fs), q = n.logU(0.3, 5), f2 = n.logU(5, 20000), g = n.logU(0.05, 8);
                springreverb_old::Biquad a[5] = {springreverb_old::bqLowpass(fs, f, q), springreverb_old::bqHighpass(fs, f, q),
                    springreverb_old::onePoleLP(fs, f), springreverb_old::onePoleHP(fs, f), springreverb_old::firstOrder(fs, f2, f, g)};
                frost::Biquad b[5] = {springreverb::bqLowpass(fs, f, q), springreverb::bqHighpass(fs, f, q),
                    springreverb::onePoleLP(fs, f), springreverb::onePoleHP(fs, f), springreverb::firstOrder(fs, f2, f, g)};
                for (int j = 0; j < 5; j++) { coeffs(c, a[j], b[j]); for (int i = 0; i < 16; i++) { double x = n.next(); o.add(a[j].tick(x), b[j].run(x)); } }
            }
            verdict("spring designs now (kit) == its old own copy", fs, c, o);
        }
    }
}

// ---------------------------------------------------------------------------------------------- 10 guitar.hpp
static void guitarPickup() {
    for (double fs : kRates) {
        Tally c, o; Noise n(90);
        for (int k = 0; k < 4000; k++) {
            double num[3], den[3];
            for (int i = 0; i < 3; i++) {
                num[i] = n.logU(1e-4, 1e1) * std::pow(n.logU(1e-6, 1e-2), i) * (n.next() < -0.6 ? -1 : 1);
                den[i] = n.logU(1e-2, 1e1) * std::pow(n.logU(1e-6, 1e-2), i);
            }
            if (k % 7 == 0) num[2] = 0; if (k % 11 == 0) num[0] = 0;
            double cn = k % 2 ? 2 * fs : n.logU(0.5, 4) * fs, cd = k % 3 ? 2 * fs : n.logU(0.5, 4) * fs;
            guitar_old::Biquad a1, a2; frost::Biquad b1, b2;
            a1.setAnalog(num[2], num[1], num[0], den[2], den[1], den[0], 2 * fs); b1.analogHiFirst(num[2], num[1], num[0], 2 * fs, den[2], den[1], den[0], 2 * fs);
            a2.setAnalog(num[2], num[1], num[0], cn, den[2], den[1], den[0], cd); b2.analogHiFirst(num[2], num[1], num[0], cn, den[2], den[1], den[0], cd);
            coeffs(c, a1, b1); coeffs(c, a2, b2);
            for (int i = 0; i < 32; i++) { double x = n.next(); o.add(a1.process(x), b1.run(x)); o.add(a2.process(x), b2.run(x)); }
        }
        verdict("analogHiFirst(): guitar.hpp setAnalog, both forms", fs, c, o);
    }
}

int main() {
    std::printf("biquad_parity: the kit's round-2 additions against the old copies (bit-identical or FAIL)\n");
    compressor(); distortion(); room(); tuner(); booth(); analogCase(); tape(); spring(); guitarPickup();
    std::printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
