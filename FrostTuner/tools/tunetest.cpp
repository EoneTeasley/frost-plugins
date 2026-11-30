// tunetest: feeds the pitch finder (src/frost_tuner.hpp) tones whose pitch is known and checks what it reads.
// Build: clang++ -std=c++17 -O2 -arch arm64 tools/tunetest.cpp -o tools/tunetest     Run: tools/tunetest
// Controls: a tone 7 cents sharp must read sharp, and a tone a semitone off must read as the next note -- so a reader
// that always answered "in tune" or always the same note would fail.
#include "../src/frost_tuner.hpp"
#include <cstdio>
#include <random>
#include <string>

using namespace frosttune;
static int fails = 0, passes = 0;
static void check(const std::string &what, bool ok, const std::string &more = "") {
    printf("%s  %s %s\n", ok ? "ok  " : "FAIL", what.c_str(), more.c_str()); ok ? passes++ : fails++;
}
static float hzOf(int midi, float cents = 0, float refA = 440) { return refA * std::exp2((midi - 69 + cents / 100.f) / 12.f); }

enum Kind { SINE, STRING, NO_FUNDAMENTAL, OCTAVE_PAIR, NOISE };
// a plucked string: harmonics falling 1/k, slightly sharp upper partials (stiff string), a decay; optional noise
static std::vector<float> tone(Kind k, float hz, double sr, double secs, float amp, uint32_t seed = 1) {
    std::vector<float> o((size_t)(sr * secs));
    std::mt19937 rng(seed); std::normal_distribution<float> nz(0, 1);
    for (size_t i = 0; i < o.size(); i++) {
        double t = i / sr, env = std::exp(-t * 0.6), s = 0;
        switch (k) {
        case SINE: s = std::sin(2 * M_PI * hz * t); break;
        case STRING: case NO_FUNDAMENTAL:
            for (int h = (k == NO_FUNDAMENTAL ? 2 : 1); h <= 12; h++) {
                double f = hz * h * std::sqrt(1 + 0.00002 * h * h); if (f > sr * 0.45) break;
                s += std::sin(2 * M_PI * f * t + h) / h * std::exp(-t * 0.4 * h);
            }
            s *= env * 0.6; break;
        case OCTAVE_PAIR:   // a bajo course: the string and its octave (slightly beating), both plucked
            for (int h = 1; h <= 10; h++) s += std::sin(2 * M_PI * hz * h * t + h) / h + 0.7 * std::sin(2 * M_PI * hz * 2 * 1.0003 * h * t) / h;
            s *= env * 0.4; break;
        case NOISE: s = nz(rng) * 0.3; break;
        }
        o[i] = (float)(amp * s + (k != NOISE ? amp * 0.003 * nz(rng) : 0));
    }
    return o;
}

// run a signal through the analyser and tracker in host-sized buffers, reading ~30 times a second like the window
static Tracker::Out listen(const std::vector<float> &x, double sr, int block = 512) {
    Analyser a; a.prepare(sr); Tracker tr; Tracker::Out o;
    int every = (int)(sr / 30); int since = 0; double now = 0;
    for (size_t i = 0; i < x.size(); i += block) {
        int n = (int)std::min<size_t>(block, x.size() - i);
        a.push(x.data() + i, nullptr, n); since += n; now += n / sr;
        if (since >= every) { since = 0; o = tr.update(a.analyse(), now); }
    }
    return o;
}

