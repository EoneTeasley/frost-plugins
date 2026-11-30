// FROST SAMPLER's cutter: finds every pluck in a recording of a real instrument and where each one should be cut, so the
// one-shots can be filed and played. Header-only C++17, namespace frostsampler, no Apple or Audio Unit code.
//
// It is the four scripts that cut his checkerboard Hagstrom's 17-minute take on 2026-11-23 (guitar-events.mjs and
// guitar-cut.mjs, in that session's scratch folder), moved into C++ so the plugin can do it itself. tools/cuttest.cpp
// re-cuts that take with it and grades every cut against the 189 one-shots those scripts made.
//
//   findPlucks(x, n, rate)   every pluck: when it starts, how loud (10 ms RMS peak), how long it sounds, and its three
//                            note readings (the votes)
//   judge(p, line)           ONE note judge: the three readings, as votes, through Frost Booth Sheet's judgeVotes
//                            against the line of the list the pluck was recorded for
//   cutPluck(...)            where its one-shot starts (5 ms before the attack) and ends (the sound has died, the next
//                            pluck starts, or the longest a one-shot of its kind may be)
//   refusal(p, kind, line)   why a pluck cannot become a one-shot of its kind on that line (too quiet, not the line's
//                            note by judge(), too short), or None; keep() is "no refusal"
//   strengthWords(peaks)     soft / medium / hard by thirds of a group's loudness
//
// What it does NOT decide: which line of the recording list a pluck belongs to. On 2026-11-23 that was a table of times
// written by hand for that one take (tools/cuttest.cpp keeps it as the stand-in); in the plugin it is the line of the
// list he is on when he plays it (src/session.hpp).
//
// findPlucks is made of four steps the recording session also runs one at a time while he plays, so what it counts live
// is what gets cut: levels() (loudness in 10 ms steps), floorOf() (the room's noise), onsets() (where plucks start) and
// measure() (one pluck's loudness, length and readings).
//
// The pitch of a pluck is Frost Tuner's pitch finder (../../FrostTuner/src/frost_tuner.hpp), included by path, never a
// copy (FrostSuite SUITE.md rule 1). The note judge and the list's Line are Frost Booth Sheet's
// (../../FrostBoothSheet/src/booth_sheet.hpp), by path too: "what note was this pluck" has one owner, judgeVotes.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>
#include "../../FrostTuner/src/frost_tuner.hpp"
#include "../../FrostBoothSheet/src/booth_sheet.hpp"

namespace frostsampler {

// The numbers that found the Hagstrom's plucks. Changing one changes every instrument: tools/cuttest.cpp says what it did.
struct CutSettings {
    double hopS = 0.01;            // loudness is read in 10 ms steps
    float jumpDb = 9;              // a pluck: the level jumps this far over the quietest of the previous 150 ms ...
    double lookBackS = 0.15;
    float overFloorDb = 15;        // ... and stands this far over the room's own noise
    double refractoryS = 0.15;     // no second pluck inside 150 ms
    double mergeS = 0.35;          // two starts closer than this are one pluck (a pick's double strike, a buzz)
    double peakWithinS = 0.30;     // its loudness is the loudest 10 ms step in the first 300 ms
    float endOverFloorDb = 8;      // it has stopped sounding when it stays under floor + 8 dB ...
    double endHoldS = 0.20;        // ... for 200 ms
    double attackFrac = 0.10;      // the attack starts where the sound first reaches 10% of its first 300 ms' peak
    double preRollS = 0.005;       // a one-shot starts 5 ms before that
    double tailS = 0.25;           // and runs 250 ms past where it stopped sounding
    double gapBeforeNextS = 0.01;  // but ends 10 ms before the next pluck
    double pitchAtS[3] = {0.12, 0.30, 0.60};   // where the note is read, after the start
    int pitchReadings = 3;         // how many of those are read (1 = the scripts' way: 120 ms alone)
    // A HARMONIC is read every 20 ms from 40 to 600 ms instead (29 readings): a weak high harmonic flips between its note
    // and notes a twelfth and more below from one moment to the next, and three readings can miss the note altogether
    // (Hagstrom take, 963.35 s: E5 in 4 of 17 clear readings, none of them at 120, 300 or 600 ms). It is how Frost
    // Booth Sheet itself listens: many readings. judge() still wants the note in its own octave among them.
    double harmonicFromS = 0.04, harmonicToS = 0.60, harmonicEveryS = 0.02;
    float minClarity = 0.85f;      // a reading counts when Frost Tuner is this sure it is one note

