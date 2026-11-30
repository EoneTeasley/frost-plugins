// FROST BOOTH SHEET: the session sheet and the pluck finder. Header-only C++17, no Audio Unit or Apple code.
//
// The sheet is the recording list for sampling his acoustic guitar (2026-11-23), laid out like a voice-acting booth
// script: one LINE per sound, each with its cue (the note), where to play it, how many TAKES and how loud each take is.
// The plugin listens to the mic: each pluck is a HIT (HitFinder, on the audio thread). The window waits a moment after
// a hit, asks the Frost Tuner's pitch finder what note rang (../../FrostTuner/src/frost_tuner.hpp, included by path,
// never copied: FrostSuite SUITE.md rule 1) and judges it against the line (judge()).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace boothsheet {

// ---------------------------------------------------------------- the sheet

enum class Loud { Soft, Medium, Hard, Any };
struct Line {
    const char *cue;        // what to play, big on the card ("A#2", "PALM MUTE E")
    const char *where;      // where / how ("A string, 1st fret")
    const char *section;    // the sheet's section heading
    int midi;               // the note it should ring at; -1 = no pitch check (muted, body hits, noises)
    int takes;              // how many takes
    bool dynamics;          // takes go soft, medium, hard in equal groups; false = any loudness
};

// Order and wording are the recording list in his FL project (Acoustic Guitar Samples/Reference/Recording list.txt).
// The order is the SAVED order (the Line parameter is an index): append, never insert.
inline constexpr Line kLines[] = {
    {"E2",  "low E string, open",       "NOTES", 40, 9, true},
    {"G2",  "low E string, 3rd fret",   "NOTES", 43, 9, true},
    {"A#2", "A string, 1st fret",       "NOTES", 46, 9, true},
    {"C#3", "A string, 4th fret",       "NOTES", 49, 9, true},
    {"E3",  "D string, 2nd fret",       "NOTES", 52, 9, true},
    {"G3",  "G string, open",           "NOTES", 55, 9, true},
    {"A#3", "G string, 3rd fret",       "NOTES", 58, 9, true},
    {"C#4", "B string, 2nd fret",       "NOTES", 61, 9, true},
    {"E4",  "high E string, open",      "NOTES", 64, 9, true},
    {"G4",  "high E string, 3rd fret",  "NOTES", 67, 9, true},
    {"A#4", "high E string, 6th fret",  "NOTES", 70, 9, true},
    {"C#5", "high E string, 9th fret",  "NOTES", 73, 9, true},
    {"E5",  "high E string, 12th fret", "NOTES", 76, 9, true},
    {"PALM MUTE E", "low E open, palm on the strings by the bridge", "MUTED", -1, 3, true},
    {"PALM MUTE A", "A string open, palm by the bridge",             "MUTED", -1, 3, true},
    {"PALM MUTE D", "D string open, palm by the bridge",             "MUTED", -1, 3, true},
    {"CHK DOWN", "fretting hand mutes all 6 strings, strum DOWN", "MUTED", -1, 3, true},
    {"CHK UP",   "fretting hand mutes all 6 strings, strum UP",   "MUTED", -1, 3, true},
    {"KICK",  "thumb on the side of the body, low down", "BODY HITS", -1, 3, true},
    {"SNARE", "fingers slapped on the top by the bridge", "BODY HITS", -1, 3, true},
    {"TAP",   "knuckle tap on the top",                   "BODY HITS", -1, 3, true},
    {"CLICK", "fingernail tap on the top",                "BODY HITS", -1, 3, true},
    {"FRET SQUEAK", "slide a finger along a wound string", "NOISES", -1, 5, false},
    {"PICK SCRAPE", "pick scraped down the low E",          "NOISES", -1, 2, false},
    {"HARMONIC E3", "low E string, touch over the 12th fret", "HARMONICS", 52, 3, true},
    {"HARMONIC B3", "low E string, touch over the 7th fret",  "HARMONICS", 59, 3, true},
    {"HARMONIC E4", "low E string, touch over the 5th fret",  "HARMONICS", 64, 3, true},
    {"HARMONIC E5", "high E string, touch over the 12th fret", "HARMONICS", 76, 3, true},
    {"HARMONIC B5", "high E string, touch over the 7th fret",  "HARMONICS", 83, 3, true},
    {"HARMONIC E6", "high E string, touch over the 5th fret",  "HARMONICS", -1, 3, true},   // 1319 Hz: past the finder's 1250
};
inline constexpr int kLineCount = (int)(sizeof(kLines) / sizeof(kLines[0]));
inline constexpr int kMaxTakes = 9;

// how loud take `t` (0-based) of a line should be
inline Loud loudFor(const Line &l, int t) {
    if (!l.dynamics) return Loud::Any;
    int g = std::max(1, l.takes / 3);
    return t < g ? Loud::Soft : t < 2 * g ? Loud::Medium : Loud::Hard;
}
inline const char *loudWord(Loud x) {
    return x == Loud::Soft ? "SOFT" : x == Loud::Medium ? "MEDIUM" : x == Loud::Hard ? "HARD" : "ANY WAY";
}
// A SHEET is one recording list as data: any instrument's lines, read the same way. This plugin's own list is kSheet
// (kLines above, word for word). Frost Sampler (../../FrostSampler/src/note_list.hpp, 2026-11-24) grows out of this
// plugin and includes this file by path: it reads kSheet and its own lists per instrument through Sheet, and judges
// every pluck with judgeVotes below. Do not rename, move or fork Sheet, kSheet, HitFinder or judgeVotes without
// changing Frost Sampler in the same change.
struct Sheet {
    const char *id;           // a name that never changes (saved sessions name their list by it)
    const char *instrument;   // what it records, in words
    const Line *lines;
    int count;
};
inline constexpr Sheet kSheet = {"booth-sheet-2026-11-23", "Acoustic guitar: the first list", kLines, kLineCount};