static float centsOff(float got, float want) { return 1200.f * std::log2(got / want); }

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        char tag[32]; snprintf(tag, sizeof tag, "@%.0fk", sr / 1000);
        // every bajo sexto, bass and banjo string, in both octaves the sources give, as a plucked string
        struct T { const char *name; int midi; } ts[] = {
            {"B0 5-string bass", 23}, {"E1 bass / bajo low E", 28}, {"A1", 33}, {"D2", 38}, {"G2", 43}, {"C3", 48},
            {"F3", 53}, {"E2", 40}, {"A2", 45}, {"D3", 50}, {"G3", 55}, {"B3", 59}, {"D4", 62}, {"G4 banjo 5th", 67},
            {"E4 guitar", 64}, {"A5", 81}};
        for (auto &t : ts) {
            float want = hzOf(t.midi);
            auto o = listen(tone(STRING, want, sr, 0.9, 0.3), sr);
            float c = o.pitched ? centsOff(o.hz, want) : 999;
            char m[96]; snprintf(m, sizeof m, "read %.3f Hz for %.3f (%+.2f cents)", o.hz, want, c);
            check(std::string(tag) + " plucked " + t.name, o.pitched && std::fabs(c) < 1.5f, m);
        }
        for (int midi : {28, 45, 57, 69}) {
            float want = hzOf(midi);
            auto o = listen(tone(SINE, want, sr, 0.6, 0.2), sr);
            float c = o.pitched ? centsOff(o.hz, want) : 999;
            char m[96]; snprintf(m, sizeof m, "read %+.3f cents", c);
            check(std::string(tag) + " sine midi " + std::to_string(midi), o.pitched && std::fabs(c) < 0.5f, m);
        }
        // a bass string whose fundamental is missing (small speakers, DI'd bass): still the right note, not an octave up
        { float want = hzOf(28); auto o = listen(tone(NO_FUNDAMENTAL, want, sr, 0.9, 0.3), sr);
          char m[64]; snprintf(m, sizeof m, "read %.2f Hz", o.hz);
          check(std::string(tag) + " E1 with no fundamental reads E1", o.pitched && std::fabs(centsOff(o.hz, want)) < 3, m); }
        // a bajo course with its octave string: the low string's note
        { float want = hzOf(40); auto o = listen(tone(OCTAVE_PAIR, want, sr, 0.9, 0.3), sr);
          Note n = nearest(o.hz, 440);
          char m[64]; snprintf(m, sizeof m, "read %.2f Hz = %s", o.hz, kNoteNames[n.midi % 12]);
          check(std::string(tag) + " E2+E3 octave pair reads an E", o.pitched && n.midi % 12 == 4 && std::fabs(n.cents) < 3, m); }
    }
    double sr = 48000;
    // controls: off-pitch tones must read off-pitch
    { auto o = listen(tone(STRING, hzOf(40, 7), sr, 0.9, 0.3), sr); Note n = nearest(o.hz, 440);
      char m[64]; snprintf(m, sizeof m, "read %+.2f cents", n.cents);
      check("control: E2 7 cents sharp reads +7", o.pitched && n.midi == 40 && std::fabs(n.cents - 7) < 1.2f, m); }
    { auto o = listen(tone(STRING, hzOf(45, -23), sr, 0.9, 0.3), sr); Note n = nearest(o.hz, 440);
      char m[64]; snprintf(m, sizeof m, "read %+.2f cents", n.cents);
      check("control: A2 23 cents flat reads -23", o.pitched && n.midi == 45 && std::fabs(n.cents + 23) < 1.2f, m); }
    { auto o = listen(tone(STRING, hzOf(41), sr, 0.9, 0.3), sr); Note n = nearest(o.hz, 440);
      check("control: F2 reads F, not E", o.pitched && n.midi == 41, std::string("read ") + kNoteNames[n.midi % 12]); }
    // A = 432 reference
    { auto o = listen(tone(STRING, hzOf(45, 0, 432), sr, 0.9, 0.3), sr); Note n = nearest(o.hz, 432);
      char m[64]; snprintf(m, sizeof m, "read %+.2f cents", n.cents);
      check("A2 tuned to A=432 is in tune against 432", o.pitched && n.midi == 45 && std::fabs(n.cents) < 1.2f, m); }
    // no note: silence, a whisper, noise
    { std::vector<float> z(48000, 0.f); auto o = listen(z, sr); check("silence: no note", !o.pitched && !o.held); }
    { auto o = listen(tone(STRING, 110, sr, 0.9, 0.0003f), sr); check("a -75 dB string: no note", !o.pitched); }
    { auto o = listen(tone(NOISE, 0, sr, 0.9, 1), sr); check("loud noise: no steady note", !o.pitched, o.pitched ? "read " + std::to_string(o.hz) : ""); }
    // the reading holds a moment after the sound stops, then lets go
    { auto x = tone(STRING, hzOf(40), sr, 0.6, 0.3); auto a = x; a.resize(x.size() + (size_t)(sr * 0.5), 0.f);
      auto o = listen(a, sr); check("0.5 s after the note stops it is held", o.held && !o.pitched);
      a.resize(x.size() + (size_t)(sr * 2.0), 0.f); o = listen(a, sr); check("2 s after, it is gone", !o.held && !o.pitched); }
    // strings by note name
    {
        const Instrument &bajo = kInstruments[1];
        auto s = matchString(bajo, hzOf(52, -30), 440);   // E3 30 cents flat
        check("bajo sexto: a flat E matches the E string, -30", s.pc == 4 && std::fabs(s.cents + 30) < 0.5f);
        s = matchString(bajo, hzOf(48 + 12, 0), 440);     // C4, an octave up from the C course
        check("bajo sexto: a C in another octave still matches the C string", s.pc == 0 && std::fabs(s.cents) < 0.5f);
        s = matchString(bajo, hzOf(38, -80), 440);        // D2 -80: nearer D than C
        check("bajo sexto: a D string 80 cents flat says D, -80", s.pc == 2 && std::fabs(s.cents + 80) < 0.5f);
        { const Instrument &la = kInstruments[8]; auto m = matchString(la, hzOf(45, -12), 440);   // A2 -12: the dropped 4th string
          check("banjo low A: an A2 12 cents flat is an A string, -12", m.pc == 9 && std::fabs(m.cents + 12) < 0.5f);
          m = matchString(la, hzOf(52, 4), 440);
          check("banjo low A: E3 +4 is an E string", m.pc == 4 && std::fabs(m.cents - 4) < 0.5f);
          m = matchString(la, hzOf(53, -20), 440);
          check("banjo low A: an F3 20 flat (3rd string tuned too high) says E, sharp", m.pc == 4 && m.cents > 70 && m.cents < 90);
          check("BANJO LOW A is at the end, number 8", kInstrumentCount == 9 && std::string(la.name) == "BANJO LOW A" && la.pc[1] == 9); }
        s = matchString(kInstruments[6], hzOf(59, 12), 440);
        check("banjo: B +12", s.pc == 11 && std::fabs(s.cents - 12) < 0.5f);
    }
    // cost: one reading at 48 kHz
    {
        Analyser a; a.prepare(48000); auto x = tone(STRING, 41.2f, 48000, 1, 0.3); a.push(x.data(), nullptr, (int)x.size());
        auto t0 = std::chrono::steady_clock::now(); int N = 60; for (int i = 0; i < N; i++) { a.push(x.data(), nullptr, 1); a.analyse(); }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / N;
        char m[64]; snprintf(m, sizeof m, "%.3f ms a reading (30 a second = %.1f%% of a core)", ms, ms * 3);
        check("a reading costs under 2 ms", ms < 2, m);
    }
    printf("\n%d ok, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
