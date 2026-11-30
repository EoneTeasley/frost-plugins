// Checks for the BASS MAKER (src/bassmaker.hpp), offline, nothing played aloud.
//   basstest line [out.wav]     a played line of single plucked guitar notes (E2..E4, quarters then fast eighths):
//                               per note, is the pedal's pitch the guitar's note an octave down, how long the note
//                               takes to arrive, and how much of the sound is below the guitar's own note
//   basstest sines              level of the pedal across pitch on steady tones (calibrates octGain and Level)
//   basstest chord              ROOT on strummed chords: is the output the chord's ROOT an octave down
//   basstest cost               seconds of processor per second of sound, at 208-sample buffers
//   basstest render in.wav out.wav [root]   any recording through the pedal at its default knobs
//   basstest engine take.wav    the suite pedal shape (Engine) against the sound itself (Core): buffers, reset, footswitch
// Controls: the line test also scores the DRY guitar (must fail "an octave down") and a plain sine an octave down
// made by formula (must pass), so the measure itself is checked.
//   clang++ -std=c++17 -O3 -Isrc tools/basstest.cpp -o basstest
#include "bassmaker.hpp"
#include <random>
#include "audio.hpp"
#include "lighttest.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <chrono>
#include <algorithm>

using namespace bassmaker;
static const int rate = 48000;

static void tune(Core &e) {
    if (const char *p = getenv("OCT_PER")) e.oct.perOct = atof(p);
    if (const char *w = getenv("OCT_WIDTH")) e.oct.width = atof(w);
    if (const char *c = getenv("OCT_CYCLES")) e.oct.pitchCycles = atof(c);
    if (const char *c = getenv("ATTACK")) e.attack = atof(c);
    if (const char *c = getenv("SUSTAIN")) e.sustain = atof(c);
    if (const char *c = getenv("GROWL")) e.growl = atof(c);
    if (const char *c = getenv("TONE")) e.tone = atof(c);
    if (const char *c = getenv("OCTGAIN")) e.octGain = atof(c);
    if (const char *c = getenv("ROOT")) e.root = atoi(c);
    e.prepare(rate);
}
static double rmsW(const std::vector<float> &x, size_t i0, size_t W) { double s = 0; size_t n = 0; for (size_t j = i0; j < i0 + W && j < x.size(); j++) { s += x[j] * x[j]; n++; } return n ? std::sqrt(s / n) : 0; }
// energy of x[i0, i0+W) below fc, as a fraction of all of it (a one-pole pair is enough for a yes/no measure)
static double lowFrac(const std::vector<float> &x, size_t i0, size_t W, double fc) {
    Biquad a, b; a.lowpass(fc, 0.541, rate, 1, 0.45); b.lowpass(fc, 1.307, rate, 1, 0.45); double lo = 0, all = 0;
    for (size_t j = i0 > 4800 ? i0 - 4800 : 0; j < i0 + W && j < x.size(); j++) { double y = b.run(a.run(x[j])); if (j >= i0) { lo += y * y; all += x[j] * x[j]; } }
    return all > 0 ? lo / all : 0;
}

