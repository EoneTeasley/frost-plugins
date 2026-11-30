// Offline checks for the FROST WATER HARP engine (src/frost_waterharp.hpp). Nothing is played aloud.
//   fwhtest test            every check, each with a control that must read differently
//   fwhtest reel <out.wav>  a listening reel: each starting point, a phrase and a chord, then the window's bow
#include "../src/frost_waterharp.hpp"
#include <Accelerate/Accelerate.h>
#include <cstdio>
#include <string>

static int fails = 0, oks = 0;
static void check(const char *what, bool ok, const std::string &detail = "") {
    printf("%-78s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.c_str()); if (ok) oks++; else fails++;
}
static std::string fmt(const char *f, double a, double b = 0, double c = 0) { char s[200]; snprintf(s, sizeof s, f, a, b, c); return s; }

struct Run {
    fwh::Instrument in; double fs; std::vector<float> L, R;
    explicit Run(double rate = 48000, int frames = 512) : fs(rate) { in.prepare(rate, frames); }
    void set(const float *v) { for (int i = 0; i < fwh::kNumParams; i++) in.p[i] = v[i]; in.knobs(); }
    void go(double sec) {
        int n = (int)(sec * fs); std::vector<float> l(n), r(n);
        for (int o = 0; o < n; o += 256) { int k = std::min(256, n - o); in.process(l.data() + o, r.data() + o, k); }
        L.insert(L.end(), l.begin(), l.end()); R.insert(R.end(), r.begin(), r.end());
    }
};
static double rms(const std::vector<float> &x, double fs, double t0, double t1) {
    size_t a = (size_t)(t0 * fs), b = std::min(x.size(), (size_t)(t1 * fs)); double s = 0;
    for (size_t i = a; i < b; i++) s += (double)x[i] * x[i];
    return b > a ? std::sqrt(s / (b - a)) : 0;
}
static float peak(const std::vector<float> &x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; }
static bool finite(const std::vector<float> &x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
// the pitch of a stretch: autocorrelation searched round the expected period, refined by a parabola
[[maybe_unused]] static double pitch(const std::vector<float> &x, double fs, double t0, double dur, double expect) {
    size_t a = (size_t)(t0 * fs), N = (size_t)(dur * fs);
    if (a + N + fs / 50 > x.size()) return 0;
    int lo = (int)(fs / (expect * 1.25)), hi = (int)(fs / (expect * 0.8)) + 1;
    std::vector<double> c(hi + 2, 0);
    for (int lag = lo - 1; lag <= hi + 1; lag++) { double s = 0; for (size_t i = 0; i < N; i++) s += (double)x[a + i] * x[a + i + lag]; c[lag] = s; }
    int best = lo; for (int lag = lo; lag <= hi; lag++) if (c[lag] > c[best]) best = lag;
    double y0 = c[best - 1], y1 = c[best], y2 = c[best + 1], d = y0 - 2 * y1 + y2;
    double off = d != 0 ? 0.5 * (y0 - y2) / d : 0;
    return fs / (best + off);
}
static double cents(double f, double ref) { return 1200 * std::log2(f / ref); }
// The bowed rod's pitch read off its OWN spectral peak (a Hann-windowed DFT on a half-cent grid within 80 cents of the
// key). Since 2026-11-21 the other rods ring along, strayed off their keys, and the autocorrelation above locks onto
// that cluster when the bow turns round (it read 110 cents of "wander" with no water at all, where nothing bends).
static double specPitch(const std::vector<float> &x, double fs, double t0, double dur, double expect) {
    size_t a = (size_t)(t0 * fs), N = (size_t)(dur * fs);
    if (a + N > x.size()) return 0;
    std::vector<double> w(N); for (size_t i = 0; i < N; i++) w[i] = x[a + i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)));
    double best = -1, bestF = expect;
    for (double c = -80; c <= 80; c += 0.5) {
        double f = expect * std::pow(2.0, c / 1200), re = 0, im = 0, dw = 2 * M_PI * f / fs, cr = std::cos(dw), ci = std::sin(dw), pr = 1, pi = 0;
        for (size_t i = 0; i < N; i++) { re += w[i] * pr; im -= w[i] * pi; double t = pr * cr - pi * ci; pi = pr * ci + pi * cr; pr = t; }
        double m = re * re + im * im; if (m > best) { best = m; bestF = f; }
    }
    return bestF;
}
// the level of one frequency band (the bowed rod's own note) in a stretch, Goertzel
static double bandLevel(const std::vector<float> &x, double fs, double t0, double t1, double f) {
    size_t a = (size_t)(t0 * fs), b = std::min(x.size(), (size_t)(t1 * fs)); double k = 2 * std::cos(2 * M_PI * f / fs), s1 = 0, s2 = 0;
    for (size_t i = a; i < b; i++) { double s = x[i] + k * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2));
}
struct Spec { std::vector<double> p; double df;
    double near(double f, double cents) const { if (f > 23000) return 1e-30; int a = (int)(f * std::pow(2, -cents / 1200) / df), b = (int)(f * std::pow(2, cents / 1200) / df) + 1; double m = 0; for (int k = std::max(1, a); k <= b && k < (int)p.size(); k++) m = std::max(m, p[k]); return m + 1e-30; } };
