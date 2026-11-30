// FROST FUNK BASS's engine test. Nothing is played aloud; every number is measured from what the engine renders, and a
// check that could pass by accident has its control beside it.   basstest   (exit 1 if one fails)
#include "../src/bass.hpp"
#include <chrono>
#include <cstdio>
#include <set>
#include <string>
using Wave = std::vector<float>;
static int passed = 0, failed = 0;
static void expect(bool good, const std::string &what, double got = NAN, double beside = NAN) {
    printf("%s %s", good ? "ok  " : "FAIL", what.c_str());
    if (std::isfinite(got)) { printf("  [%.4g", got); if (std::isfinite(beside)) printf(" | %.4g", beside); printf("]"); }
    puts(""); good ? passed++ : failed++;
}
struct Rig {
    fbass::Engine e; double sr = 48000; Wave out;
    explicit Rig(int sound = 0) { e.prepare(sr, sound); }
    void bare() { e.knobs = fbass::Knobs{}; e.knobs.filter = 0; e.knobs.squeeze = 0; e.knobs.drive = 0; e.knobs.sub = -60; }
    void play(double seconds) { const long n = (long)(seconds * sr); const size_t at = out.size(); out.resize(at + n); Wave right(208);
        for (long p = 0; p < n; p += 208) e.process(out.data() + at + p, right.data(), (int)std::min(208L, n - p)); }
    void fresh() { e.reset(); out.clear(); }
    // how strong `hz` is in out[from, to) (seconds), through a raised-cosine window
    double tone(double hz, double from, double to) const {
        const long a = (long)(from * sr), n = (long)((to - from) * sr); double c = 0, s = 0;
        for (long i = 0; i < n; i++) { const double w = 0.5 - 0.5 * std::cos(fbass::kTau * i / n), v = out[a + i] * w; c += v * std::cos(fbass::kTau * hz * i / sr); s += v * std::sin(fbass::kTau * hz * i / sr); }
        return std::hypot(c, s) / n * 4;
    }
    double cents(double hz, double from, double to) const { double best = 0, at = 0; for (double c = -30; c <= 30; c += 0.5) { const double l = tone(hz * std::pow(2.0, c / 1200), from, to); if (l > best) { best = l; at = c; } } return at; }
    double levelDb(double from, double to) const { double p = 0; const long a = (long)(from * sr), b = (long)(to * sr); for (long i = a; i < b; i++) p += (double)out[i] * out[i]; return 10 * std::log10(p / (b - a) + 1e-30); }
    // share of the sound above 700 Hz in out[from, to), dB (two one-pole high-passes in a row: 12 dB an octave, so the
    // note itself, far below, does not leak into the reading)
    double topDb(double from, double to) const { const double k = std::exp(-fbass::kTau * 700 / sr); double z1 = 0, z2 = 0, hi = 0, all = 0;
        for (long i = (long)(from * sr); i < (long)(to * sr); i++) { z1 = (1 - k) * out[i] + k * z1; const double h1 = out[i] - z1; z2 = (1 - k) * h1 + k * z2; const double h = h1 - z2; hi += h * h; all += (double)out[i] * out[i]; }
        return 10 * std::log10(hi / (all + 1e-30) + 1e-30); }
};