struct Note { double f, start, len; };
// a plucked guitar string: 14 harmonics, the high ones dying faster, a little stiffness, a 4 ms pick click, and the
// string stopped (damped in 25 ms) at the end of the note, the way a played line is
static std::vector<float> pluckLine(const std::vector<Note> &notes, double total) {
    std::vector<float> x((size_t)(total * rate), 0.0f); unsigned seed = 7;
    for (auto &n : notes) {
        size_t i0 = (size_t)(n.start * rate), len = (size_t)((n.len + 0.03) * rate);
        for (size_t i = 0; i < len && i0 + i < x.size(); i++) {
            double t = (double)i / rate, s = 0;
            for (int h = 1; h <= 14; h++) {
                double fh = n.f * h * std::sqrt(1 + 0.00012 * h * h); if (fh > 0.45 * rate) break;
                s += 0.5 / std::pow(h, 1.1) * std::exp(-(1.2 + 0.55 * h) * t) * std::sin(2 * M_PI * fh * t + 0.7 * h);
            }
            if (t < 0.004) { seed = seed * 1664525u + 1013904223u; s += 0.25 * (1 - t / 0.004) * ((seed >> 8) / 8388608.0 - 1.0); }
            double g = std::min(1.0, t / 0.0015);                                    // the pick lets go
            if (t > n.len) g *= std::exp(-(t - n.len) / 0.006);                      // the finger stops the string
            x[i0 + i] += (float)(0.12 * g * s);
        }
    }
    return x;
}
static const double E2 = 82.41, G2 = 98.0, A2 = 110.0, B2 = 123.47, C3 = 130.81, D3 = 146.83, E3 = 164.81, G3 = 196.0, A3 = 220.0, B3 = 246.94, E4 = 329.63;
static std::vector<Note> theLine(double *total) {
    std::vector<Note> n; double t = 0.25;
    for (double f : {E2, E2, G2, A2, E2, D3, E3, B2, G3, A3, B3, E4}) { n.push_back({f, t, 0.45}); t += 0.5; }       // quarters at 120
    for (double f : {A2, A2, C3, D3, E3, D3, C3, A2, E2, E2, G2, E2, A2, G2, E2, E2}) { n.push_back({f, t, 0.21}); t += 0.25; }   // eighths at 120
    for (double f : {E2, G2, A2, G2, E2, G2, A2, B2}) { n.push_back({f, t, 0.105}); t += 0.125; }                     // sixteenths at 120
    *total = t + 0.5; return n;
}
struct Score { int notes = 0, onNote = 0, windows = 0, hits = 0; double arriveSum = 0, arriveMax = 0, lowSum = 0; };
// per note: pitch in 60 ms windows through the middle of the note against want; arrival = the time the output's
// level first reaches half of that note's own top level
static Score score(const std::vector<float> &y, const std::vector<Note> &notes, double ratio, bool show, const char *label) {
    Score s; const int W = (int)(0.060 * rate);
    for (auto &n : notes) {
        double want = n.f * ratio; size_t i0 = (size_t)(n.start * rate), len = (size_t)(n.len * rate);
        int w = 0, h = 0;
        for (size_t i = i0 + (size_t)(0.03 * rate); i + W <= i0 + len + (size_t)(0.01 * rate); i += W / 3) {
            double f = yin(y, i, W, rate, 30, 1000); w++;
            if (f > 0 && std::fabs(f / want - 1) < 0.03) h++;
            else if (getenv("DBG")) printf("      miss at %.0f ms into %.1f Hz note: heard %.1f Hz (x%.2f of the guitar note)\n", 1000.0 * (i - i0) / rate, n.f, f, f / n.f);
        }
        if (w == 0) {                                   // a note shorter than a window: one window from its start
            double f = yin(y, i0 + (size_t)(0.02 * rate), W, rate, 30, 1000); w = 1; h = f > 0 && std::fabs(f / want - 1) < 0.03;
        }
        const size_t P = (size_t)(0.004 * rate); double top = 0;
        for (size_t i = i0; i + P < i0 + len; i += P / 2) top = std::max(top, rmsW(y, i, P * 3));
        double arrive = -1;
        for (size_t i = i0; i + P < i0 + len; i += 24) if (rmsW(y, i, P) >= 0.5 * top) { arrive = 1000.0 * (i - i0 + P / 2) / rate; break; }
        double lf = lowFrac(y, i0 + len / 4, len / 2, n.f * 0.75);
        s.notes++; s.windows += w; s.hits += h; if (2 * h >= w) s.onNote++;
        if (arrive >= 0) { s.arriveSum += arrive; s.arriveMax = std::max(s.arriveMax, arrive); }
        s.lowSum += lf;
        if (show) printf("    %6.1f Hz %4.0f ms: pitch windows %d/%d  arrives %5.1f ms  below-the-guitar-note share %3.0f%%\n", n.f, n.len * 1000, h, w, arrive, 100 * lf);
    }
    printf("%-34s notes on pitch %2d/%2d  windows %3d/%3d (%3.0f%%)  arrival mean %5.1f ms worst %5.1f ms  low share %3.0f%%\n", label,
           s.onNote, s.notes, s.hits, s.windows, 100.0 * s.hits / std::max(1, s.windows), s.arriveSum / s.notes, s.arriveMax, 100 * s.lowSum / s.notes);
    return s;
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "line";
    if (mode == "line") {
        double total; auto notes = theLine(&total); auto x = pluckLine(notes, total);
        bool show = getenv("SHOW") != nullptr;
        // controls
        score(x, notes, 1.0, false, "control: dry guitar vs its own note");
        score(x, notes, 0.5, false, "control: dry guitar vs octave down");
        { std::vector<float> c(x.size(), 0.0f);
          for (auto &n : notes) { size_t i0 = (size_t)(n.start * rate); for (size_t i = 0; i < (size_t)(n.len * rate); i++) c[i0 + i] = 0.2f * (float)std::sin(M_PI * n.f * i / rate); }
          score(c, notes, 0.5, false, "control: a sine made an octave down"); }
        for (int mono = 0; mono < 2; mono++) {
            Core e; tune(e); e.root = mono;
            std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = e.process(x[i]);
            score(y, notes, 0.5, show, mono ? "BASS MAKER, ROOT" : "BASS MAKER, ALL NOTES");
            double ri = rmsW(x, 0, x.size()), ro = rmsW(y, 0, y.size()), pk = 0; for (float v : y) pk = std::max(pk, (double)std::fabs(v));
            printf("    level: in %.1f dBFS, out %.1f dBFS, out peak %.2f\n", 20 * std::log10(ri), 20 * std::log10(ro), pk);
            if (argc > 2) { std::string p = argv[2]; p.insert(p.rfind('.'), mono ? "-root" : "-all"); audio::writeWav(p, y, rate); }
        }
        if (argc > 2) { std::string p = argv[2]; p.insert(p.rfind('.'), "-guitar"); audio::writeWav(p, x, rate); }
        return 0;
    }
    if (mode == "attack") {
        // one note after a second of silence, at several pitches: the time the pedal's level first reaches half of
        // its level 150-250 ms into the note. The guitar itself is the control (a few ms).
        printf("   note   | guitar | pedal ALL  | pedal ROOT | ALL, Attack knob 0  | ROOT, Attack knob 0\n");
        for (double f : {E2, A2, D3, G3, B3, E4}) {
            std::vector<Note> ns{{f, 1.0, 0.6}}; auto x = pluckLine(ns, 1.8);
            auto half = [&](const std::vector<float> &y) {
                size_t i0 = rate; const size_t P = (size_t)(0.004 * rate); double ref = rmsW(y, i0 + (size_t)(0.15 * rate), (size_t)(0.1 * rate));
                for (size_t i = i0; i < i0 + rate / 2; i += 24) if (rmsW(y, i, P) >= 0.5 * ref) return 1000.0 * (i - i0 + P / 2) / rate;
                return -1.0; };
            printf(" %6.1f Hz| %5.1f  |", f, half(x));
            for (int v = 0; v < 4; v++) {
                Core e; tune(e); e.root = v & 1; if (v >= 2) e.attack = 0;
                std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = e.process(x[i]);
                printf("   %5.1f ms  |", half(y));
            }
            printf("\n");
        }
        return 0;
    }
    if (mode == "take" && argc >= 3) {
        // a real recording: in each 80 ms window where the GUITAR has one clear note, is the pedal's pitch that note
        // an octave down? Control: the guitar itself scored the same way (must be ~0%), and against its own note (~100%).
        auto w = audio::readWav(argv[2]); std::vector<float> x = w.mono; double from = argc > 3 ? atof(argv[3]) : 0, secs = argc > 4 ? atof(argv[4]) : 30;
        if (w.rate != rate) { std::vector<float> r((size_t)(x.size() * (double)rate / w.rate)); for (size_t i = 0; i < r.size(); i++) { double t = i * (double)w.rate / rate; size_t a = (size_t)t; double f = t - a; r[i] = a + 1 < x.size() ? (float)(x[a] * (1 - f) + x[a + 1] * f) : 0; } x = r; }
        size_t a0 = std::min(x.size(), (size_t)(from * rate)), a1 = std::min(x.size(), a0 + (size_t)(secs * rate)); x = std::vector<float>(x.begin() + a0, x.begin() + a1);
        const int W = (int)(0.080 * rate), hop = W / 2; std::vector<double> f0; double mx = 0;
        for (size_t i = 0; i + 2 * W < x.size(); i += hop) mx = std::max(mx, rmsW(x, i, W));
        int clear = 0; for (size_t i = 0; i + 2 * W < x.size(); i += hop) { double f = rmsW(x, i, W) > 0.08 * mx ? yin(x, i, W, rate, 70, 700, 0.10) : 0; f0.push_back(f); clear += f > 0; }
        printf("%s  %.0f-%.0f s: level %.1f dBFS, windows with one clear guitar note: %d of %zu\n", argv[2] + std::max(0, (int)strlen(argv[2]) - 40), from, from + secs, 20 * std::log10(rmsW(x, 0, x.size()) + 1e-12), clear, f0.size());
        auto rate_ = [&](const std::vector<float> &y, double ratio) { int h = 0, k = 0, n = 0; for (size_t i = 0; i + 2 * W < x.size(); i += hop, k++) { if (f0[k] <= 0) continue; n++; double f = yin(y, i, W, rate, 30, 1000, 0.20); if (f > 0 && std::fabs(f / (f0[k] * ratio) - 1) < 0.04) h++; } return n ? 100.0 * h / n : 0.0; };
        printf("   control, the guitar itself: on its own note %.0f%%, an octave down %.0f%%\n", rate_(x, 1), rate_(x, 0.5));
        for (int root = 0; root < 2; root++) {
            Core e; tune(e); e.root = root; std::vector<float> y(x.size()); double pk = 0; for (size_t i = 0; i < x.size(); i++) { y[i] = e.process(x[i]); pk = std::max(pk, (double)std::fabs(y[i])); }
            printf("   BASS MAKER %-9s: an octave down %.0f%%  (still the guitar's note %.0f%%)  out %.1f dBFS peak %.2f\n", root ? "ROOT" : "ALL NOTES", rate_(y, 0.5), rate_(y, 1), 20 * std::log10(rmsW(y, 0, y.size()) + 1e-12), pk);
            if (argc > 5) { std::string p = argv[5]; p.insert(p.rfind('.'), root ? "-root" : "-all"); audio::writeWav(p, y, rate); }
        }
        if (argc > 5) { std::string p = argv[5]; p.insert(p.rfind('.'), "-guitar"); audio::writeWav(p, x, rate); }
        return 0;
    }
    if (mode == "sines") {
        // the octaver's -1 voice alone on steady tones, 0.5 V: gain against the input, across a guitar's bass range
        double lo = 1e9, hi = 0, sum = 0; int n = 0;
        for (double f = 73.4; f <= 400; f *= std::pow(2.0, 1.0 / 12)) {
            Core e; tune(e); std::vector<double> y(rate);
            double s2, s1, u1, u2;
            for (int i = 0; i < rate; i++) { e.oct.process(0.5 * std::sin(2 * M_PI * f * i / rate), &s2, &s1, &u1, &u2); y[i] = s1; }
            double sn = 0, cs = 0; int m = 0;
            for (int i = rate / 2; i < rate; i++) { double ph = M_PI * f * i / rate; sn += y[i] * std::sin(ph); cs += y[i] * std::cos(ph); m++; }
            double g = 2 * std::hypot(sn, cs) / m / 0.5;
            lo = std::min(lo, g); hi = std::max(hi, g); sum += g; n++;
        }
        printf("-1 voice gain over 73-400 Hz: %.3f..%.3f (ripple %.2f dB), mean %.3f -> octGain should be %.3f\n", lo, hi, 20 * std::log10(hi / lo), sum / n, n / sum);
        return 0;
    }
    if (mode == "chord") {
        struct Ch { const char *name; std::vector<double> f; } chords[] = {
            {"E5 power chord", {82.41, 123.47, 164.81}}, {"A5 power chord", {110.0, 164.81, 220.0}},
            {"open E", {82.41, 123.47, 164.81, 207.65, 246.94, 329.63}}, {"A minor", {110.0, 164.81, 220.0, 261.63, 329.63}},
            {"G", {98.0, 123.47, 146.83, 196.0, 246.94, 392.0}}, {"D", {146.83, 220.0, 293.66, 369.99}}};
        int fails = 0;
        for (auto &ch : chords) {
            std::vector<Note> ns; double t = 0.2; for (double f : ch.f) { ns.push_back({f, t, 1.2}); t += 0.012; }   // a strum, 12 ms a string
            auto x = pluckLine(ns, 1.8);
            for (int mono = 1; mono >= 0; mono--) {
                Core e; tune(e); e.root = mono;
                std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); i++) y[i] = e.process(x[i]);
                const int W = (int)(0.080 * rate); int w = 0, h = 0; double want = ch.f[0] / 2;
                for (size_t i = (size_t)(0.35 * rate); i + W < (size_t)(1.3 * rate); i += W / 2) { double f = yin(y, i, W, rate, 30, 1000, 0.25); w++; if (f > 0 && std::fabs(f / want - 1) < 0.03) h++; }
                bool ok = !mono || 2 * h >= w; if (!ok) fails++;
                printf("%-16s %s: pitch is the root an octave down (%.1f Hz) in %d of %d windows%s\n", ch.name, mono ? "ROOT" : "ALL NOTES", want, h, w, mono ? (ok ? "" : "  FAILED") : "  (not required)");
            }
        }
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    if (mode == "cost") {
        double total; auto notes = theLine(&total); auto x = pluckLine(notes, total);
        for (int mono = 0; mono < 2; mono++) {
            Core e; tune(e); e.root = mono; std::vector<float> y(x.size()); double worst = 0;
            auto t0 = std::chrono::steady_clock::now();
            for (size_t i = 0; i < x.size(); i += 208) {
                auto a = std::chrono::steady_clock::now();
                for (size_t j = i; j < std::min(x.size(), i + 208); j++) y[j] = e.process(x[j]);
                worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
            }
            double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            printf("%s: %zu bands, %.3f of one core, worst 208-sample buffer %.2f ms of its 4.33 ms\n", mono ? "ROOT" : "ALL NOTES", (size_t)e.oct.n(), sec / total, worst);
        }
        return 0;
    }
    if (mode == "render" && argc >= 4) {
        auto w = audio::readWav(argv[2]); std::vector<float> x = w.mono;
        if (w.rate != rate) { std::vector<float> r((size_t)(x.size() * (double)rate / w.rate)); for (size_t i = 0; i < r.size(); i++) { double t = i * (double)w.rate / rate; size_t a = (size_t)t; double f = t - a; r[i] = a + 1 < x.size() ? (float)(x[a] * (1 - f) + x[a + 1] * f) : 0; } x = r; }
        Core e; tune(e); e.root = argc > 4 && !strcmp(argv[4], "root");
        std::vector<float> y(x.size()); double pk = 0; for (size_t i = 0; i < x.size(); i++) { y[i] = e.process(x[i]); pk = std::max(pk, (double)std::fabs(y[i])); }
        audio::writeWav(argv[3], y, rate);
        printf("in %.1f dBFS  out %.1f dBFS  peak %.2f  -> %s\n", 20 * std::log10(rmsW(x, 0, x.size())), 20 * std::log10(rmsW(y, 0, y.size())), pk, argv[3]);
        return 0;
    }
    if (mode == "engine" && argc >= 3) {
        // the suite pedal shape (Engine: the knob table, the footswitch crossfade, reset) against the sound itself (Core):
        //  1. in FL's buffers sliced 2..208, Engine at its defaults = Core with the old plugin's crossfade, sample for sample
        //  2. reset() then the same input again = the first render, bit for bit (control: without reset it differs)
        //  3. switched off: after the 10 ms fade the output is the guitar exactly
        auto w = audio::readWav(argv[2]); std::vector<float> x = w.mono; x.resize(std::min(x.size(), (size_t)(10 * rate)));
        int fails = 0; std::mt19937 rng(7);
        auto render = [&](Engine &e) { std::vector<float> y = x; for (size_t i = 0; i < y.size();) { int n = (int)std::min<size_t>(2 + rng() % 207, y.size() - i); e.process(&y[i], &y[i], n); i += n; } return y; };
        Engine e; e.prepare(rate, 208); std::vector<float> a = render(e);
        Core c; c.prepare(rate); double worst = 0;
        for (size_t i = 0; i < x.size(); i++) { float s = x[i]; float r = (float)(s + 1.0 * (c.process(s) - s)); worst = std::max(worst, (double)std::fabs(r - a[i])); }
        printf("  1. Engine (defaults, buffers 2..208) vs Core + the old crossfade, worst difference   %.1e %s\n", worst, worst == 0 ? "ok" : "FAIL"); fails += worst != 0;
        e.reset(); std::vector<float> b = render(e); double d = 0; for (size_t i = 0; i < x.size(); i++) d = std::max(d, (double)std::fabs(a[i] - b[i]));
        printf("  2. after reset(), the same take again, worst difference                            %.1e %s\n", d, d == 0 ? "ok" : "FAIL"); fails += d != 0;
        std::vector<float> c2 = render(e); double dc = 0; for (size_t i = 0; i < x.size(); i++) dc = std::max(dc, (double)std::fabs(a[i] - c2[i]));
        printf("     control, the take again WITHOUT reset, worst difference                         %.1e %s\n", dc, dc > 0 ? "ok (differs)" : "FAIL (reset proves nothing)"); fails += dc == 0;
        e.set(kbOn, 0); std::vector<float> o = render(e); double off = 0; size_t f10 = (size_t)(0.011 * rate);
        for (size_t i = f10; i < x.size(); i++) off = std::max(off, (double)std::fabs(o[i] - x[i]));
        printf("  3. switched off, after the 10 ms fade, worst difference from the guitar             %.1e %s\n", off, off == 0 ? "ok" : "FAIL"); fails += off != 0;
        printf("%d failed\n", fails); return fails ? 1 : 0;
    }
    printf("basstest line|sines|chord|cost|render|engine\n"); return 2;
}