// averaged power spectrum, 8192-point Hann windows half overlapped
static Spec spectrum(const std::vector<float> &x, int o, int N) {
    const int F = 8192; Spec s; s.p.assign(F / 2, 0); s.df = 48000.0 / F; int cnt = 0;
    FFTSetup st = vDSP_create_fftsetup(13, kFFTRadix2); std::vector<float> re(F / 2), im(F / 2), buf(F);
    for (int a = o; a + F <= o + N && a + F <= (int)x.size(); a += F / 2) {
        for (int i = 0; i < F; i++) buf[i] = x[a + i] * (float)(0.5 - 0.5 * std::cos(2 * M_PI * i / (F - 1)));
        DSPSplitComplex z{re.data(), im.data()}; vDSP_ctoz((DSPComplex *)buf.data(), 2, &z, 1, F / 2); vDSP_fft_zrip(st, &z, 1, 13, FFT_FORWARD);
        for (int k = 1; k < F / 2; k++) s.p[k] += re[k] * re[k] + im[k] * im[k]; cnt++;
    }
    for (auto &m : s.p) m /= std::max(1, cnt); vDSP_destroy_fftsetup(st); return s;
}
static void dry(float *v) { fwh::defaults(v); v[fwh::kWater] = 0; v[fwh::kSlosh] = 0; v[fwh::kSpace] = 0; }

static void writeWav(const char *path, const std::vector<float> &L, const std::vector<float> &R, int fs) {
    FILE *f = fopen(path, "wb"); if (!f) { printf("cannot write %s\n", path); return; }
    uint32_t n = (uint32_t)L.size(), data = n * 4, riff = 36 + data; uint16_t ch = 2, bits = 16, fmtTag = 1, align = 4; uint32_t rate = fs, bps = fs * 4, sz16 = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sz16, 4, 1, f); fwrite(&fmtTag, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f); fwrite(&bps, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (uint32_t i = 0; i < n; i++) { int16_t a = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, L[i])) * 32767), b = (int16_t)std::lround(std::max(-1.0f, std::min(1.0f, R[i])) * 32767); fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f); }
    fclose(f); printf("wrote %s (%.1f s)\n", path, n / (double)fs);
}

