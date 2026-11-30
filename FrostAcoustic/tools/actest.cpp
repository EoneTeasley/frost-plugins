// FROST ACOUSTIC's engine test (src/acoustic.hpp): reads his real recordings, plays them by key, and measures what comes out.
// Nothing is played aloud.
//   clang++ -std=c++17 -O2 -arch arm64 tools/actest.cpp -o tools/actest && tools/actest
#include "../src/acoustic.hpp"
#include <chrono>
#include <cstdio>

static int oks = 0, fails = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
    (ok ? oks : fails)++;
    printf("%s %s", ok ? "  ok  " : "  FAIL", what);
    if (!std::isnan(a)) printf("  [%.4g", a);
    if (!std::isnan(b)) printf(" / %.4g", b);
    if (!std::isnan(a)) printf("]");
    printf("\n");
}
static bool starts(const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; }

// the pitch of x (Hz) by normalized autocorrelation over [from, from + len), searching 60..1200 Hz
static double pitch(const std::vector<float> &x, double sr, size_t from, size_t len) {
    if (from + len + 1000 > x.size()) return 0;
    int lo = (int)(sr / 1200), hi = (int)(sr / 60);
    std::vector<double> r(hi + 2, 0);
    for (int t = lo; t <= hi + 1; t++) { double s = 0, e0 = 0, e1 = 0;
        for (size_t i = from; i < from + len; i++) { s += x[i] * x[i + t]; e0 += x[i] * x[i]; e1 += x[i + t] * x[i + t]; }
        r[t] = s / std::sqrt(e0 * e1 + 1e-20); }
    double best = 0; int bt = lo + 1;
    for (int t = lo + 1; t <= hi; t++) if (r[t] > r[t - 1] && r[t] >= r[t + 1] && r[t] > best) best = r[t];
    // the first peak within 10% of the best one (the octave-safe choice)
    for (int t = lo + 1; t <= hi; t++) if (r[t] > r[t - 1] && r[t] >= r[t + 1] && r[t] > 0.9 * best) { bt = t; break; }
    double a = r[bt - 1], b = r[bt], c = r[bt + 1], den = a - 2 * b + c, sh = den ? 0.5 * (a - c) / den : 0;
    return sr / (bt + sh);
}
static double cents(double f, double ref) { return 1200 * std::log2(f / ref); }
static double hz(int midi) { return 440 * std::pow(2.0, (midi - 69) / 12.0); }

static std::vector<float> play(acoustic::Engine &e, int key, int vel, double sr, double seconds, double offAt = -1) {
    std::vector<float> out; float L[256];
    e.noteOn(key, vel);
    size_t total = (size_t)(seconds * sr), off = offAt < 0 ? (size_t)-1 : (size_t)(offAt * sr);
    while (out.size() < total) {
        if (out.size() >= off) { e.noteOff(key); off = (size_t)-1; }
        e.process(L, nullptr, 256); out.insert(out.end(), L, L + 256);
    }
    return out;
}
static double peakOf(const std::vector<float> &x, size_t a = 0, size_t b = (size_t)-1) {
    double p = 0; for (size_t i = a; i < std::min(b, x.size()); i++) p = std::max(p, (double)std::fabs(x[i])); return p;
}