    // What is kept, by kind (the 2026-11-23 scripts' numbers). Quieter or shorter plucks are false starts, string noise or
    // a pluck stopped early.
    float noteMinDb = -40;         // a note: at least this loud ...
    double noteMinSoundS = 1.0;    // ... sounding at least 1 s, and with a clear note
    float mutedMinDb = -30;        // a palm mute, a muted strum, a body hit
    float noiseMinDb = -40;        // squeaks, scrapes, taps (they are quiet by nature)
    float harmonicMinDb = -36;     // a harmonic: at least this loud ...
    double harmonicMinSoundS = 0.5;// ... sounding at least 0.5 s, and with a clear note
    double noteMaxS = 8, mutedMaxS = 3, noiseMaxS = 3, harmonicMaxS = 6;   // the longest one-shot of each kind
    double fadeInS = 0.002, fadeOutS = 0.03;   // a written one-shot fades in over 2 ms and out over 30 ms (a quarter of it at most)
};

enum class Kind { Note, Muted, Noise, Harmonic };

struct Pluck {
    int index = 0;
    size_t onset = 0;        // sample where the level jumped (a 10 ms step's start)
    float peakDb = -120;     // the loudest 10 ms RMS step in its first 300 ms, dBFS
    double soundS = 0;       // from the onset until it stopped sounding
    // The note readings that came back clear (120, 300 and 600 ms in; a harmonic's, every 20 ms). They are VOTES and
    // nothing else: the cutter never names a pluck's note by itself. judge() counts them through Frost Booth Sheet's
    // judgeVotes against a line.
    static constexpr int kMaxReadings = 32;
    int readings = 0;
    int readMidi[kMaxReadings] = {};
    float readCents[kMaxReadings] = {};

    void votes(int v[12]) const {
        for (int k = 0; k < 12; k++) v[k] = 0;
        for (int i = 0; i < readings; i++) v[((readMidi[i] % 12) + 12) % 12]++;
    }
};

// What one pluck was, for the words on the window: the verdict (Counted = the line's note NAME was read), whether that
// note was read in the line's own octave, and the note to show (midi -1: no clear reading) with how far that reading sat
// from it.
struct Heard { boothsheet::Verdict verdict = boothsheet::Verdict::CountedNoPitch; int midi = -1; float cents = 0; bool octave = true; };

// THE note judge. The pluck's readings are the votes; boothsheet::judgeVotes says whether the line's note name was among
// them (with three readings it never answers WrongNote, that needs four, so a line with a note is kept only on Counted).
// On top of the name, the OCTAVE: Booth Sheet counts a right name in any octave, which is right for a count but not for
// a sampler, where the open low E and the 12th-fret E are two lines of one list. So a pluck is the line's note only when
// one reading is that note in its own octave. Measured on the Hagstrom take: 104 of his 105 notes have such a reading,
// and not one names the octave above its own (the finder's slips go DOWN).
inline Heard judge(const Pluck &p, const boothsheet::Line &line) {
    int v[12], best = 0; p.votes(v);
    Heard h; h.verdict = boothsheet::judgeVotes(line, v, &best);
    auto pc = [](int m) { return ((m % 12) + 12) % 12; };
    const bool named = line.midi >= 0 && h.verdict == boothsheet::Verdict::Counted;   // judgeVotes' own answer: the name was read
    const int want = named ? pc(line.midi) : best;
    h.octave = line.midi < 0;
    // the reading to show: the line's own note when it was read, else the nearest reading of its name, else the name read most
    for (int i = 0; i < p.readings; i++) {
        if (pc(p.readMidi[i]) != want) continue;
        const bool exact = named && p.readMidi[i] == line.midi;
        if (h.midi < 0 || exact || (named && !h.octave && std::abs(p.readMidi[i] - line.midi) < std::abs(h.midi - line.midi))) { h.midi = p.readMidi[i]; h.cents = p.readCents[i]; }
        if (exact) { h.octave = true; break; }
    }
    return h;
}

struct Cut { size_t start = 0, end = 0; float peak = 0; bool clipped = false; };
enum class Refusal { None, TooQuiet, WrongNote, WrongOctave, TooShort };

constexpr float kTopHz = 1400.f;   // the highest note the cutter will name (see findPlucks)

class Cutter {
public:
    explicit Cutter(CutSettings s = {}) : set(s) {}