static int test() {
    float v[fwh::kNumParams];
    // 1. every rod sings in tune with no water (the control: the same check against a semitone off must fail)
    {
        double worst = 0; int worstNote = 0; bool control = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int note = fwh::kLowNote; note < fwh::kLowNote + fwh::kRods; note += (fs == 48000 ? 1 : 6)) {
            Run r(fs); dry(v); r.set(v); r.in.forestOn = false; r.in.noteOn(note, 0.7f); r.go(1.6);   // the bowed rod alone: see check 14
            double f = specPitch(r.L, fs, 1.0, 0.4, fwh::noteHz(note)), c = std::fabs(cents(f, fwh::noteHz(note)));
            if (c > worst || !std::isfinite(c)) { worst = std::isfinite(c) ? c : 999; worstNote = note; }
        }
        check("1  every rod bowed with no water sings its key (3 rates), within 8 cents", worst < 8, fmt("worst %.2f cents at note %.0f", worst, worstNote));
        { Run c(48000); dry(v); c.set(v); c.in.forestOn = false; c.in.noteOn(61, 0.7f); c.go(1.6);                 // a rod a semitone up, read as C4: the reader must say it is off
              double off = cents(specPitch(c.L, 48000, 1.0, 0.4, fwh::noteHz(60)), fwh::noteHz(60)); control = std::fabs(off) > 8;
              check("1c control: the C#4 rod read as C4 is over 8 cents off (the reader can fail)", control, fmt("%.1f cents", off)); }
    }
    // 2. a held bow keeps singing; the bow lifted, it rings out over RING and goes quiet
    {
        Run r; dry(v); r.set(v); r.in.noteOn(60, 0.7f); r.go(3.0); r.in.noteOff(60); r.go(16);
        double a = rms(r.L, 48000, 0.8, 1.2), b = rms(r.L, 48000, 2.6, 3.0), tail = rms(r.L, 48000, 18.5, 19.0);
        check("2  a held bow sustains (level at 3 s within 6 dB of 1 s)", a > 1e-3 && b > a * 0.5, fmt("1 s %.4f, 3 s %.4f", a, b));
        check("2b the bow lifted, it dies away (60 dB down 16 s later)", tail < a * 0.001, fmt("tail %.6f", tail));
        Run q; dry(v); q.set(v); q.go(2);
        check("2c control: no key, silence", rms(q.L, 48000, 0, 2) < 1e-6, fmt("%.8f", rms(q.L, 48000, 0, 2)));
    }
    // 3. RING: a longer ring holds the tail longer
    {
        double t[2];
        for (int k = 0; k < 2; k++) { Run r; dry(v); v[fwh::kRing] = k ? 1.0f : 0.0f; r.set(v); r.in.noteOn(64, 0.7f); r.go(2); r.in.noteOff(64); r.go(3); t[k] = rms(r.L, 48000, 4.0, 4.5) / rms(r.L, 48000, 1.2, 1.8); }
        check("3  RING up = more of the rod left 2 s after the bow lifts", t[1] > t[0] * 4, fmt("ring 0: %.4f, ring 1: %.4f", t[0], t[1]));
    }
    // 4. WATER bends the pitch as it sloshes; with no water it does not (the control)
    {
        double spread[2];
        for (int k = 0; k < 2; k++) {
            Run r; dry(v); v[fwh::kWater] = k ? 1.0f : 0.0f; v[fwh::kSlosh] = 0.6f; r.set(v); r.in.forestOn = false; r.in.noteOn(64, 0.7f); r.go(8);
            double lo = 1e9, hi = -1e9;
            for (double t = 1.0; t < 7.5; t += 0.25) { double c = cents(specPitch(r.L, 48000, t, 0.25, fwh::noteHz(64)), fwh::noteHz(64)); lo = std::min(lo, c); hi = std::max(hi, c); }
            spread[k] = hi - lo;
        }
        check("4  WATER full: the pitch rolls with the water (over 25 cents)", spread[1] > 25, fmt("%.1f cents", spread[1]));
        // under 20 cents: a bowed rod in still water drifts a little as the bow turns (his still sample: 12.7-17.4 cents)
        check("4c control: no water, the pitch holds (under 20 cents; his still sample drifts 13-17)", spread[0] < 20, fmt("%.1f cents", spread[0]));
    }
    // 5. ANGLE (the mod wheel): the bow's tilt picks the sound (owner, 2026-11-22: "you should be able to angle the bow and
    // depending on the angle makes different sounds like the squeal the foghorn and others"). Each way of bowing must
    // make what its name says, read against SING by the same reader; the wheel at rest must leave SING alone.
    {
        struct Read { double db, centroid, below400, half, top; };
        auto readAngle = [&](int note, float ang, bool forest, bool wheel) {
            Run r; fwh::defaults(v); fwh::applyPreset(0, v); if (!wheel) v[fwh::kAngle] = ang; r.set(v); r.in.forestOn = forest;
            if (wheel) r.in.modWheel(ang);
            r.in.noteOn(note, 0.7f); r.go(8);
            Spec s = spectrum(r.L, 2 * 48000, 6 * 48000);
            double tot = 0, cen = 0, low = 0; int kb = 1;
            for (size_t k = 1; k < s.p.size(); k++) { tot += s.p[k]; cen += s.p[k] * k * s.df; if (k * s.df < 400) low += s.p[k]; if (s.p[k] > s.p[kb]) kb = (int)k; }
            const double f0 = fwh::noteHz(note);
            return Read{10 * std::log10(rms(r.L, 48000, 2, 8) * rms(r.L, 48000, 2, 8) + 1e-20), cen / tot, low / tot,
                        10 * std::log10(s.near(f0 * 0.5, 40) / s.near(f0, 60)), kb * s.df / f0};
        };
        Read sing = readAngle(40, 0.0f, true, false), fog = readAngle(40, 0.25f, true, false);
        check("5  FOGHORN (wheel 1/4): a low key drops lower and darker than SING (centroid under 0.75x, 90%+ under 400 Hz)",
              fog.centroid < 0.75 * sing.centroid && fog.below400 > 0.9, fmt("centroid %.0f vs SING %.0f Hz, %.0f%% under 400 Hz", fog.centroid, sing.centroid, 100 * fog.below400));
        Read sing48 = readAngle(48, 0.0f, true, false), groan = readAngle(48, 0.5f, true, false);
        check("5b GROAN (wheel 1/2): an octave-down growl 20 dB over SING's (which has none)", groan.half > sing48.half + 20,
              fmt("octave down %.1f vs SING %.1f dB under the note", groan.half, sing48.half));
        Read ghost = readAngle(48, 0.75f, false, false), squeal = readAngle(48, 1.0f, false, false), plain = readAngle(48, 0.0f, false, false);
        check("5c GHOST (wheel 3/4): the bowed rod's loudest line is its hollow 6.27x overtone", std::fabs(ghost.top / 6.267 - 1) < 0.03, fmt("loudest at %.2fx the note", ghost.top));
        check("5d SQUEAL (wheel full): the bowed rod's loudest line is its 17.5x mode", std::fabs(squeal.top / 17.55 - 1) < 0.04, fmt("loudest at %.2fx the note", squeal.top));
        check("5e control: SING's loudest line on the bowed rod alone is the note itself (the reader can tell)", std::fabs(plain.top - 1) < 0.03, fmt("loudest at %.2fx", plain.top));
        Read sq60 = readAngle(60, 1.0f, true, false);
        check("5f SQUEAL with every rod ringing along (key 60): the squeal is still the loudest line", sq60.top > 15, fmt("loudest at %.2fx the note", sq60.top));
        Read lv[5]; double lo = 1e9, hi = -1e9; for (int i = 0; i < 5; i++) { lv[i] = readAngle(48, i * 0.25f, false, false); lo = std::min(lo, lv[i].db); hi = std::max(hi, lv[i].db); }
        check("5g on the bowed rod alone, all five ways of bowing within 3 dB of each other", hi - lo < 3, fmt("%.1f to %.1f dB", lo, hi));
        Read byWheel = readAngle(48, 0.25f, true, true), byKnob = readAngle(48, 0.25f, true, false);
        check("5h the mod wheel and the Angle setting make the same sound", std::fabs(byWheel.centroid - byKnob.centroid) < 0.02 * byKnob.centroid && std::fabs(byWheel.db - byKnob.db) < 0.3,
              fmt("centroid %.0f vs %.0f Hz", byWheel.centroid, byKnob.centroid));
        // sweeping the wheel all the way and back on a held chord: nothing breaks, nothing jumps
        Run r; fwh::defaults(v); fwh::applyPreset(3, v); r.set(v); r.in.noteOn(40, 0.9f); r.in.noteOn(47, 0.8f); r.in.noteOn(60, 0.8f);
        for (int k = 0; k <= 200; k++) { r.in.modWheel(k <= 100 ? k / 100.0f : (200 - k) / 100.0f); r.go(0.03); }
        r.go(1); float jump = 0; for (size_t i = 1; i < r.L.size(); i++) jump = std::max(jump, std::fabs(r.L[i] - r.L[i - 1]));
        check("5i STORM chord, wheel swept up and down in 6 s: finite, under full scale, no sample-to-sample jump over 0.5",
              finite(r.L) && finite(r.R) && peak(r.L) <= 1.0f && jump < 0.5f, fmt("peak %.3f, biggest step %.3f", peak(r.L), jump));
    }
    // 6. TURN pans: a rod on the left side moves to the right when the harp turns half round
    {
        double side[2];
        for (int k = 0; k < 2; k++) {
            Run r; dry(v); v[fwh::kTurn] = k ? 0.5f : 0.0f; r.set(v);
            for (int i = 0; i < 40; i++) r.go(0.01);           // let the turn arrive before the note
            r.in.noteOn(fwh::kLowNote + 9, 0.7f); r.go(1.5);     // rod 9: about a quarter of the way round
            side[k] = bandLevel(r.R, 48000, 0.8, 1.4, fwh::noteHz(fwh::kLowNote + 9)) / bandLevel(r.L, 48000, 0.8, 1.4, fwh::noteHz(fwh::kLowNote + 9));
        }
        check("6  TURN half round puts the rod on the other side", (side[0] - 1) * (side[1] - 1) < 0 && std::fabs(std::log(side[0] / side[1])) > 1.5, fmt("R/L %.2f -> %.2f", side[0], side[1]));
    }
    // 7. the window's bow: drawn fast it sings, held still it does not
    {
        Run a; dry(v); a.set(v); a.in.mouseBow(12, 0.8f); a.go(1.5);
        Run b; dry(v); b.set(v); b.in.mouseBow(12, 0.0f); b.go(1.5);
        double fa = specPitch(a.L, 48000, 1.0, 0.5, fwh::noteHz(fwh::kLowNote + 12));   // its own peak (see specPitch)
        check("7  the window's bow drawn across rod 12 makes it sing its note", rms(a.L, 48000, 1, 1.5) > 1e-3 && std::fabs(cents(fa, fwh::noteHz(60))) < 8, fmt("level %.4f, %.1f cents", rms(a.L, 48000, 1, 1.5), cents(fa, fwh::noteHz(60))));
        check("7c control: the bow resting on it, not moving: no sound", rms(b.L, 48000, 0, 1.5) < 1e-5, fmt("%.7f", rms(b.L, 48000, 0, 1.5)));
        a.in.mouseBow(-1, 0); a.go(14);
        check("7b the bow lifted off, the rod rings out and stops", rms(a.L, 48000, 14.5, 15.5) < 1e-4);
    }
    // 8. velocity = how hard the bow presses: the sound changes (brightness: share of energy above 2 kHz)
    {
        auto bright = [&](float vel) {
            Run r; dry(v); r.set(v); r.in.noteOn(57, vel); r.go(1.5);
            double e = 0, h = 0; std::vector<float> &x = r.L;
            for (size_t i = 48000; i < x.size(); i++) { e += (double)x[i] * x[i]; double d = i ? x[i] - x[i - 1] : 0; h += d * d; }
            return h / std::max(1e-12, e);
        };
        double s = bright(0.15f), hard = bright(1.0f);
        check("8  velocity changes the bowing (soft vs hard differ by over 20%)", std::fabs(hard / s - 1) > 0.2, fmt("edge %.4g vs %.4g", s, hard));
    }
    // 9. never too loud, never broken: every starting point, a six-rod chord at full velocity, extremes too
    {
        float worst = 0; bool fin = true; double hitShare = 0; int hitAt = -1;
        for (int pi = 0; pi < fwh::kNumPresets + 2; pi++) {
            Run r; fwh::defaults(v);
            if (pi < fwh::kNumPresets) fwh::applyPreset(pi, v);
            else for (int k = 0; k < fwh::kNumParams; k++) v[k] = pi == fwh::kNumPresets ? 1.0f : 0.0f;
            if (pi >= fwh::kNumPresets) v[fwh::kVolume] = std::max(v[fwh::kVolume], 0.75f);   // a starting point plays at its own volume
            r.set(v);
            for (int k = 0; k < 6; k++) r.in.noteOn(48 + k * 5, 1.0f);
            r.in.modWheel(1); r.go(4); for (int k = 0; k < 6; k++) r.in.noteOff(48 + k * 5); r.in.modWheel(0); r.go(3);
            fin = fin && finite(r.L) && finite(r.R); worst = std::max({worst, peak(r.L), peak(r.R)});
            double share = r.in.ceilingHits / (double)r.L.size();
            if (pi < fwh::kNumPresets && share > hitShare) { hitShare = share; hitAt = pi; }
            printf("     %-12s peak %.3f, ceiling bent %.2f%% of it\n", pi < fwh::kNumPresets ? fwh::presetName(pi) : pi == fwh::kNumPresets ? "ALL MAX" : "ALL MIN", std::max(peak(r.L), peak(r.R)), 100 * share);
        }
        check("9  every starting point + all-max + all-min, a six-rod chord: finite, under full scale", fin && worst <= 1.0f, fmt("peak %.3f", worst));
        check("9b the starting points' chords barely touch the ceiling (under 1% of samples)", hitShare < 0.01, fmt("worst %.2f%% (%.0f)", 100 * hitShare, hitAt));
    }
    // 10. one bowed note at the defaults is a healthy level (not a whisper)
    {
        Run r; fwh::defaults(v); r.set(v); r.in.noteOn(60, 0.8f); r.go(2);
        double l = rms(r.L, 48000, 1, 2);
        check("10 one bowed note at the defaults sits between -30 and -8 dBFS", l > 0.0316 && l < 0.4, fmt("%.1f dBFS", 20 * std::log10(l + 1e-12)));
    }
    // 11. retriggering, stealing: 30 quick notes over 14 voices never break
    {
        Run r; fwh::defaults(v); r.set(v); bool fin = true;
        for (int k = 0; k < 30; k++) { r.in.noteOn(40 + (k * 7) % 50, (k % 5) / 5.0f + 0.2f); r.go(0.05); if (k % 3 == 0) r.in.noteOff(40 + ((k - 1) * 7) % 50); }
        r.in.wheel(1); r.go(1); r.in.wheel(-1); r.go(1); r.in.allOff(); r.go(2);
        fin = finite(r.L) && peak(r.L) <= 1.0f;
        check("11 30 quick keys over 14 voices, wheel both ways, all off: finite, in range", fin, fmt("peak %.3f", peak(r.L)));
    }
    // 12. the starting points are found again from the knobs (the window marks the right moon)
    {
        bool ok = true; for (int i = 0; i < fwh::kNumPresets; i++) { fwh::defaults(v); fwh::applyPreset(i, v); v[fwh::kTurn] = 0.3f; if (fwh::matchingPreset(v) != i) ok = false; }
        fwh::defaults(v); fwh::applyPreset(2, v); v[fwh::kBow] += 0.1f;
        check("12 each starting point is recognised from its knobs; a moved knob is none", ok && fwh::matchingPreset(v) == -1);
    }
    // 13. every starting point sings with a soft key and with a slow window bow (a heavy bow must still catch a slow one)
    {
        double worst = 1; const char *at = "";
        for (int pi = 0; pi < fwh::kNumPresets; pi++) for (int how = 0; how < 2; how++) {
            Run r; fwh::defaults(v); fwh::applyPreset(pi, v); r.set(v);
            if (how == 0) r.in.noteOn(55, 0.3f); else r.in.mouseBow(7, 0.25f);
            r.go(2.0);
            double l = rms(r.L, 48000, 1.2, 2.0); if (l < worst) { worst = l; at = fwh::presetName(pi); }
        }
        check("13 every starting point sings with a soft key (0.3) and a slow window bow (0.25)", worst > 0.01, fmt("quietest %.1f dBFS", 20 * std::log10(worst + 1e-12)) + " in " + at);
    }
    // 14-17: the haunting part, measured against his own waterphone samples (FL Samples/Scary/waterharp_sustain_18_07.wav,
    // waterharp_fx_full_2-note_22.wav) and the Waters-Hubbert demo, 2026-11-21. Before this the plugin made one lone tone
    // (one peak within 40 dB), wandered 25-36 cents and swung 3 dB while bowed.
    {
        // 14. with every rod ringing along, the key bowed is still the loudest thing within a semitone of it
        bool ok = true; std::string d;
        for (int note : {50, 60, 72}) {
            Run r; dry(v); r.set(v); r.in.noteOn(note, 0.7f); r.go(2.5);
            double k = bandLevel(r.L, 48000, 1.0, 2.5, fwh::noteHz(note)), worst = 0;
            for (double c : {-100.0, -50.0, 50.0, 100.0}) worst = std::max(worst, bandLevel(r.L, 48000, 1.0, 2.5, fwh::noteHz(note) * std::pow(2.0, c / 1200)));
            if (!(k > worst)) ok = false; d += fmt("%.0f: key %.1f dB over its neighbours  ", note, 20 * std::log10(k / std::max(1e-12, worst)));
        }
        check("14 the rods ringing along never drown the key bowed (C3/C4/C5, within a semitone)", ok, d);
        Run c; dry(v); c.set(v); c.in.noteOn(61, 0.7f); c.go(2.5);
        double k = bandLevel(c.L, 48000, 1.0, 2.5, fwh::noteHz(60)), up = bandLevel(c.L, 48000, 1.0, 2.5, fwh::noteHz(61));
        check("14c control: bow C#4 and ask about C4: C4 is not the loudest", !(k > up), fmt("C4 %.1f dB vs C#4", 20 * std::log10(k / std::max(1e-12, up))));
    }
    {
        // 15. the forest: many rods sounding at once (his sample: 10 peaks within 24 dB of the loudest)
        auto peaks = [&](bool forest) {
            Run r; fwh::defaults(v); r.set(v); r.in.forestOn = forest; r.in.noteOn(72, 0.8f); r.go(4.0);
            const int N = 8192; std::vector<double> avg(N / 2, 0);
            for (double t = 1.0; t + N / 48000.0 < 4.0; t += 0.1) {
                size_t a = (size_t)(t * 48000); std::vector<double> re(N), im(N, 0);
                for (int i = 0; i < N; i++) re[i] = r.L[a + i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)));
                for (int i = 1, j = 0; i < N; i++) { int b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
                for (int len = 2; len <= N; len <<= 1) { double ang = -2 * M_PI / len;
                    for (int i = 0; i < N; i += len) for (int j = 0; j < len / 2; j++) { double wr = std::cos(ang * j), wi = std::sin(ang * j);
                        double ur = re[i + j], ui = im[i + j], vr = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi, vi = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
                        re[i + j] = ur + vr; im[i + j] = ui + vi; re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi; } }
                for (int i = 0; i < N / 2; i++) avg[i] += std::hypot(re[i], im[i]);
            }
            double top = *std::max_element(avg.begin(), avg.end()); int n = 0;
            for (int i = 12; i < N / 2 - 2; i++) if (avg[i] > top * 0.063 && avg[i] >= *std::max_element(avg.begin() + i - 2, avg.begin() + i + 3)) n++;
            return n;
        };
        int on = peaks(true), off = peaks(false);
        check("15 THE WAIL, one key held: 8 or more peaks within 24 dB of the loudest (his sample: 10)", on >= 8, fmt("%.0f peaks", on));
        check("15c control: the rods ringing along switched off, fewer than 5", off < 5, fmt("%.0f peaks", off));
    }
    {
        // 16. the moan: at THE WAIL the bowed rod's pitch rolls over 60 cents (the demo: 96-470 cents in 5 s)
        // (20 s: over 8 s it read 54-81 cents by chance of where the ripples fell, 87-138 over 20 at every PACE)
        Run r; fwh::defaults(v); r.set(v); r.in.forestOn = false; r.in.noteOn(64, 0.7f); r.go(20);
        double lo = 1e9, hi = -1e9;
        for (double t = 1.0; t < 19.5; t += 0.25) { double c = cents(specPitch(r.L, 48000, t, 0.25, fwh::noteHz(64)), fwh::noteHz(64)); lo = std::min(lo, c); hi = std::max(hi, c); }
        check("16 THE WAIL: a held rod moans over 60 cents as the water rolls (no water holds: check 4c)", hi - lo > 60, fmt("%.1f cents", hi - lo));
        // 17. the swells: the bow turning round at each end makes a held key rise and sink (his sample swings 11-14 dB)
        auto swing = [&](bool key) {
            std::vector<float> x;
            if (key) { Run q; fwh::defaults(v); q.set(v); q.in.noteOn(64, 0.7f); q.go(8); x = q.L; }
            else { x.resize(48000 * 8); for (size_t i = 0; i < x.size(); i++) x[i] = 0.1f * (float)std::sin(2 * M_PI * 329.63 * i / 48000.0); }
            double a = 1e9, b = 0; for (double t = 1.0; t < 7.8; t += 0.1) { double l = rms(x, 48000, t, t + 0.1); a = std::min(a, l); b = std::max(b, l); }
            return 20 * std::log10(b / std::max(1e-12, a));
        };
        double s = swing(true), m = swing(false);
        check("17 a held key swells and sinks (over 6 dB; his sample swings 11-14)", s > 6, fmt("%.1f dB", s));
        check("17c control: the same reader on a steady tone reads under 1 dB", m < 1, fmt("%.2f dB", m));
    }
    // 18-21: the four knobs he asked for (2026-11-21), each must change what it says it changes
    {
        // 18. STROKES: the pace of a held key's bow. Count the turns (the level dropping 8 dB under the stroke's peak)
        auto turns = [&](float s) {
            Run r; dry(v); v[fwh::kRim] = 0; v[fwh::kStrokes] = s; r.set(v); r.in.noteOn(60, 0.7f); r.go(14);
            int n = 0; bool low = false; double top = 0;
            for (double t = 1.0; t < 13.9; t += 0.02) {
                double l = rms(r.L, 48000, t, t + 0.02); top = std::max(top * 0.999, l);
                if (!low && l < top * 0.4) { n++; low = true; } else if (low && l > top * 0.7) low = false;
            }
            return n;
        };
        int t0 = turns(0.0f), tSlow = turns(0.3f), tFast = turns(1.0f);
        // (2026-11-22: PACE runs 8 s down to 0.14 s a stroke, was 12 s to 1 s: 0.3 is 2.4 s, the top about 7 a second)
        check("18 PACE: all the way down a held key never turns; 0.3 turns 3-8 times in 13 s; the top about 7 times a second",
              t0 == 0 && tSlow >= 3 && tSlow <= 8 && tFast >= 60, fmt("turns: %.0f / %.0f / %.0f", t0, tSlow, tFast));
    }
    {
        // 18b. PACE is the speed of the whole held key, not only the bow (2026-11-21, "the speed control thing does not work":
        // a held low key pulsed 3.18 times a second at every setting, the water's ripples and the high rods' twin beats).
        // The level of key 48 in 50 ms frames; the strongest rate it swings at, 0.05-6 a second.
        auto rateOf = [&](const std::vector<float> &L, double t0, double t1) {
            std::vector<double> db; const int hop = 2400;
            for (int o = (int)(t0 * 48000); o + hop <= (int)(t1 * 48000) && o + hop <= (int)L.size(); o += hop) {
                double e = 0; for (int i = o; i < o + hop; i++) e += L[i] * L[i]; db.push_back(10 * std::log10(e / hop + 1e-20)); }
            double mean = 0; for (double d : db) mean += d; mean /= db.size();
            const int N = (int)db.size(); double best = 0, bestF = 0;
            for (double f = 0.05; f <= 6.0; f += 0.01) {
                double re = 0, im = 0;
                for (int i = 0; i < N; i++) { double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)); re += w * (db[i] - mean) * std::cos(2 * M_PI * f * i / 20.0); im += w * (db[i] - mean) * std::sin(2 * M_PI * f * i / 20.0); }
                double a = re * re + im * im; if (a > best) { best = a; bestF = f; }
            }
            return bestF;
        };
        auto paceRate = [&](float s) { Run r; fwh::defaults(v); v[fwh::kStrokes] = s; r.set(v); r.in.noteOn(48, 0.7f); r.go(40); return rateOf(r.L, 3, 40); };
        double slow = paceRate(0.0f), mid = paceRate(0.3f), quick = paceRate(0.7f);
        check("18b PACE: a held low key's pulse follows the knob (down under 1 a second, 0.7 over 2; it sat at 3.18 at every setting)",
              slow < 1.0 && quick > 2.0, fmt("%.2f / %.2f / %.2f a second", slow, mid, quick));
        { std::vector<float> t(48000 * 20); for (size_t i = 0; i < t.size(); i++) t[i] = (float)((1 + 0.5 * std::sin(2 * M_PI * 1.5 * i / 48000.0)) * std::sin(2 * M_PI * 220 * i / 48000.0));
          double f = rateOf(t, 1, 20);
          check("18bc control: the same reader on a tone swelling 1.5 times a second reads 1.5", std::fabs(f - 1.5) < 0.1, fmt("%.2f a second", f)); }
        // 18c. turning PACE while a key is held answers at once (it kept the old stroke's length: up to 14 s of nothing)
        auto turnsAfter = [&](bool move) {
            Run r; dry(v); v[fwh::kRim] = 0; v[fwh::kStrokes] = 0.05f; r.set(v); r.in.noteOn(60, 0.7f); r.go(3);
            if (move) { v[fwh::kStrokes] = 1.0f; r.set(v); }
            r.go(9);
            int n = 0; bool low = false; double top = 0;
            for (double t = 4.0; t < 11.9; t += 0.02) {
                double l = rms(r.L, 48000, t, t + 0.02); top = std::max(top * 0.999, l);
                if (!low && l < top * 0.4) { n++; low = true; } else if (low && l > top * 0.7) low = false;
            }
            return n;
        };
        int moved = turnsAfter(true), still = turnsAfter(false);
        check("18c PACE turned up mid-note: the bow turns within the next 8 s at least 20 times (control: left slow, 2 or fewer)",
              moved >= 20 && still <= 2, fmt("turns: %.0f moved, %.0f left", moved, still));
        // 18d. PACE goes from slow to fast and you can HEAR it (2026-11-22, "it should go from slow to fast im not sure what it
        // even does now"): it went 12 s to 1 s a stroke and the level of a held key swung the same ~6 dB at every setting,
        // because the rods ringing along are ~11 dB louder than the bowed rod and rang straight through every turn. Now a
        // stroke lasts 8 s to 0.14 s and each one is a swell of the whole harp. Key 48, rods ringing along on, the level in
        // 10 ms frames: its strongest swing (0.1-12 a second) must be the stroke rate, the swells 6 dB deep or more, and the
        // loudness within 3 dB of a steady bow.
        auto swing = [&](float s, double *rate, double *depth, double *mean) {
            Run r; fwh::defaults(v); v[fwh::kStrokes] = s; r.set(v); r.in.noteOn(48, 0.7f); r.go(19);
            std::vector<double> db; const int hop = 480;
            for (int o = 3 * 48000; o + hop <= (int)r.L.size(); o += hop) { double e = 0; for (int i = o; i < o + hop; i++) e += 0.5 * (r.L[i] * r.L[i] + r.R[i] * r.R[i]); db.push_back(10 * std::log10(e / hop + 1e-20)); }
            double mu = 0; for (double d : db) mu += d; mu /= db.size();
            const int N = (int)db.size(); double best = 0, bestF = 0;
            for (double f = 0.1; f <= 12.0; f += 0.02) {
                double re = 0, im = 0;
                for (int i = 0; i < N; i++) { double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)); re += w * (db[i] - mu) * std::cos(2 * M_PI * f * i / 100.0); im += w * (db[i] - mu) * std::sin(2 * M_PI * f * i / 100.0); }
                double a = re * re + im * im; if (a > best) { best = a; bestF = f; }
            }
            std::vector<double> so = db; std::sort(so.begin(), so.end());
            *rate = bestF; *depth = so[(size_t)(0.9 * so.size())] - so[(size_t)(0.1 * so.size())]; *mean = mu;
        };
        double r0, d0, m0; swing(0.0f, &r0, &d0, &m0);
        bool ok = true; std::string got = fmt("steady bow %.1f dB deep;", d0);
        for (float s : {0.3f, 0.7f, 1.0f}) {
            double r, d, m; swing(s, &r, &d, &m); const double want = 1.0 / fwh::strokeSeconds(s);
            ok = ok && std::fabs(r / want - 1) < 0.2 && d >= 6.0 && std::fabs(m - m0) < 3.0;
            got += fmt(" %.1f: %.2f/s", s, r) + fmt(" (strokes %.2f/s) %.1f dB deep", want, d) + fmt(" %+.1f dB;", m - m0);
        }
        check("18d PACE slow to fast: a held key swells once a stroke, 0.4 a second at 0.3 up to 7 at the top, 6 dB deep or more, as loud as a steady bow (control: PACE 0 under 6 dB)",
              ok && d0 < 6.0, got);
    }
    {
        // 19. RIM: how many other rods ring along (peaks within 24 dB, as check 15)
        auto rimPeaks = [&](float rim) {
            Run r; fwh::defaults(v); v[fwh::kRim] = rim; r.set(v); r.in.noteOn(72, 0.8f); r.go(3.0);
            int n = 0; double top = 0; std::vector<double> lv;
            for (double c = -2400; c <= 3600; c += 25) lv.push_back(bandLevel(r.L, 48000, 1.0, 3.0, fwh::noteHz(72) * std::pow(2.0, c / 1200)));
            for (double x : lv) top = std::max(top, x);
            for (size_t i = 1; i + 1 < lv.size(); i++) if (lv[i] > top * 0.063 && lv[i] >= lv[i - 1] && lv[i] >= lv[i + 1]) n++;
            return n;
        };
        int r0 = rimPeaks(0.0f), r5 = rimPeaks(0.5f), r1 = rimPeaks(1.0f);
        check("19 RIM: 0 = the bowed rod alone, up = more rods ring along", r0 < r5 && r5 <= r1 && r0 <= 4, fmt("lines: %.0f / %.0f / %.0f", r0, r5, r1));
    }
    {
        // 20. WOBBLE: how far the water's ripples wobble a held rod (water full, still bowl so only the ripples move it)
        auto wob = [&](float w) {
            Run r; dry(v); v[fwh::kWater] = 1; v[fwh::kSlosh] = 0.5f; v[fwh::kWobble] = w; v[fwh::kRim] = 0; v[fwh::kStrokes] = 0; r.set(v);
            r.in.noteOn(64, 0.7f); r.go(7);
            double sum = 0; int k = 0; double prev = 0;
            for (double t = 1.0; t < 6.8; t += 0.1) { double c = cents(specPitch(r.L, 48000, t, 0.15, fwh::noteHz(64)), fwh::noteHz(64)); if (k) sum += std::fabs(c - prev); prev = c; k++; }
            return sum / (k - 1) * 10;    // cents per second of wobble
        };
        double w0 = wob(0), w5 = wob(0.5f), w1 = wob(1);
        check("20 WOBBLE: 0 = only the slow lean, up = the pitch wobbles further (how FAST is PACE)", w0 < w5 && w5 < w1 && w1 > w0 * 2, fmt("%.0f / %.0f / %.0f cents a second", w0, w5, w1));
    }
    {
        // 21. GRIT: hiss is spread over every frequency, so it is read as the share of the sound above 6 kHz (a C4 rod
        // alone has almost nothing up there); narrow probes between the lines could not see it (they read 0.3 dB apart)
        auto hiss = [&](float g) {
            Run r; dry(v); v[fwh::kGrit] = g; v[fwh::kRim] = 0; v[fwh::kStrokes] = 0; r.set(v); r.in.noteOn(60, 0.7f); r.go(3);
            const double w = 2 * M_PI * 6000 / 48000, al = std::sin(w) / (2 * 0.7071), c = std::cos(w), a0 = 1 + al;
            const double b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, b2 = (1 + c) / 2 / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0, hi = 0, all = 0;
            for (size_t i = 0; i < r.L.size(); i++) {
                double x = r.L[i], y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y;
                if (i >= 48000) { hi += y * y; all += x * x; }
            }
            return 10 * std::log10(hi / std::max(1e-20, all));
        };
        double g0 = hiss(0), g5 = hiss(0.5f), g1 = hiss(1);
        check("21 GRIT: 0 = glassy (least hiss between the notes), up = scratchier", g0 < g5 && g5 < g1 && g1 - g0 > 6, fmt("above 6 kHz: %.1f / %.1f / %.1f dB of the whole", g0, g5, g1));
    }
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}