// the least two neighbouring quarter-settings of a knob may differ by: -30 dB is a 3% change of the waveform
static const double kLeastStepDb = -30;
int main() {
    // ---- the list
    { std::set<std::string> ids; bool sane = true;
      for (auto &s : fbass::kSounds) { ids.insert(s.id); sane = sane && s.name[0] && s.about[0] && s.shutHz > 40 && s.openHz > s.shutHz && s.quack >= 0 && s.quack < 1 && s.ring > 0.2f && s.filter >= 0 && s.filter <= 1; }
      expect((int)ids.size() == fbass::kNumSounds && sane, "every sound has its own id and a sane row", (double)ids.size(), fbass::kNumSounds); }
    // ---- in tune (the bare string, so the filter and drive cannot colour the reading)
    { Rig r; double worst = 0; int at = 0;
      for (int key : {23, 27, 35, 40, 47, 59, 70}) { r.bare(); r.fresh(); r.e.noteOn(key, 100); r.play(key < 36 ? 3.2 : 1.4);
          const double c = r.cents(fbass::Engine::keyHz(key), 0.2, key < 36 ? 3.2 : 1.4); if (std::fabs(c) > std::fabs(worst)) { worst = c; at = key; } }
      expect(std::fabs(worst) <= 4, "seven keys from B0 to A#4 are within 4 cents of true (worst, its key)", worst, at); }
    // ---- the filter: thrown open by a pluck, then falling shut
    { Rig r; r.e.knobs = fbass::Knobs{}; r.fresh(); r.play(0.05); const double rest = r.e.cutoffNow;
      r.e.noteOn(27, 127); double top = 0; for (int i = 0; i < 12; i++) { r.play(0.01); top = std::max(top, (double)r.e.cutoffNow); }
      r.play(0.5); const double later = r.e.cutoffNow; const fbass::Sound &s = r.e.row();
      expect(top > 0.8 * s.openHz && later < 1.3 * s.shutHz, "a full pluck opens the filter near the row's OPEN and 0.6 s later it is near SHUT (Hz at its widest, Hz later)", top, later);
      expect(std::fabs(rest - s.shutHz) < 0.05 * s.shutHz, "control: before any note it rests at SHUT (Hz, the row's)", rest, s.shutHz);
      r.e.knobs = fbass::Knobs{}; r.fresh(); r.e.noteOn(27, 127); r.play(0.9); const double shutTop = r.topDb(0.5, 0.9);
      r.e.knobs.filter = 0; r.fresh(); r.e.noteOn(27, 127); r.play(0.9); const double bareTop = r.topDb(0.5, 0.9);
      // (only 2.5 dB is asked: by then the string itself has lost most of its top; the filter's own work is the next check)
      expect(bareTop > shutTop + 2.5, "half a second after a pluck the filtered note has less top left than the bare string (dB above 700 Hz: bare, filtered)", bareTop, shutTop);
      r.e.knobs = fbass::Knobs{}; r.fresh(); r.e.noteOn(27, 127); r.play(0.12); const double early = r.topDb(0.02, 0.12);
      expect(early > shutTop + 6, "the same note is bright while the filter is open (dB above 700 Hz in its first 0.1 s, and once shut)", early, shutTop); }
    // ---- a soft pluck opens it less than a hard one
    { Rig r; auto widest = [&](int vel) { r.e.knobs = fbass::Knobs{}; r.fresh(); r.e.noteOn(27, vel); double top = 0; for (int i = 0; i < 12; i++) { r.play(0.01); top = std::max(top, (double)r.e.cutoffNow); } return top; };
      const double soft = widest(30), hard = widest(127); expect(hard > 1.3 * soft, "a hard pluck opens the filter further than a soft one (Hz hard, soft)", hard, soft); }
    // ---- let go, and the octave
    { Rig r; r.e.knobs = fbass::Knobs{}; r.fresh(); r.e.noteOn(35, 110); r.play(0.4); r.e.noteOff(35); r.play(0.5);
      const double let = r.levelDb(0.2, 0.4) - r.levelDb(0.75, 0.9);
      r.fresh(); r.e.noteOn(35, 110); r.play(0.9); const double held = r.levelDb(0.2, 0.4) - r.levelDb(0.75, 0.9);
      expect(let > 40 && held < 15, "a let-go note dies and a held one rings (dB fallen half a second on: let go, held)", let, held);
      expect(r.e.voicesPlaying() == 1, "one held key is one voice", r.e.voicesPlaying());
      r.bare(); r.fresh(); r.e.noteOn(35, 110); r.play(0.6); const double plain = r.tone(2 * fbass::Engine::keyHz(35), 0.1, 0.6) / r.tone(fbass::Engine::keyHz(35), 0.1, 0.6);
      r.e.knobs.octave = 1; r.fresh(); r.e.noteOn(35, 110); r.play(0.6); const double doubled = r.tone(2 * fbass::Engine::keyHz(35), 0.1, 0.6) / r.tone(fbass::Engine::keyHz(35), 0.1, 0.6);
      expect(doubled > 1.5 * plain, "Octave adds the string an octave up (the octave over the note: with it, without)", doubled, plain); }
    // ---- letting go does not tick (2026-11-24: the loop's gain fell from 1 to about 0.25 in one sample, a -49 dBFS burst
    // above 8 kHz at every let-go of the Bare String, 25 dB under the note). The level above 8 kHz (four one-pole
    // high-passes) in the 4 ms after the let-go, against the whole note's level in the 20 ms before it: a held string
    // that has lost its top has almost nothing up there, so a rise against ITS top alone reads a whisper as a click.
    // Control: build with -DFB_RELEASE_CONTROL, this must fail.
    { int bareIx = 0; for (int s = 0; s < fbass::kNumSounds; s++) if (std::string(fbass::kSounds[s].id) == "bare") bareIx = s;
      double worst = -1e9; int worstKey = 0;
      for (int sound : {bareIx, 0}) for (float release : {0.08f, 0.02f}) for (int key : {28, 35, 40, 47}) {
          Rig r(sound); r.e.knobs = fbass::Knobs{}; r.e.knobs.release = release; r.fresh(); r.e.noteOn(key, 100); r.play(0.2517); const long at = (long)r.out.size();
          r.e.noteOff(key); r.play(0.1);
          const double k = std::exp(-fbass::kTau * 8000 / r.sr); double z[4] = {}; Wave hi(r.out.size());
          for (size_t i = 0; i < r.out.size(); i++) { double x = r.out[i]; for (double &zz : z) { zz = (1 - k) * x + k * zz; x -= zz; } hi[i] = (float)x; }
          auto rms = [&](long a, long b) { double p = 0; for (long i = a; i < b; i++) p += (double)hi[i] * hi[i]; return 10 * std::log10(p / (b - a) + 1e-30); };
          const double over = rms(at, at + (long)(0.004 * r.sr)) - r.levelDb((at - 0.02 * r.sr) / r.sr, at / r.sr);
          if (over > worst) { worst = over; worstKey = key; } }
      expect(worst < -75, "Bare String and Changes, Release at 80 and 20 ms: letting go of four keys (held a quarter second, as the song's are) adds no burst above 8 kHz (its level against the note's, dB; the worst key)", worst, worstKey); }
    // ---- the same every time; every sample a number
    { Rig r; auto song = [&] { r.e.knobs = fbass::Knobs{}; r.fresh(); for (int k : {27, 39, 35, 47, 31, 43}) { r.e.noteOn(k, 100); r.play(0.12); if (k & 1) r.e.noteOff(k); } r.play(0.4); return r.out; };
      const Wave a = song(), b = song(); bool same = a == b, finite = true; for (float v : a) finite = finite && std::isfinite(v);
      expect(same && finite, "reset(): the same notes render the same samples twice, all of them numbers"); }
    // ---- every knob does something over its WHOLE range, QUARTER BY QUARTER: five settings from its low end through its
    // middle to its high end render five different sounds. (A first review found the top half of Quack and of Sweep
    // doing nothing; the check then compared halves, and a second review found Bright's top quarter rendering the very
    // same samples while the window read +100. A knob that reads a number must not be a lie anywhere along its travel.)
    { Rig r; const struct { const char *name; float fbass::Knobs::*at; float lo, mid, hi; } knob[] = {
          {"Quack", &fbass::Knobs::quack, 0, 1, 2}, {"Sweep", &fbass::Knobs::sweep, 0.25f, 1, 2}, {"Speed", &fbass::Knobs::speed, 0.25f, 1, 4}, {"Bright", &fbass::Knobs::bright, -1, 0, 1},
          {"Sub", &fbass::Knobs::sub, -24, 0, 12}, {"Octave", &fbass::Knobs::octave, 0, 0.5f, 1}, {"Drive", &fbass::Knobs::drive, 0, 1, 2}, {"Squeeze", &fbass::Knobs::squeeze, 0, 1, 2},
          {"Release", &fbass::Knobs::release, 0.02f, 0.3f, 1}, {"Filter", &fbass::Knobs::filter, 0, 0.5f, 1}, {"Volume", &fbass::Knobs::volumeDb, -36, 0, 12}, {"Middle", &fbass::Knobs::middle, -18, 0, 12}};
      auto phrase = [&](float fbass::Knobs::*at, float v) { r.e.knobs = fbass::Knobs{}; r.e.knobs.*at = v; r.fresh(); for (int k : {27, 39, 34}) { r.e.noteOn(k, 115); r.play(0.2); r.e.noteOff(k); r.play(0.12); } return r.out; };
      auto apartDb = [](const Wave &a, const Wave &b) { double d = 0, s = 0; for (size_t i = 0; i < a.size(); i++) { d += ((double)a[i] - b[i]) * (a[i] - b[i]); s += (double)a[i] * a[i] + (double)b[i] * b[i]; } return 10 * std::log10(d / (0.5 * s + 1e-30) + 1e-30); };
      std::string dead, weakest; double least = 0; const char *part[4] = {"first quarter", "second quarter", "third quarter", "last quarter"};
      for (auto &k : knob) { const float at[5] = {k.lo, 0.5f * (k.lo + k.mid), k.mid, 0.5f * (k.mid + k.hi), k.hi}; Wave w[5]; for (int i = 0; i < 5; i++) w[i] = phrase(k.at, at[i]);
          for (int i = 0; i < 4; i++) { const double d = apartDb(w[i], w[i + 1]);
              if (d < least) { least = d; weakest = std::string(k.name) + " " + part[i]; }
              if (d < kLeastStepDb) dead += std::string(" ") + k.name + "(" + part[i] + ")"; } }
      expect(dead.empty(), "all 12 knobs change the sound over every quarter of their travel (dB apart, the least of the 48: " + weakest + ")" + (dead.empty() ? "" : ": TOO LITTLE" + dead), least);
      const Wave same1 = phrase(&fbass::Knobs::quack, 1), same2 = phrase(&fbass::Knobs::quack, 1);
      expect(apartDb(same1, same2) < -200, "control: the same setting twice is no change at all (dB apart)", apartDb(same1, same2)); }
    // ---- Squeeze past the sound's own (the knob's top half) holds the level and brings the pluck's spike down. (Its first
    // version only lowered the compressor's threshold: 10 dB quieter and twice as spiky at 200%, measured by a review.)
    for (int i = 0; i < fbass::kNumSounds; i++) { Rig r(i); double level[3], crest[3]; const float at[3] = {1, 1.5f, 2};
      for (int j = 0; j < 3; j++) { r.e.knobs = fbass::Knobs{}; r.e.knobs.squeeze = at[j]; r.fresh(); for (int k : {27, 39, 34, 46, 31, 43}) { r.e.noteOn(k, 110); r.play(0.25); r.e.noteOff(k); r.play(0.1); }
          double peak = 0, sum = 0; for (float v : r.out) { peak = std::max(peak, (double)std::fabs(v)); sum += (double)v * v; }
          level[j] = 10 * std::log10(sum / r.out.size() + 1e-30); crest[j] = 20 * std::log10(peak + 1e-30) - level[j]; }
      expect(std::fabs(level[1] - level[0]) < 2.5 && std::fabs(level[2] - level[0]) < 2.5 && crest[1] < crest[0] && crest[2] < crest[1] - 1,
             std::string(fbass::kSounds[i].id) + ": Squeeze at 150% and 200% keeps the level within 2.5 dB of 100% and the spike over it falls each time (crest dB at 100%, at 200%)", crest[0], crest[2]); }
    // ---- EVERY sound, six keys at full force, Volume 0: loud and under full scale
    for (int i = 0; i < fbass::kNumSounds; i++) { Rig r(i); for (int k : {23, 27, 35, 39, 47, 51}) r.e.noteOn(k, 127); r.play(1.0);
      double peak = 0; for (float v : r.out) peak = std::max(peak, (double)std::fabs(v));
      expect(peak < 0.71 && peak > 0.12, std::string(fbass::kSounds[i].id) + ": six keys at full force peak between -18 and -3 dBFS (dBFS)", 20 * std::log10(peak)); }
    // ---- PLAYED (2026-11-24, his "sounds like a synth"): a sound with Life lets no two strikes of one key come out alike,
    // a sound without it stays a copy each time (the control); a sound with Late lands each strike 0..lateMs after its
    // note, never before, and one without it lands on it; nothing it holds back is lost (no note left sounding)
    for (int i = 0; i < fbass::kNumSounds; i++) { const fbass::Sound &s = fbass::kSounds[i]; Rig r(i); r.fresh();
      std::vector<double> lv, land; const double gap = 0.3672;
      for (int n = 0; n < 16; n++) { const size_t at = r.out.size(); r.e.noteOn(27, 88); r.play(0.25); r.e.noteOff(27); r.play(gap - 0.25);
          long first = -1; for (size_t j = at; j < r.out.size(); j++) if (std::fabs(r.out[j]) > 3e-3f) { first = (long)(j - at); break; }
          land.push_back(first < 0 ? 1e9 : 1000.0 * first / r.sr);
          const double from = (at + std::max(0L, first)) / r.sr; if (n >= 3) lv.push_back(r.levelDb(from, from + 0.1)); }   // (the first three left out: the first starts from silence and the squeeze settles)
      double mean = 0, sd = 0; for (double v : lv) mean += v / lv.size(); for (double v : lv) sd += (v - mean) * (v - mean) / lv.size(); sd = std::sqrt(sd);
      const double lo = *std::min_element(land.begin(), land.end()), hi = *std::max_element(land.begin(), land.end());
      if (s.life > 0) expect(sd > 0.8, std::string(s.id) + ": Life: sixteen strikes of one key differ in level, strike to strike (dB, its spread)", sd);
      else { const double most = s.subDb > 0 ? 0.7 : 0.4;   // (2026-11-27: a sub louder than the string, Soft Deep's +7 dB, rings on from the strike before and adds to or takes from the next one by its phase: 0.6 dB, still under Life's 0.8)
        expect(sd < most, std::string(s.id) + ": control, no Life: sixteen strikes of one key stay within " + (s.subDb > 0 ? "0.7" : "0.4") + " dB (what is left is the string, and a loud sub, still ringing from the strike before; dB, its spread)", sd); }
      if (s.lateMs > 0) expect(lo >= 0 && hi <= s.lateMs + 3 && hi - lo > 0.4 * s.lateMs, std::string(s.id) + ": Late: each strike lands 0.." + std::to_string((int)s.lateMs) + " ms after its note and they are spread (ms: earliest, latest)", lo, hi);
      else expect(hi < 3, std::string(s.id) + ": control, no Late: every strike lands within 3 ms of its note (ms: earliest, latest)", lo, hi);
      // a chord and a flurry of notes shorter than the lateness, all let go: in a second it is all gone, nothing held back stuck
      r.fresh(); for (int k : {27, 34, 39, 43, 46}) r.e.noteOn(k, 100); r.play(0.2); for (int k : {27, 34, 39, 43, 46}) r.e.noteOff(k);
      for (int n = 0; n < 40; n++) { r.e.noteOn(30 + n % 12, 90); r.play(0.004); r.e.noteOff(30 + n % 12); r.play(0.003); }
      r.play(1.2); const double tail = r.levelDb(r.out.size() / r.sr - 0.2, r.out.size() / r.sr);
      expect(tail < -90, std::string(s.id) + ": a chord and 40 notes shorter than the lateness, all let go: silent a second later, nothing stuck (dBFS)", tail);
      if (i == 0) { r.fresh(); r.e.noteOn(27, 100); r.play(1.4); const double held = r.levelDb(1.2, 1.4);
                    expect(held > -60, "control: a note NOT let go is still sounding then (dBFS)", held); } }
    { const int played = [] { for (int i = 0; i < fbass::kNumSounds; i++) if (fbass::kSounds[i].life > 0) return i; return 0; }();
      Rig r(played); Wave first; double d = 0, sum = 0;
      for (int pass = 0; pass < 2; pass++) { r.fresh(); for (int n = 0; n < 12; n++) { r.e.noteOn(27 + n % 5, 90); r.play(0.2); r.e.noteOff(27 + n % 5); r.play(0.1); } if (!pass) first = r.out; }
      for (size_t j = 0; j < first.size(); j++) { d += ((double)first[j] - r.out[j]) * (first[j] - r.out[j]); sum += (double)first[j] * first[j]; }
      const double apart = 10 * std::log10(d / (sum + 1e-30) + 1e-30);
      expect(apart < -200, std::string(fbass::kSounds[played].id) + ": the same notes after a reset play the same samples (a render or a bounce comes out the same every time; dB apart)", apart); }
    // ---- a strike's loudness is ITS note's own: a held low E keeps its level while other keys strike over it (the third
    // review found one loudness for the whole output, stepping a held note 4 dB; -DFB_LOUD_CONTROL puts that back and fails)
    for (int i = 0; i < fbass::kNumSounds; i++) { const fbass::Sound &s = fbass::kSounds[i]; if (s.life <= 0) continue;
      Rig r(i); r.fresh(); r.e.knobs.squeeze = 0; r.e.knobs.filter = 0; r.e.knobs.drive = 0; r.e.noteOn(28, 100); r.play(0.5);
      Rig ref(i); ref.fresh(); ref.e.knobs = r.e.knobs; ref.e.noteOn(28, 100); ref.play(0.5);
      double worst = 0;
      for (int n = 0; n < 6; n++) { r.e.noteOn(64 + n, 90); r.play(0.12); r.e.noteOff(64 + n); r.play(0.38); ref.play(0.5);
          const double t = 0.5 + 0.5 * n + 0.42;   // late in each half second, the high note gone, read at the low E alone (41 Hz)
          worst = std::max(worst, std::fabs(20 * std::log10(r.tone(41.2, t, t + 0.08) / ref.tone(41.2, t, t + 0.08)))); }
      expect(worst < 1.0, std::string(s.id) + ": a held low E keeps its level while six other keys strike over it (dB, its worst step against the same E alone)", worst); }
    // ---- one lateness per instant: keys struck together land together (a chord, or the three parts on one beat in three
    // copies of the plugin), and the next instant draws afresh. -DFB_FLAM_CONTROL draws one per key and fails.
    for (int i = 0; i < fbass::kNumSounds; i++) { const fbass::Sound &s = fbass::kSounds[i]; if (s.lateMs <= 0) continue;
      // one running plugin, eight chords of three keys: when each KEY starts sounding (its light), against its note
      Rig r(i); r.fresh(); double flam = 0; std::set<int> lands; Wave L(64), R(64);
      for (int n = 0; n < 8; n++) { const int keys[3] = {28, 40, 47}; for (int k : keys) r.e.noteOn(k, 100);
          int first[3] = {-1, -1, -1};
          for (int c = 0; c < 48000 * 0.08 / 64; c++) { r.e.process(L.data(), R.data(), 64); for (int j = 0; j < 3; j++) if (first[j] < 0 && r.e.keyLevel[keys[j]] > 0) first[j] = c; }
          const int lo = std::min({first[0], first[1], first[2]}), hi = std::max({first[0], first[1], first[2]});
          flam = std::max(flam, (hi - lo) * 64000.0 / 48000); lands.insert(lo);
          for (int k : keys) r.e.noteOff(k); r.play(0.3); }
      expect(flam < 2 && lands.size() >= 4, std::string(s.id) + ": a chord of three keys lands as one (ms between its first and last key, at worst over eight chords), and the eight chords land at different times (how many)", flam, (double)lands.size());
      // ...and two copies of the plugin, clocks started together, agree on one instant (the three parts are three copies)
      Rig a(i), b(i); a.fresh(); b.fresh(); a.e.noteOn(33, 90); a.play(0.4); a.e.noteOff(33); a.play(0.834); b.play(1.234); a.e.noteOn(28, 100); b.e.noteOn(52, 100);   // (copy a played a note before: its own draws have moved on, b's have not)
      int fa = -1, fb = -1; for (int c = 0; c < 48000 * 0.08 / 64; c++) { a.e.process(L.data(), R.data(), 64); b.e.process(L.data(), R.data(), 64); if (fa < 0 && a.e.keyLevel[28] > 0) fa = c; if (fb < 0 && b.e.keyLevel[52] > 0) fb = c; }
      expect(fa == fb && fa >= 0, std::string(s.id) + ": two copies of the plugin, a different key each at one instant, land in the same 64-sample block (blocks after the note)", fa, fb); }
    // ---- SOFT (2026-11-25, his "too synthy too rough needs to soften up"): a sound with a thumb strikes with less fizz
    // above 6 kHz in its first 15 ms than the same row with the old sharp push (the control: render --thumb 0), on a low
    // key and on a high one (there the push is longer than the trip to the bridge, so it overlaps its own echo), and keeps
    // its body; a sound with less middle is down by its middleDb at 506 Hz and not at 78 Hz (the control: the same row
    // with the cut left out), and a sound without one plays the same samples either way.
    { auto fizz = [](const Wave &w, double sr, double to) { const double k = std::exp(-fbass::kTau * 6000 / sr); double z[4] = {}, hi = 0;
          for (long i = 0; i < (long)(to * sr); i++) { double x = w[i]; for (double &s : z) { s = (1 - k) * x + k * s; x -= s; } hi += x * x; } return 10 * std::log10(hi / (to * sr) + 1e-30); };
      for (int i = 0; i < fbass::kNumSounds; i++) { const fbass::Sound &s = fbass::kSounds[i];
        if (s.thumbMs > 0) for (int key : {27, 59}) {
            Rig r(i); r.fresh(); r.e.noteOn(key, 127); r.play(0.4); const double soft = fizz(r.out, r.sr, 0.015), body = r.levelDb(0.1, 0.4);
            Rig c(i); c.e.thumbTry = 0; c.fresh(); c.e.noteOn(key, 127); c.play(0.4); const double sharp = fizz(c.out, c.sr, 0.015), cbody = c.levelDb(0.1, 0.4);
            expect((soft < sharp - 6 || sharp < -90) && std::fabs(body - cbody) < 2, std::string(s.id) + ": key " + std::to_string(key) + " struck with the thumb has 6 dB less above 6 kHz in its first 15 ms than with the old sharp push, or a pluck so dark (Soft Deep, bright 0) that even the sharp push has nothing up there (under -90 dB), its body within 2 dB (dB: thumb, sharp)", soft, sharp); }
        if (s.drive <= 0) {   // Drive on a sound with none of its own: none up to 100% (his pick), then it adds drive back
            Wave at[4]; const float set[4] = {0, 1, 1.5f, 2};
            for (int j = 0; j < 4; j++) { Rig r(i); r.e.knobs.drive = set[j]; r.fresh(); for (int k : {27, 39, 46}) r.e.noteOn(k, 120); r.play(0.6); at[j] = r.out; }
            auto apart = [&](int a, int b) { double d = 0, sum = 0; for (size_t j = 0; j < at[a].size(); j++) { d += (double)(at[a][j] - at[b][j]) * (at[a][j] - at[b][j]); sum += (double)at[b][j] * at[b][j]; } return 10 * std::log10(d / (sum + 1e-30) + 1e-30); };
            expect(apart(1, 0) < -200 && apart(2, 1) > kLeastStepDb && apart(3, 2) > kLeastStepDb, std::string(s.id) + ": Drive: 0% and 100% are both none (the sound as picked), 150% and 200% each add drive (dB apart: 100 vs 150, 150 vs 200)", apart(2, 1), apart(3, 2)); }
        Rig on(i), off(i); off.e.middleTry = 0; on.fresh(); off.fresh(); on.e.noteOn(27, 100); off.e.noteOn(27, 100); on.play(1.0); off.play(1.0);
        const double f = fbass::Engine::keyHz(27), mid = 20 * std::log10(on.tone(13 * f, 0.2, 1.0) / off.tone(13 * f, 0.2, 1.0)), low = 20 * std::log10(on.tone(2 * f, 0.2, 1.0) / off.tone(2 * f, 0.2, 1.0));
        if (s.middleDb < 0) { Rig back(i); back.e.knobs.middle = -s.middleDb; back.fresh(); back.e.noteOn(27, 100); back.play(1.0); double d = 0;
            for (size_t j = 0; j < off.out.size(); j++) d = std::max(d, (double)std::fabs(back.out[j] - off.out[j]));
            expect(d == 0, std::string(s.id) + ": the MIDDLE knob at +" + std::to_string((int)-s.middleDb) + " dB puts back exactly what the sound's own cut took out (largest difference from the sound with no cut)", d); }
        if (s.middleDb < 0) expect(std::fabs(mid - s.middleDb) < 1.5 && std::fabs(low) < 0.6, std::string(s.id) + ": less middle: 506 Hz down by its middleDb, 78 Hz kept (dB: 506 Hz, 78 Hz)", mid, low);
        else { double d = 0; for (size_t j = 0; j < on.out.size(); j++) d = std::max(d, (double)std::fabs(on.out[j] - off.out[j]));
               expect(d == 0, std::string(s.id) + ": control, no middle cut: the same samples with it left out (largest difference)", d); } } }
    // ---- what it costs: all 8 voices, 48 kHz, FL's 208-frame buffer. The LEAST of three runs: a clock reading on a Mac that
    // other work is loading measures the Mac too (one run read 2.6% while six compilers ran, 0.55% alone), and the least
    // of several is the nearest a busy machine gets to the code's own cost.
    // Run on Changes and on Soft (2026-11-25: Soft adds the middle bell, one biquad after the squeeze); the dearer of the two counts.
    { double share = 0; int soft = 0; for (int s = 0; s < fbass::kNumSounds; s++) if (std::string(fbass::kSounds[s].id) == "soft") soft = s;
      for (int snd : {0, soft}) { double least = 1e9;
      for (int run = 0; run < 3; run++) { Rig r(snd); for (int k = 0; k < 8; k++) r.e.noteOn(24 + 3 * k, 110); Wave l(208), rr(208); const long blocks = (long)(4 * 48000 / 208);
          const auto t0 = std::chrono::steady_clock::now();
          for (long b = 0; b < blocks; b++) { if (b % 200 == 0) for (int k = 0; k < 8; k++) r.e.noteOn(24 + 3 * k, 110); r.e.process(l.data(), rr.data(), 208); }
          least = std::min(least, 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4.0); }
      share = std::max(share, least); }
      expect(share < 2, "all 8 voices replucked, Changes and Soft (with its middle bell): percent of one core, the least of three runs, the dearer sound; must be under 2 (stricter than the suite's aim of 3 for an amp head)", share); }
    printf("\n%d ok, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