    // The room's noise findPlucks found: the level that 10% of the recording's 10 ms steps are quieter than.
    float floorDb = -120;

    std::vector<Pluck> findPlucks(const float *x, size_t n, double rate) {
        const std::vector<float> db = levels(x, n, rate);
        if (db.empty()) return {};
        floorDb = floorOf(db);
        return findPlucksOver(x, n, rate, db.data(), db.size(), floorDb);
    }

    // The same, with the room's noise given: one stretch of a take that was paused (its noise is the whole take's).
    std::vector<Pluck> findPlucksOver(const float *x, size_t n, double rate, const float *db, size_t nh, float floor) const {
        const std::vector<size_t> m = onsets(db, nh, floor);
        frosttune::Analyser an; an.prepare(rate);
        std::vector<Pluck> out;
        for (size_t i = 0; i < m.size(); i++) {
            Pluck p = measure(an, x, n, rate, db, nh, floor, m[i], i + 1 < m.size() ? m[i + 1] : nh);
            p.index = (int)i;
            out.push_back(p);
        }
        return out;
    }

    size_t hopSamples(double rate) const { return (size_t)std::lround(rate * set.hopS); }
    const CutSettings &settings() const { return set; }
    // How long after a pluck starts everything measure() needs of it has come in: its loudness, and its note readings
    // (each reading is 100 ms of sound from its moment on) when the line it is for has a note to read.
    double secondsToMeasure(Kind k, bool readsNote) const {
        double last = 0;
        if (readsNote && k == Kind::Harmonic) last = set.harmonicToS;
        else if (readsNote) for (int i = 0; i < set.pitchReadings; i++) last = std::max(last, set.pitchAtS[i]);
        return std::max(set.peakWithinS, readsNote ? last + kReadWindowS : 0.0);
    }
    static constexpr double kReadWindowS = 0.1;

    // Loudness in 10 ms steps, dB.
    std::vector<float> levels(const float *x, size_t n, double rate) const {
        const size_t hop = hopSamples(rate);
        const size_t nh = hop ? n / hop : 0;
        std::vector<float> db(nh);
        for (size_t h = 0; h < nh; h++) db[h] = stepDb(x + h * hop, hop);
        return db;
    }
    static float stepDb(const float *x, size_t hop) {
        double s = 0;
        for (size_t i = 0; i < hop; i++) s += (double)x[i] * x[i];
        return (float)(10 * std::log10(s / hop + 1e-12));
    }
    // The room's noise: the level that 10% of the steps are quieter than.
    static float floorOf(std::vector<float> s) {
        if (s.empty()) return -120;
        const size_t k = (size_t)(s.size() * 0.1);
        std::nth_element(s.begin(), s.begin() + k, s.end());
        return s[k];
    }

