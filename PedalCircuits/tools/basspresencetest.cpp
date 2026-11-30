// BASS PRESENCE's checks (src/basspresence.hpp): silent, numbers only. Build and run:
//   clang++ -std=c++17 -O2 -arch arm64 -o build/basspresencetest tools/basspresencetest.cpp && build/basspresencetest
// What each check would read if the thing it guards were broken is written beside it.
#include "../src/basspresence.hpp"
#include "lighttest.hpp"
#include <chrono>
#include <vector>

using namespace basspresence;
static const int SR = 48000;

// a bass note: a band-limited sawtooth (all harmonics, like a plucked bass) with a pluck envelope
static std::vector<float> bassNote(double f, double peak, double secs, bool decay = true) {
    int n = (int)(secs * SR); std::vector<float> x(n);
    for (int i = 0; i < n; i++) {
        double t = (double)i / SR, s = 0;
        for (int k = 1; k * f < 8000; k++) s += std::sin(2 * M_PI * k * f * t) / k;
        double env = decay ? std::exp(-t * 1.2) : 1.0;
        x[i] = (float)(peak * 0.55 * s * env * std::min(1.0, t / 0.002));
    }
    return x;
}
static std::vector<float> sine(double f, double peak, double secs) {
    int n = (int)(secs * SR); std::vector<float> x(n);
    for (int i = 0; i < n; i++) x[i] = (float)(peak * std::sin(2 * M_PI * f * i / SR));
    return x;
}
static double rms(const std::vector<float> &x, size_t from, size_t to = 0) {
    if (!to) to = x.size(); double e = 0; for (size_t i = from; i < to; i++) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
// energy where small speakers play (700 Hz - 3 kHz) as a share of the whole, in dB
static double share(const std::vector<float> &x, double lo, double hi) {
    auto b = bands(x, SR); double tot = 0, mid = 0, fc = 25;
    for (double v : b) { tot += v; if (fc >= lo && fc <= hi) mid += v; fc *= std::pow(2.0, 1.0 / 3); }
    return 10 * std::log10(mid / tot);
}
static double presenceShare(const std::vector<float> &x) { return share(x, 700, 3000); }
static double above300(const std::vector<float> &x) { return share(x, 300, 20000); }   // roughly what a phone speaker plays
static std::vector<float> run(Engine &e, std::vector<float> x) { e.process(x.data(), x.data(), (int)x.size()); return x; }
static void flat(Engine &e) {   // every stage that changes the sound off: what is left is the crossover itself
    e.set(kSoftClip, 0); e.set(kSub, 0); e.set(kGrowl, 0); e.set(kMud, 0); e.set(kDef, 0); e.set(kAttack, 0); e.set(kOctUp, 0); e.set(kSquash, 0); e.set(kOut, 0);
}

int main() {
    printf("BASS PRESENCE\n");

    printf("1. with every stage off, the split adds back to the same level (a broken crossover reads -3 or -6 dB at 120 Hz)\n");
    for (double f : {40.0, 120.0, 400.0, 2000.0}) {
        Engine e; e.prepare(SR, 208); flat(e);
        auto x = sine(f, 0.5, 1.0); auto y = run(e, x);
        char w[80]; snprintf(w, sizeof w, "level change at %.0f Hz (dB)", f);
        checkAbs(w, 20 * std::log10(rms(y, SR / 2) / rms(x, SR / 2)), 0.1);
    }

    printf("2. the defaults put more of the bass where a phone can play it (no growl: no change)\n");
    auto note = bassNote(55, 0.5, 1.5);   // A1, a bass's open A string
    double before, after;
    { Engine e; e.prepare(SR, 208); flat(e); before = presenceShare(run(e, note)); }
    { Engine e; e.prepare(SR, 208); after = presenceShare(run(e, note)); }
    printf("  bright bass (a sawtooth: its harmonics already there), 700 Hz - 3 kHz share: %.1f dB -> %.1f dB\n", before, after);
    checkAbs("presence share gained, bright bass (dB, want >= 4)", std::min(0.0, (after - before) - 4), 0.0);
    // the case that matters most: a sub / 808-style bass, nearly a sine, which a phone cannot play at all
    {
        int n = (int)(1.5 * SR); std::vector<float> sub(n);
        for (int i = 0; i < n; i++) { double t = (double)i / SR; sub[i] = (float)(0.5 * std::exp(-t) * (std::sin(2 * M_PI * 55 * t) + 0.1 * std::sin(2 * M_PI * 110 * t))); }
        Engine a, b; a.prepare(SR, 208); flat(a); b.prepare(SR, 208);
        double s0 = above300(run(a, sub)), s1 = above300(run(b, sub));
        printf("  sub bass (nearly a sine), share above 300 Hz: %.1f dB -> %.1f dB\n", s0, s1);
        checkAbs("share above 300 Hz gained, sub bass (dB, want >= 10)", std::min(0.0, (s1 - s0) - 10), 0.0);
        Engine c; c.prepare(SR, 208); for (auto &v : sub) v *= 0.25f;   // the same sub 12 dB quieter: the same share (a level-blind drive: 10 dB less)
        double s2 = above300(run(c, sub));
        printf("  the same sub 12 dB quieter: %.1f dB\n", s2);
        checkAbs("sub share, -12 dB vs as played (dB)", s2 - s1, 2.0);
    }

    printf("3. growl means the same on a quiet bass and a loud one (a level-blind copy: 10+ dB apart)\n");
    {
        Engine a, b; a.prepare(SR, 208); b.prepare(SR, 208); a.set(kSquash, 0); b.set(kSquash, 0);
        double loud = presenceShare(run(a, bassNote(55, 0.5, 1.5))), quiet = presenceShare(run(b, bassNote(55, 0.05, 1.5)));
        printf("  loud %.1f dB, quiet %.1f dB\n", loud, quiet);
        checkAbs("share difference, -6 vs -26 dBFS (dB)", loud - quiet, 3.0);
    }

    printf("4. squash evens a loud note and a quiet one (no compression: 20 dB apart)\n");
    {
        Engine e; e.prepare(SR, 208); e.set(kSquash, 100);
        auto x = bassNote(55, 0.9, 1.0, false), q = bassNote(55, 0.09, 1.0, false);
        x.insert(x.end(), q.begin(), q.end());
        auto y = run(e, x);
        double d = 20 * std::log10(rms(y, SR / 2, SR) / rms(y, SR + SR / 2, 2 * SR));
        printf("  20 dB in -> %.1f dB out\n", d);
        checkAbs("loud minus quiet after SQUASH 100 (dB, want <= 12)", std::max(0.0, d - 12), 0.0);
    }

    printf("5. the parallel copy adds to the low end and never eats it: a 45 Hz note keeps its fundamental (a copy that\n"
           "   cancels the clean bass would read several dB down)\n");
    {
        Engine e; e.prepare(SR, 208); e.set(kSquash, 0); e.set(kMud, 0); e.set(kDef, 0); e.set(kAttack, 0);
        auto x = sine(45, 0.5, 1.5); auto y = run(e, x);
        std::vector<float> xt(x.begin() + SR / 2, x.end()), yt(y.begin() + SR / 2, y.end());
        auto bx = bands(xt, SR), by = bands(yt, SR);   // third-octave band 2 is 40 Hz (25, 31.5, 40, ...): the 45 Hz note sits in it
        double d = 10 * std::log10(by[2] / bx[2]);
        printf("  the 45 Hz band: %+.2f dB\n", d);
        checkAbs("45 Hz fundamental change (dB)", d, 1.0);
    }

    printf("6. mono lows: a stereo bass's sub is the same in both speakers, its top keeps its width\n");
    {
        Engine e; e.prepare(SR, 208); flat(e);
        auto Ls = sine(35, 0.5, 1.0), Rs = sine(35, 0.1, 1.0);   // well under the 120 Hz split (the top band's tail is stereo)
        e.process(Ls.data(), Rs.data(), (int)Ls.size());
        checkAbs("35 Hz left minus right (dB)", 20 * std::log10(rms(Ls, SR / 2) / rms(Rs, SR / 2)), 0.2);
        Engine f; f.prepare(SR, 208); flat(f);
        auto L2 = sine(1000, 0.5, 1.0), R2 = sine(1000, 0.1, 1.0);
        f.process(L2.data(), R2.data(), (int)L2.size());
        check("1 kHz left/right ratio kept", rms(L2, SR / 2) / rms(R2, SR / 2), 5.0, 0.02);
    }

    printf("7. one channel (Frost Cab's board passes L as both) is the stereo path with L = R\n");
    {
        Engine m, s; m.prepare(SR, 208); s.prepare(SR, 208); s.set(kOctUp, 50); m.set(kOctUp, 50);
        auto x = bassNote(73.4, 0.4, 1.0), Ls = x, Rs = x, M = x;
        m.process(M.data(), M.data(), (int)M.size()); s.process(Ls.data(), Rs.data(), (int)Ls.size());
        double worst = 0; for (size_t i = 0; i < x.size(); i++) worst = std::max(worst, (double)std::fabs(M[i] - Ls[i]));
        checkAbs("largest sample difference", worst, 1e-6);
    }

    printf("8. reset() renders exactly as a fresh engine (SUITE.md rule 3)\n");
    {
        Engine a; a.prepare(SR, 208); a.set(kOctUp, 40); a.set(kDrive, 90);
        auto x = bassNote(41.2, 0.6, 0.7); run(a, x); a.reset(); auto y1 = run(a, x);
        Engine b; b.prepare(SR, 208); b.set(kOctUp, 40); b.set(kDrive, 90); auto y2 = run(b, x);
        double worst = 0; for (size_t i = 0; i < x.size(); i++) worst = std::max(worst, (double)std::fabs(y1[i] - y2[i]));
        checkAbs("largest sample difference after reset", worst, 0);
    }

    printf("9. every knob at both ends: nothing blows up, nothing goes silent\n");
    {
        int bad = 0;
        for (int k = 0; k < kNumParams; k++)
            for (float v : {kParams[k].min, kParams[k].max}) {
                Engine e; e.prepare(SR, 208); e.set(k, v);
                auto y = run(e, bassNote(55, 0.7, 0.5));
                double peak = 0; bool fin = true; for (float s : y) { fin &= std::isfinite(s); peak = std::max(peak, (double)std::fabs(s)); }
                double lim = (k == kOut && v == kParams[k].max) ? 48 : 8;   // OUTPUT +18 dB (x7.9) is meant to be loud
                if (!fin || peak > lim || peak < 1e-3) { bad++; printf("  %s = %g: peak %g %s\n", kParams[k].name, v, peak, fin ? "" : "NaN"); }
            }
        checkAbs("knob settings that blew up or went silent", bad, 0);
        Engine e; e.prepare(SR, 208); auto y = run(e, std::vector<float>(SR, 0.f));
        double peak = 0; for (float s : y) peak = std::max(peak, (double)std::fabs(s));
        checkAbs("silence in -> silence out (peak)", peak, 1e-9);
    }

    printf("10. cost: share of one core at 48 kHz, FL's 208-sample buffers, every stage on (SUITE.md budget: 1%% for a pedal)\n");
    {
        Engine e; e.prepare(SR, 208); e.set(kOctUp, 50);
        auto x = bassNote(55, 0.5, 10.0); std::vector<float> R = x;
        auto t0 = std::chrono::steady_clock::now();
        for (size_t at = 0; at + 208 <= x.size(); at += 208) e.process(x.data() + at, R.data() + at, 208);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        double pct = 100 * secs / 10.0;
        printf("  stereo: %.2f%% of a core\n", pct);
        checkAbs("share of a core over 1% (stereo)", std::max(0.0, pct - 1.0), 0.0);
    }

    printf(fails ? "\nBASS PRESENCE: %d FAILED\n" : "\nBASS PRESENCE: all ok\n", fails);
    return fails ? 1 : 0;
}