static void reel(const char *path) {
    Run r(48000); float v[fwh::kNumParams];
    auto gap = [&](double s) { r.go(s); };
    const int phrase[] = {57, 60, 64, 63, 59, 55};
    for (int pi = 0; pi < fwh::kNumPresets; pi++) {
        fwh::defaults(v); fwh::applyPreset(pi, v); r.set(v);
        for (int k = 0; k < 6; k++) { r.in.noteOn(phrase[k], 0.5f + 0.08f * k); r.go(0.9); r.in.noteOff(phrase[k]); }
        r.in.noteOn(52, 0.8f); r.in.noteOn(58, 0.7f); r.in.noteOn(63, 0.7f); r.go(3.5);
        r.in.noteOff(52); r.in.noteOff(58); r.in.noteOff(63); gap(3.0);
    }
    fwh::defaults(v); r.set(v);                            // the window's bow sawing back and forth across three rods
    for (int k = 0; k < 24; k++) { r.in.mouseBow(10 + (k / 8) * 4, 0.3f + 0.6f * std::fabs(std::sin(k * 0.8))); r.go(0.25); }
    r.in.mouseBow(-1, 0); gap(5);
    writeWav(path, r.L, r.R, 48000);
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "test") return test();
    if (cmd == "reel" && argc > 2) { reel(argv[2]); return 0; }
    printf("usage: fwhtest test | reel <out.wav>\n"); return 2;
}