    // The steps where plucks start. `after`: a step already known to start a pluck; only later steps are looked at, and
    // it stands as the pluck before them (so a session can carry on from the last pluck it judged and get the plucks
    // the whole take gives). -1: from the beginning.
    std::vector<size_t> onsets(const float *db, size_t nh, float floor, long after = -1) const {
        const size_t back = steps(set.lookBackS), refr = steps(set.refractoryS), merge = steps(set.mergeS);
        std::vector<size_t> on;
        long last = after >= 0 ? after : -1000000000L;
        // the first steps look back over what there is (a take that starts a moment before a pluck still finds it
        // where it starts, not lookBackS later: 2026-11-25, a pluck 0.05 s after the plugin started was cut 0.1 s late)
        for (size_t h = after >= 0 ? (size_t)after + 1 : 1; h < nh; h++) {
            float mn = 1e9f;
            for (size_t k = h > back ? h - back : 0; k < h; k++) mn = std::min(mn, db[k]);
            if (db[h] - mn >= set.jumpDb && db[h] >= floor + set.overFloorDb && (long)h - last >= (long)refr) { on.push_back(h); last = (long)h; }
        }
        std::vector<size_t> m;
        long kept = after >= 0 ? after : -1000000000L;
        for (size_t h : on) { if ((long)h - kept < (long)merge) continue; m.push_back(h); kept = (long)h; }
        return m;
    }

    // One pluck: it starts at step `h`; `end` is the next pluck's step, or how many steps there are.
    // `k`: the kind of line it was played for, which says how its note is read (readNotes).
    Pluck measure(frosttune::Analyser &an, const float *x, size_t n, double rate, const float *db, size_t nh, float floor, size_t h, size_t end, Kind k = Kind::Note) const {
        const size_t hop = hopSamples(rate), within = steps(set.peakWithinS), hold = steps(set.endHoldS);
        end = std::min(end, nh);
        Pluck p; p.onset = h * hop;
        size_t ph = h;
        for (size_t k = h; k < std::min(end, h + within); k++) if (db[k] > p.peakDb) { p.peakDb = db[k]; ph = k; }
        size_t e = ph;
        for (; e < end; e++) {
            bool quiet = true;
            for (size_t k = e; k < std::min(end, e + hold); k++) if (db[k] > floor + set.endOverFloorDb) { quiet = false; break; }
            if (quiet) break;
        }
        p.soundS = (double)(e - h) * set.hopS;
        readNotes(an, x, n, rate, p, k);
        return p;
    }

    // Read pluck `p`'s note, as votes. Three readings, because 120 ms in a pluck's attack can still read an octave or a
    // fifth low (Hagstrom take, 544.5 s: C3 at 120 ms, G4 at 300 and 600 ms; G4 was played). A harmonic: every 20 ms.
    void readNotes(frosttune::Analyser &an, const float *x, size_t n, double rate, Pluck &p, Kind k = Kind::Note) const {
        p.readings = 0;
        auto read = [&](double dt) {
            if (p.readings >= Pluck::kMaxReadings) return;
            frosttune::Reading r = readAt(an, x, n, rate, p.onset + (size_t)(dt * rate));
            // Frost Tuner calls a note over its 1250 Hz top unpitched, but its search reaches the lag that is
            // 1333 Hz at 48 kHz: a guitar's highest harmonic (E6, 1319 Hz) is still read right, so a clear one counts.
            if (!(r.hz >= frosttune::kMinHz && r.hz <= kTopHz && r.clarity > set.minClarity)) return;
            const frosttune::Note note = frosttune::nearest(r.hz, 440);   // Frost Tuner's own nearest note and cents
            p.readMidi[p.readings] = note.midi; p.readCents[p.readings] = note.cents; p.readings++;
        };
        if (k == Kind::Harmonic) { const int steps = (int)std::lround((set.harmonicToS - set.harmonicFromS) / set.harmonicEveryS); for (int i = 0; i <= steps; i++) read(set.harmonicFromS + i * set.harmonicEveryS); }
        else for (int ri = 0; ri < set.pitchReadings; ri++) read(set.pitchAtS[ri]);
    }