inline int totalTakes(const Sheet &s) { int n = 0; for (int i = 0; i < s.count; i++) n += s.lines[i].takes; return n; }
// takes done before line `line`, take `take`
inline int takesDone(const Sheet &s, int line, int take) {
    int n = 0; for (int i = 0; i < std::min(line, s.count); i++) n += s.lines[i].takes;
    return n + (line < s.count ? take : 0);
}
// this plugin's own list
inline int totalTakes() { return totalTakes(kSheet); }
inline int takesDone(int line, int take) { return takesDone(kSheet, line, take); }

inline const char *noteName(int midi) {
    static const char *names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[((midi % 12) + 12) % 12];
}

// ---------------------------------------------------------------- judging a hit

enum class Verdict { Counted, CountedNoPitch, WrongNote };
// heardMidi: the nearest note the pitch finder heard after the hit, or -1 when it heard no clear note.
// A right note in another octave counts (the finder can jump an octave on a low string's attack); a clear note with
// another name does not; no clear note counts (a muted or very short pluck), marked so the sheet says it was not checked.
inline Verdict judge(const Line &l, int heardMidi) {
    if (l.midi < 0) return Verdict::Counted;
    if (heardMidi < 0) return Verdict::CountedNoPitch;
    return (heardMidi - l.midi) % 12 == 0 ? Verdict::Counted : Verdict::WrongNote;
}

// The window does not judge on one reading: the pitch finder can name a wrong octave or a stray note in a string's
// first moments (measured 2026-11-23: 2 of 9 loud low-E plucks read A#1 / E1 at 0.22 s). It collects a vote per reading
// over the first kListen seconds after a hit, by note name, and judges on all of them:
//   the line's own note named even once -> Counted; at least kSure readings and none of them the line's note -> WrongNote
//   (best = the note heard most); fewer readings than that -> CountedNoPitch.
constexpr double kListen = 0.6;
constexpr int kSure = 4;
inline Verdict judgeVotes(const Line &l, const int votes[12], int *best = nullptr) {
    int n = 0, b = 0;
    for (int k = 0; k < 12; k++) { n += votes[k]; if (votes[k] > votes[b]) b = k; }
    if (best) *best = b;
    if (l.midi < 0) return Verdict::Counted;
    if (votes[l.midi % 12] > 0) return Verdict::Counted;
    return n >= kSure ? Verdict::WrongNote : Verdict::CountedNoPitch;
}

// ---------------------------------------------------------------- finding hits (audio thread)

// A hit is a sharp rise: a fast envelope jumping well above a slow one, above a floor, at least kGap after the last
// hit. Its loudness is the peak over the next 60 ms. Cheap: two one-pole followers and a compare per sample.
class HitFinder {
public:
    static constexpr float kFloorDb = -50.f;     // quieter than this is never a hit
    static constexpr float kRiseDb = 6.f;        // the fast envelope this far over the slow one
    static constexpr float kGap = 0.15f;         // seconds between hits, at least

    void prepare(double sr) {
        rate = sr;
        fa = coef(0.0003); fr = coef(0.012); sa = coef(0.015); sr_ = coef(0.25); mr = coef(0.6);
        floorLin = std::pow(10.f, kFloorDb / 20); rise = std::pow(10.f, kRiseDb / 20);
        gapN = (int)(kGap * sr); peakN = (int)(0.06 * sr);
        reset();
    }
    void reset() { fast = slow = meter = 0; since = gapN; peakLeft = 0; peak = 0; }

    // mono (or the mean of two channels) in; counts hits
    void process(const float *a, const float *b, int n) {
        for (int i = 0; i < n; i++) {
            float x = std::fabs(b ? 0.5f * (a[i] + b[i]) : a[i]);
            fast += (x > fast ? fa : fr) * (x - fast);
            slow += (x > slow ? sa : sr_) * (x - slow);
            meter = x > meter ? x : meter + mr * (x - meter);
            if (since < gapN) since++;
            if (peakLeft > 0) {
                peak = std::max(peak, x);
                if (--peakLeft == 0) {
                    lastPeakDb.store(20 * std::log10(std::max(peak, 1e-6f)), std::memory_order_relaxed);
                    hits.fetch_add(1, std::memory_order_release);
                }
            } else if (since >= gapN && fast > floorLin && fast > rise * slow + 1e-7f) {
                since = 0; peakLeft = peakN; peak = x;
            }
        }
        levelDb.store(20 * std::log10(std::max(meter, 1e-6f)), std::memory_order_relaxed);
    }

    std::atomic<uint32_t> hits{0};          // hits found so far (the window counts the change)
    std::atomic<float> lastPeakDb{-120};    // the newest hit's peak, dBFS
    std::atomic<float> levelDb{-120};       // the input meter: peak, falling slowly

private:
    float coef(double secs) const { return (float)(1 - std::exp(-1 / (secs * rate))); }
    double rate = 48000;
    float fa = 0, fr = 0, sa = 0, sr_ = 0, mr = 0, floorLin = 0, rise = 2;
    float fast = 0, slow = 0, meter = 0, peak = 0;
    int since = 0, gapN = 0, peakLeft = 0, peakN = 0;
};

}  // namespace boothsheet