int main() {
    using namespace acoustic;
    namespace fs = std::filesystem;
    const double sr = 48000;
    printf("names\n");
    check(noteNumber("E2") == 40 && noteNumber("A#3") == 58 && noteNumber("C4") == 60 && noteNumber("C#5") == 73, "note names read as MIDI (E2 40, A#3 58, C4 60, C#5 73)");
    check(noteNumber("X3") == -1 && noteNumber("E") == -1 && noteNumber("A#") == -1, "control: a word that is not a note reads -1");
    check(layerOf("E2 01 (medium).wav") == kMedium && layerOf("Body hit 01 (clipped).wav") == -1, "loudness words");
    check(fileNumber("Body hit 07 (clipped).wav", "Body hit ") == 7 && fileNumber("Harmonic A 01 (soft).wav", "Harmonic E3 ") == -1, "file numbers by prefix");

    printf("his recordings\n");
    const Body &h = kBodies[0];
    auto t0 = std::chrono::steady_clock::now();
    auto lib = shared(h);
    double loadS = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    check(lib->why.empty(), ("the Hagstrom's folder reads: " + lib->folder + (lib->why.empty() ? "" : "  WHY: " + lib->why)).c_str(), loadS);
    // count the WAVs a different way: every .wav under folders 1-6 (not 0 Full takes)
    int onDisk = 0;
    for (auto &e : fs::recursive_directory_iterator(lib->folder)) {
        std::string p = e.path().string();
        if (e.is_regular_file() && e.path().extension() == ".wav" && p.find("/0 Full takes/") == std::string::npos && e.path().filename().string()[0] != '.') onDisk++;
    }
    check(lib->files == onDisk && onDisk == 189, "every one-shot was read (189 on disk, none of the full takes)", lib->files, onDisk);
    check(lib->notes.size() == 14 && lib->notes.front().root == 40 && lib->notes.back().root == 76, "14 recorded pitches, E2 to E5", (double)lib->notes.size());
    int sizes[] = {3, 3, 6, 3, 3, 3, 3, 6, 3, 3, 26}; bool extrasOk = lib->extras.size() == 11;
    for (int i = 0; extrasOk && i < 11; i++) extrasOk = (int)lib->extras[i].s.size() == sizes[i];
    check(extrasOk, "each extra key has its files (palm 3/3/6, chk 3/3, body 3/3/6/3/3, noise 26)");
    int hs[] = {3, 3, 3, 3, 4, 5, 3}; bool harmOk = lib->harmonics.size() == 7;
    for (int i = 0; harmOk && i < 7; i++) { size_t n = 0; for (auto &l : lib->harmonics[i].layer) n += l.size(); harmOk = (int)n == hs[i]; }
    check(harmOk, "each harmonic key has its files (3 3 3 3 4 5 3)");
    check(shared(h).get() == lib.get(), "a second plugin on the same body shares the first one's library");

    Engine e; e.prepare(sr); e.setLibrary(lib.get());
    printf("notes\n");
    auto x = play(e, 40, 80, sr, 1.0);
    check(peakOf(x) > 0.05 && e.last && e.lastShift == 0 && starts(e.last->name, "E2 ") && e.last->name.find("(medium)") != std::string::npos,
          "E2 at velocity 80 plays a recorded E2, medium, not moved", peakOf(x));
    check(e.keyLevel[40] > 0.01 && e.keyLevel[41] == 0, "the window's light: key E2 lit, F2 dark", e.keyLevel[40]);
    e.allOff();
    // pitch: A2 is not recorded; it is A#2 moved down one. Measured against the recorded A#2 played straight (the control)
    auto a2 = play(e, 45, 80, sr, 0.8); std::string a2file = e.last ? e.last->name : ""; int a2shift = e.lastShift; e.allOff();
    auto as2 = play(e, 46, 80, sr, 0.8); e.allOff();
    double fA2 = pitch(a2, sr, (size_t)(0.2 * sr), 9600), fAs2 = pitch(as2, sr, (size_t)(0.2 * sr), 9600);
    check(starts(a2file, "A#2 ") && a2shift == -1, ("A2 comes from the nearest recording, A#2, moved down 1: " + a2file).c_str(), a2shift);
    check(std::fabs(cents(fAs2, hz(46))) < 30, "control: the recorded A#2 measures A#2 (cents off)", cents(fAs2, hz(46)), fAs2);
    check(std::fabs(cents(fA2, fAs2) + 100) < 5, "A2 measures one semitone under the A#2 it came from (cents)", cents(fA2, fAs2));
    // a higher note too: D4 (62) from C#4 moved up 1
    auto d4 = play(e, 62, 80, sr, 0.8); int d4shift = e.lastShift; std::string d4file = e.last ? e.last->name : ""; e.allOff();
    auto cs4 = play(e, 61, 80, sr, 0.8); e.allOff();
    double fD4 = pitch(d4, sr, (size_t)(0.15 * sr), 4800), fCs4 = pitch(cs4, sr, (size_t)(0.15 * sr), 4800);
    check(d4shift == 1 && starts(d4file, "C#4 ") && std::fabs(cents(fD4, fCs4) - 100) < 5, ("D4 is C#4 moved up one semitone: " + d4file).c_str(), cents(fD4, fCs4));

    // tuning (2026-11-23, "was my guitar out of tune?" -> "Tune it in the plugin", "keep the untuned as a version"): every pitched
    // recording was measured when it was read. IN TUNE on, a key sounds its own note; off, exactly as he recorded it (the control).
    printf("tuning\n");
    {
        auto offOf = [&](int key) { auto y = play(e, key, 80, sr, 1.3); e.allOff(); float c = 0; return centsOff(y, sr, key, c) ? (double)c : (double)NAN; };
        const int keys[] = {40, 43, 45, 46, 50, 55, 58, 59, 61, 62, 64, 66, 67, 73, 76};   // the open strings, and notes his measured spread came from
        double worstOn = 0, worstOff = 0, lo = 1e9, hi = -1e9; int unread = 0;
        e.inTune = true;  for (int k : keys) { double c = offOf(k); if (std::isnan(c)) { unread++; continue; } worstOn = std::max(worstOn, std::fabs(c)); }
        e.inTune = false; for (int k : keys) { double c = offOf(k); if (std::isnan(c)) continue; worstOff = std::max(worstOff, std::fabs(c)); lo = std::min(lo, c); hi = std::max(hi, c); }
        e.inTune = true;
        check(unread == 0 && worstOn < 3, "IN TUNE on: the open strings and the recorded notes each sound within 3 cents of their note (worst, cents / unread)", worstOn, unread);
        check(worstOff > 8 && hi - lo > 15, "control, IN TUNE off: the same keys exactly as recorded are this far off at worst, and this far apart (cents)", worstOff, hi - lo);
        play(e, 61, 80, sr, 0.05); const Sample *cs = e.last; e.allOff();
        check(cs && std::fabs(cs->cents) > 5 && std::fabs(cs->cents) < 50, "a recording carries its own measured distance (the C#4 just played, cents)", cs ? cs->cents : NAN);
    }

    printf("velocity\n");
    play(e, 40, 30, sr, 0.05); std::string soft = e.last->name; e.allOff();
    play(e, 40, 70, sr, 0.05); std::string med = e.last->name; e.allOff();
    play(e, 40, 120, sr, 0.05); std::string hard = e.last->name; e.allOff();
    check(soft.find("(soft)") != std::string::npos && med.find("(medium)") != std::string::npos && hard.find("(hard)") != std::string::npos,
          ("velocity 30 / 70 / 120 pick soft / medium / hard: " + soft + ", " + med + ", " + hard).c_str());
    play(e, 40, 80, sr, 0.05); std::string r1 = e.last->name; play(e, 40, 80, sr, 0.05); std::string r2 = e.last->name; e.allOff();
    check(r1 != r2, ("the same key twice plays two different takes: " + r1 + ", " + r2).c_str());
    Zone gap; gap.root = 60; gap.layer[kHard].push_back(lib->notes[0].layer[kHard][0]);
    {
        Library one; one.body = &h; one.notes.push_back(gap); for (int i = 0; i < h.nExtras; i++) one.extras.push_back({}); for (int i = 0; i < h.nHarmonics; i++) one.harmonics.push_back({});
        Engine f; f.prepare(sr); f.setLibrary(&one);
        play(f, 60, 20, sr, 0.05);
        check(f.last && f.last->name.find("(hard)") != std::string::npos, "a soft hit with only hard files recorded plays the hard one (nearest loudness)");
    }
    auto loud = play(e, 40, 127, sr, 0.3); e.allOff(); auto quiet = play(e, 40, 100, sr, 0.3); e.allOff();
    check(peakOf(quiet) < peakOf(loud), "within one loudness a lower velocity is quieter", peakOf(quiet), peakOf(loud));

    printf("letting go\n");
    e.release = 0.3f; e.letRing = false;
    auto rel = play(e, 52, 90, sr, 1.0, 0.2);
    check(peakOf(rel, (size_t)(0.6 * sr)) < 0.002 && e.voicesPlaying() == 0, "let go at 0.2 s with Release 0.3 s: silent by 0.6 s", peakOf(rel, (size_t)(0.6 * sr)));
    e.allOff(); e.letRing = true;
    auto ring = play(e, 52, 90, sr, 1.0, 0.2);
    check(peakOf(ring, (size_t)(0.6 * sr)) > 0.01, "control: with Let ring on the same note still sounds at 0.6 s", peakOf(ring, (size_t)(0.6 * sr)));
    e.allOff(); e.letRing = false;

    printf("extras and harmonics\n");
    play(e, 24, 100, sr, 0.05); std::string palm = e.last->name; e.allOff();
    check(starts(palm, "Palm mute E "), ("C1 plays a palm-muted low E: " + palm).c_str());
    std::string b[4]; for (auto &s : b) { play(e, 29, 100, sr, 0.02); s = e.last->name; }
    play(e, 30, 100, sr, 0.02); std::string b4 = e.last->name; e.allOff();
    check(starts(b[0], "Body hit 01") && starts(b[1], "Body hit 02") && starts(b[2], "Body hit 03") && starts(b[3], "Body hit 01") && starts(b4, "Body hit 04"),
          ("F1 takes body hits 1, 2, 3 in turn and starts over; F#1 starts at 4: " + b[0] + " ... " + b4).c_str());
    auto noff = play(e, 34, 100, sr, 0.4, 0.01);
    check(peakOf(noff, (size_t)(0.05 * sr), (size_t)(0.2 * sr)) > 0.001, "an extra plays on after its key is let go (a one-shot)");
    e.allOff();
    play(e, 97, 100, sr, 0.05); std::string ha = e.last->name; e.allOff();
    check(starts(ha, "Harmonic A "), ("C#7 plays the A string's harmonic: " + ha).c_str());
    e.last = nullptr; play(e, 20, 100, sr, 0.05);
    check(!e.last && e.voicesPlaying() == 0, "a key with nothing on it (G#0) plays nothing");
    e.allOff();

    printf("no recordings\n");
    auto none = load(h, "/nonexistent-frost-acoustic");
    check(!none->why.empty() && none->files == 0, ("a missing folder says why: " + none->why).c_str());
    Engine m; m.prepare(sr); m.setLibrary(none.get());
    auto sil = play(m, 40, 100, sr, 0.1);
    check(peakOf(sil) == 0 && m.voicesPlaying() == 0, "and the engine stays silent (no crash)");

    printf("cost\n");
    e.allOff(); e.letRing = true;
    for (int k = 0; k < 48; k++) e.noteOn(40 + (k % 36), 100);
    float L[208], R[208]; int blocks = (int)(sr * 5 / 208); int busy = 0;
    auto c0 = std::chrono::steady_clock::now();
    for (int i = 0; i < blocks; i++) { e.process(L, R, 208); busy += e.voicesPlaying(); }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count();
    check(s / 5 < 0.05, "48 voices for 5 s of sound at 48 kHz, FL's 208-frame blocks: share of one core", 100 * s / 5, busy / (double)blocks);
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