    // Where pluck `p`'s one-shot starts and ends. `nextOnset` is the next pluck's onset (or n); `maxS` the longest a
    // one-shot of its kind may be (a note 8 s, a mute 3 s, a harmonic 6 s).
    Cut cutPluck(const float *x, size_t n, double rate, const Pluck &p, size_t nextOnset, double maxS) const {
        Cut c;
        const size_t t0 = p.onset, tNext = std::min(nextOnset, n);
        float pkA = 0;
        for (size_t k = t0; k < std::min(tNext, t0 + (size_t)(set.peakWithinS * rate)); k++) pkA = std::max(pkA, std::fabs(x[k]));
        size_t a = t0;
        while (a < tNext && std::fabs(x[a]) < pkA * set.attackFrac) a++;
        const size_t pre = (size_t)(set.preRollS * rate);
        c.start = a > pre ? a - pre : 0;
        const size_t soundEnd = (size_t)((onsetS(p, rate) + p.soundS + set.tailS) * rate);
        const size_t gap = (size_t)(set.gapBeforeNextS * rate);
        c.end = std::min({tNext > gap ? tNext - gap : 0, soundEnd, c.start + (size_t)(maxS * rate)});
        if (c.end < c.start) c.end = c.start;
        for (size_t k = c.start; k < c.end; k++) c.peak = std::max(c.peak, std::fabs(x[k]));
        c.clipped = c.peak >= 0.98f;
        return c;
    }

    // Why pluck `p` cannot become a one-shot of kind `k` on `line`, or None when it can. Every kind must be loud enough;
    // a note or a harmonic must also be the line's note by judge(), name and octave (a line with no note to check, midi
    // -1, passes), and ring long enough. The order is the order the reasons are told in: a sound too quiet to keep is not a wrong note.
    Refusal refusal(const Pluck &p, Kind k, const boothsheet::Line &line) const {
        if (p.peakDb < minDb(k)) return Refusal::TooQuiet;
        if (k == Kind::Note || k == Kind::Harmonic) {
            const Heard h = judge(p, line);
            if (h.verdict != boothsheet::Verdict::Counted) return Refusal::WrongNote;
            if (!h.octave) return Refusal::WrongOctave;
            if (p.soundS < minSoundS(k)) return Refusal::TooShort;
        }
        return Refusal::None;
    }
    // Whether pluck `p` is good enough to become a one-shot of kind `k` on `line`.
    bool keep(const Pluck &p, Kind k, const boothsheet::Line &line) const { return refusal(p, k, line) == Refusal::None; }
    // How loud and how long a pluck of kind `k` must be.
    float minDb(Kind k) const { return k == Kind::Note ? set.noteMinDb : k == Kind::Muted ? set.mutedMinDb : k == Kind::Noise ? set.noiseMinDb : set.harmonicMinDb; }
    double minSoundS(Kind k) const { return k == Kind::Note ? set.noteMinSoundS : k == Kind::Harmonic ? set.harmonicMinSoundS : 0; }
    // The longest a one-shot of kind `k` may be (cutPluck's maxS).
    double maxSeconds(Kind k) const {
        return k == Kind::Note ? set.noteMaxS : k == Kind::Muted ? set.mutedMaxS : k == Kind::Noise ? set.noiseMaxS : set.harmonicMaxS;
    }

private:
    CutSettings set;
    size_t steps(double s) const { return (size_t)std::lround(s / set.hopS); }
    static double onsetS(const Pluck &p, double rate) { return (double)p.onset / rate; }

    // Frost Tuner's reading of the window that starts at sample `from` (its newest needFull samples end there + a window).
    static frosttune::Reading readAt(frosttune::Analyser &an, const float *x, size_t n, double rate, size_t from) {
        const size_t win = (size_t)(rate * kReadWindowS), warm = (size_t)(rate * 0.05);
        if (from + win > n) return {};
        const size_t s0 = from > warm ? from - warm : 0;
        an.clear();
        an.push(x + s0, nullptr, (int)(from + win - s0));
        return an.analyse();
    }
};

// soft / medium / hard for each of a group's plucks, by thirds of the group ranked by loudness (quietest first).
inline std::vector<std::string> strengthWords(const std::vector<float> &peaks) {
    std::vector<size_t> order(peaks.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return peaks[a] < peaks[b]; });
    std::vector<std::string> w(peaks.size());
    for (size_t r = 0; r < order.size(); r++) {
        double f = (double)r / order.size();
        w[order[r]] = f < 1.0 / 3 ? "soft" : f < 2.0 / 3 ? "medium" : "hard";
    }
    return w;
}

// One sound to file: where it sits in the take, and its name.
struct OneShot {
    int line = -1;           // the line of the list it was played for (-1: no list, a test's stand-in)
    Kind kind = Kind::Note;
    std::string folder, group, file;   // "1 Notes/E2", "E2", "E2 01 (soft).wav"
    size_t onset = 0, start = 0, end = 0;   // samples in the take
    float gain = 1;          // its group's loudest one-shot comes out at -1 dBFS
    float peak = 0;          // its own peak, before the gain
    bool clipped = false, byHand = false;
    std::string strength;    // soft / medium / hard, for notes and harmonics
};

// Number, name and level the one-shots (given in the order played). Those filed under one name are one group (a note
// played in two stretches, body hits that share a folder): numbered through, soft / medium / hard by thirds of the
// group for notes and harmonics, and the group's loudest set to -1 dBFS.
inline void nameOneShots(std::vector<OneShot> &shots) {
    std::vector<std::string> order; std::vector<std::vector<size_t>> groups;
    for (size_t i = 0; i < shots.size(); i++) {
        const std::string key = shots[i].folder + "/" + shots[i].group;
        size_t g = 0; while (g < order.size() && order[g] != key) g++;
        if (g == order.size()) { order.push_back(key); groups.emplace_back(); }
        groups[g].push_back(i);
    }
    for (const std::vector<size_t> &idx : groups) {
        float gmax = 0; std::vector<float> pk;
        for (size_t i : idx) { gmax = std::max(gmax, shots[i].peak); pk.push_back(shots[i].peak); }
        const std::vector<std::string> words = strengthWords(pk);
        const bool worded = shots[idx[0]].kind == Kind::Note || shots[idx[0]].kind == Kind::Harmonic;
        for (size_t n = 0; n < idx.size(); n++) {
            OneShot &s = shots[idx[n]];
            s.gain = gmax > 0 ? std::pow(10.f, -1 / 20.f) / gmax : 1;
            s.strength = worded ? words[n] : std::string();
            char num[8]; snprintf(num, sizeof num, "%02zu", n + 1);
            s.file = s.group + " " + num + (worded ? " (" + words[n] + ")" : "") + (s.clipped ? " (clipped)" : "") + ".wav";
        }
    }
}

// One one-shot as it is written to a file: its stretch of the take at its gain, faded in and out so nothing clicks
// (the 2026-11-23 scripts' 2 ms and 30 ms).
inline std::vector<float> renderOneShot(const float *take, const OneShot &s, double rate, const CutSettings &set = {}) {
    const size_t n = s.end > s.start ? s.end - s.start : 0;
    std::vector<float> out(n);
    const size_t fi = (size_t)(set.fadeInS * rate), fo = std::min((size_t)(set.fadeOutS * rate), n / 4);
    for (size_t k = 0; k < n; k++) {
        float g = s.gain;
        if (k < fi) g *= (float)k / (float)fi;
        if (fo && k > n - fo) g *= (float)(n - k) / (float)fo;
        out[k] = take[s.start + k] * g;
    }
    return out;
}

}  // namespace frostsampler
