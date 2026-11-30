// FROST ACOUSTIC's engine: his own recorded guitar played from the keys. Header-only, no SDK, no Objective-C: the Audio
// Unit (au/AcousticAU.cpp) and the test (tools/actest.cpp) both include it.
//
// A Library is one body's recordings (src/bodies.hpp says which folder), read from his FL sample library with the suite's
// one WAV reader (FrostSuite/kit/wav.hpp). Two plugins on the same body share one Library (Library::shared).
// The Engine plays it:
//   - a note key (the body's lowKey..highKey) plays the recorded note nearest in pitch, repitched to the key (cubic
//     interpolation; the recordings are 3 semitones apart, so nothing moves more than 2);
//   - velocity picks the loudness the file was named with: up to 48 soft, up to 95 medium, above that hard (the nearest
//     loudness that was recorded when that one was not), and the files of one loudness are taken in turn;
//   - the extras (palm mutes, chks, body hits, noises) and the harmonics are on keys of their own (bodies.hpp);
//   - a note lets go when its key does (Release seconds), unless Let ring is on; extras always play to their end.
// process(), noteOn() and noteOff() never allocate or lock: they are safe on the audio thread (setLibrary sizes its
// round-robin counters once, when a body has loaded).
#pragma once
#include "bodies.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // frost::wav::readMono, the suite's one WAV reader (SUITE.md rule 6)
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace acoustic {

enum Layer { kSoft = 0, kMedium, kHard, kLayers };
inline const char *layerWord(int l) { return l == kSoft ? "soft" : l == kMedium ? "medium" : "hard"; }

// cents: how far it was recorded from the note it is named for (+ sharp), measured when it is read (centsOff, below); 0 for an
// extra, and for a note that gave no clean reading
struct Sample { std::vector<float> d; double rate = 48000; std::string name; float cents = 0; };
struct Zone { int root = 60; std::vector<Sample> layer[kLayers]; };
struct Pool { std::vector<Sample> s; };

struct Library {
    const Body *body = nullptr;
    std::string folder;            // the body's folder on this Mac
    std::vector<Zone> notes;       // by root, low to high
    std::vector<Pool> extras;      // one per body->extras row
    std::vector<Zone> harmonics;   // one per body->harmonics row (root = its pitch)
    int files = 0;                 // WAVs read
    double seconds = 0;            // their length, all together
    std::string why;               // empty: ready. Otherwise why it cannot play, in words.
};

// ---- names
// "E2", "A#3" -> MIDI (C4 = 60); -1 if it is not a note
inline int noteNumber(const std::string &s) {
    static const char *L = "C D EF G A B";
    if (s.empty()) return -1;
    const char *p = strchr(L, s[0]); if (!p || s[0] == ' ') return -1;
    int pc = (int)(p - L); size_t i = 1;
    if (i < s.size() && s[i] == '#') { pc++; i++; } else if (i < s.size() && s[i] == 'b') { pc--; i++; }
    if (i >= s.size()) return -1;
    char *end = nullptr; long oct = strtol(s.c_str() + i, &end, 10);
    if (!end || *end || oct < -1 || oct > 9) return -1;
    return (int)(oct + 1) * 12 + pc;
}
// the loudness word in a file name, or -1
inline int layerOf(const std::string &name) {
    if (name.find("(soft)") != std::string::npos) return kSoft;
    if (name.find("(medium)") != std::string::npos) return kMedium;
    if (name.find("(hard)") != std::string::npos) return kHard;
    return -1;
}
// the NN after a prefix ("Body hit " + "07 (clipped).wav" -> 7), or -1
inline int fileNumber(const std::string &name, const std::string &prefix) {
    if (name.compare(0, prefix.size(), prefix)) return -1;
    char *end = nullptr; long n = strtol(name.c_str() + prefix.size(), &end, 10);
    return end && end != name.c_str() + prefix.size() ? (int)n : -1;
}

// how one recording is read. The suite's WAV reader by default; the plugin swaps in one that also opens the .m4a copies a
// DOWNLOADED plugin carries (AudioToolbox, au/AcousticAU.cpp), so this header still needs no SDK.
using FileReader = bool (*)(const std::string &path, std::vector<float> &data, double &rate);
inline FileReader &fileReader() {
    static FileReader r = [](const std::string &p, std::vector<float> &d, double &rate) { return frost::wav::readMono(p, d, rate); };
    return r;
}
// where a downloaded copy keeps its own recordings (its bundle's Resources/samples; owner, 2026-11-23, of the plugin shop:
// "make it work in the shop"). Used only when his FL sample library does not have the body. Empty: none.
inline std::string &bundledRoot() { static std::string s; return s; }

// his FL sample library (FROST_ACOUSTIC_SAMPLES overrides it, for the tests)
inline std::string sampleRoot() {
    if (const char *e = getenv("FROST_ACOUSTIC_SAMPLES")) if (*e) return e;
    const char *h = getenv("HOME");
    return std::string(h ? h : "") + "/Music/FL Samples";
}

// ---- tuning. Owner, 2026-11-23, hearing its chords in the tiny FL: "was my guitar out of tune?". Measured: as a whole the
// Hagstrom sits 3 cents from A=440, but its recordings sit from 12 cents flat (E4) to 16 sharp (C#4) of the notes they are named
// for, so the notes of one chord disagreed by up to 28 cents. He picked "Tune it in the plugin", then "keep the untuned as a
// version": every pitched recording is measured once, here, and the engine plays it nudged onto its note while IN TUNE is on
// (Engine::inTune, the plugin's knob, on by default); off, each one plays exactly as he recorded it. The files are not touched.
//
// centsOff: how far `x` sits from `midi`, in cents (+ sharp): the lag at which the sound best matches itself, searched 1.5
// semitones either side of the named pitch and read to a fraction of a sample, over the ringing part of the note (0.45 s in,
// 0.6 s long) or, for a short one, just after the pick. false, `out` untouched, when it gives no clean reading.
inline bool centsOff(const std::vector<float> &x, double rate, int midi, float &out) {
    const double hz = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
    const int lo = (int)std::floor(rate / (hz * std::pow(2.0, 1.5 / 12))), hi = (int)std::ceil(rate / (hz * std::pow(2.0, -1.5 / 12)));
    for (int pass = 0; pass < 2; pass++) {
        const long a = (long)((pass == 0 ? 0.45 : 0.06) * rate);
        const long W = std::min((long)((pass == 0 ? 0.6 : 0.25) * rate), (long)x.size() - a - (long)std::ceil(rate / hz * 1.2) - 2);
        if (W < (long)(0.08 * rate)) continue;
        std::vector<double> d; d.reserve((size_t)(hi - lo + 3)); double e = 0;
        for (long i = 0; i < W; i++) e += (double)x[a + i] * x[a + i];
        for (int L = lo - 1; L <= hi + 1; L++) { double s = 0; for (long i = 0; i < W; i++) { const double v = (double)x[a + i] - x[a + i + L]; s += v * v; } d.push_back(s); }
        size_t best = 1; for (size_t k = 1; k + 1 < d.size(); k++) if (d[k] < d[best]) best = k;
        if (best == 1 || best + 2 == d.size()) continue;          // at the edge of the search: not a clean reading
        if (d[best] / (2 * e + 1e-12) > 0.2) continue;             // it does not repeat cleanly there (a buzz, noise)
        const double y0 = d[best - 1], y1 = d[best], y2 = d[best + 1], off = (y0 - y2) / (2 * (y0 - 2 * y1 + y2));
        out = (float)(1200.0 * std::log2(rate / (lo - 1 + (double)best + off) / hz));
        return true;
    }
    return false;
}
inline void measure(Zone &z) { for (auto &layer : z.layer) for (auto &s : layer) { float c; if (centsOff(s.d, s.rate, z.root, c)) s.cents = c; } }

// ---- reading a body
inline std::vector<std::string> wavsIn(const std::filesystem::path &dir) {
    std::vector<std::string> out; std::error_code ec;
    for (auto &e : std::filesystem::directory_iterator(dir, ec)) {
        std::string n = e.path().filename().string();
        bool sound = n.size() > 4 && (n.compare(n.size() - 4, 4, ".wav") == 0 || n.compare(n.size() - 4, 4, ".m4a") == 0);
        if (e.is_regular_file(ec) && sound && n[0] != '.') out.push_back(n);
    }
    std::sort(out.begin(), out.end());
    return out;
}
inline bool readInto(Library &lib, const std::filesystem::path &file, std::vector<Sample> &to) {
    Sample s; s.name = file.filename().string();
    if (!fileReader()(file.string(), s.d, s.rate)) return false;
    lib.files++; lib.seconds += s.d.size() / s.rate;
    to.push_back(std::move(s));
    return true;
}
inline std::shared_ptr<Library> load(const Body &body, const std::string &root = sampleRoot()) {
    auto lib = std::make_shared<Library>();
    lib->body = &body;
    namespace fs = std::filesystem;
    fs::path dir = fs::path(root) / body.folder; lib->folder = dir.string();
    std::error_code ec;
    if (!fs::is_directory(dir, ec) && !bundledRoot().empty() && fs::is_directory(fs::path(bundledRoot()) / body.folder, ec)) {
        dir = fs::path(bundledRoot()) / body.folder; lib->folder = dir.string();   // a downloaded copy: the recordings it carries
    }
    if (!fs::is_directory(dir, ec)) { lib->why = "Its recordings are not on this Mac: " + dir.string(); return lib; }
    // notes: one folder per pitch
    std::vector<std::string> pitches;
    for (auto &e : fs::directory_iterator(dir / "1 Notes", ec)) if (e.is_directory(ec)) pitches.push_back(e.path().filename().string());
    std::sort(pitches.begin(), pitches.end());
    for (auto &p : pitches) {
        int root = noteNumber(p); if (root < 0) continue;
        Zone z; z.root = root;
        for (auto &n : wavsIn(dir / "1 Notes" / p)) { int l = layerOf(n); readInto(*lib, dir / "1 Notes" / p / n, z.layer[l < 0 ? kMedium : l]); }
        measure(z);
        if (!z.layer[0].empty() || !z.layer[1].empty() || !z.layer[2].empty()) lib->notes.push_back(std::move(z));
    }
    std::sort(lib->notes.begin(), lib->notes.end(), [](const Zone &a, const Zone &b) { return a.root < b.root; });
    // the extras and the harmonics, by file name
    for (int i = 0; i < body.nExtras; i++) {
        const Extra &x = body.extras[i]; Pool pool;
        for (auto &n : wavsIn(dir / x.folder)) {
            int k = fileNumber(n, x.prefix);
            if (k < 0 || (x.from && (k < x.from || k > x.to))) continue;
            readInto(*lib, dir / x.folder / n, pool.s);
        }
        lib->extras.push_back(std::move(pool));
    }
    for (int i = 0; i < body.nHarmonics; i++) {
        const Harmonic &h = body.harmonics[i]; Zone z; z.root = h.midi;
        for (auto &n : wavsIn(dir / "6 Harmonics")) if (fileNumber(n, h.prefix) >= 0) { int l = layerOf(n); readInto(*lib, dir / "6 Harmonics" / n, z.layer[l < 0 ? kMedium : l]); }
        measure(z);
        lib->harmonics.push_back(std::move(z));
    }
    if (lib->notes.empty()) lib->why = "No notes found in " + (dir / "1 Notes").string();
    return lib;
}
// one Library per body folder for the whole process: a second plugin on the same body shares the first one's memory.
// Blocking (it reads the files); never call it on the audio thread.
inline std::shared_ptr<const Library> shared(const Body &body, const std::string &root = sampleRoot()) {
    static std::mutex m; static std::map<std::string, std::weak_ptr<const Library>> cache;
    std::string key = root + "/" + body.folder;
    { std::lock_guard<std::mutex> g(m); if (auto l = cache[key].lock()) return l; }
    std::shared_ptr<const Library> l = load(body, root);
    std::lock_guard<std::mutex> g(m);
    if (auto had = cache[key].lock()) return had;   // another plugin finished first
    if (l->why.empty()) cache[key] = l;               // a failed read is not kept: the next plugin tries again
    return l;
}

// ---- playing it
inline int layerFor(int vel) { return vel <= 48 ? kSoft : vel <= 95 ? kMedium : kHard; }

class Engine {
public:
    enum { kVoices = 48 };
    // the knobs (the plugin sets them before each process)
    float volumeDb = 0;      // -36..+12
    float release = 0.35f;   // seconds for a let-go note to fall 60 dB
    float velSens = 0.5f;    // 0: every velocity the same level within its loudness; 1: velocity 1 is 24 dB down
    bool letRing = false;    // notes ring on after their key is let go
    bool inTune = true;      // each recording nudged onto the note it is named for (Sample::cents); false: exactly as recorded

    float keyLevel[128] = {};   // each key's loudest voice in the last process() (0..1): the window lights from it

    void prepare(double sampleRate) { sr = sampleRate; allOff(); }
    // the library to play (nullptr: silent). Voices of the old one stop at once.
    void setLibrary(const Library *l) {
        allOff(); lib = l && l->why.empty() ? l : nullptr;
        if (lib) { rrNotes.assign(lib->notes.size() * kLayers, 0); rrExtras.assign(lib->extras.size(), 0); rrHarm.assign(lib->harmonics.size() * kLayers, 0); }
    }
    const Library *library() const { return lib; }

    void noteOn(int key, int vel) {
        if (!lib || key < 0 || key > 127) return;
        if (vel <= 0) { noteOff(key); return; }
        const Body &b = *lib->body;
        double v = std::min(1.0, vel / 127.0);
        float g = (float)std::pow(10.0, -velSens * 24.0 * (1 - v) / 20.0);
        for (int i = 0; i < b.nExtras; i++) if (b.extras[i].key == key) {
            auto &pool = lib->extras[i].s; if (pool.empty()) return;
            start(&pool[rrExtras[i]++ % pool.size()], key, 1.0, g, kExtra); return;
        }
        for (int i = 0; i < b.nHarmonics; i++) if (b.harmonics[i].key == key) {
            int l = pickLayer(lib->harmonics[i], layerFor(vel)); if (l < 0) return;
            choke(key); auto &files = lib->harmonics[i].layer[l];
            const Sample *hs = &files[rrHarm[i * kLayers + l]++ % files.size()];
            start(hs, key, tune(hs), g, kHarmonic); return;
        }
        if (key < b.lowKey || key > b.highKey || lib->notes.empty()) return;
        int z = nearestZone(key), l = pickLayer(lib->notes[z], layerFor(vel)); if (l < 0) return;
        choke(key);
        auto &files = lib->notes[z].layer[l];
        const Sample *ns = &files[rrNotes[z * kLayers + l]++ % files.size()];
        start(ns, key, std::pow(2.0, (key - lib->notes[z].root) / 12.0) * tune(ns), g, kNote);
    }
    void noteOff(int key) {
        if (letRing) return;
        for (auto &v : voice) if (v.s && v.key == key && v.kind != kExtra && !v.releasing) { v.releasing = true; v.coef = releaseCoef(release); }
    }
    void allOff() { for (auto &v : voice) v.s = nullptr; for (float &k : keyLevel) k = 0; }

    // n frames, mono (the recordings are one pickup), written to L and, if given, R
    void process(float *L, float *R, int n) {
        for (float &k : keyLevel) k = 0;
        std::fill(L, L + n, 0.0f);
        float vol = 0.5f * (float)std::pow(10.0, volumeDb / 20.0);   // the files peak near -1 dBFS: half leaves room for chords
        for (auto &v : voice) {
            if (!v.s) continue;
            const float *d = v.s->d.data(); const double len = (double)v.s->d.size();
            float peak = 0;
            for (int i = 0; i < n; i++) {
                if (v.pos >= len - 1) { v.s = nullptr; break; }
                long k = (long)v.pos; float t = (float)(v.pos - k);
                float y0 = k > 0 ? d[k - 1] : 0, y1 = d[k], y2 = d[k + 1], y3 = k + 2 < (long)len ? d[k + 2] : 0;
                float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                float y = ((c3 * t + c2) * t + c1) * t + y1;
                float a = v.gain * v.env;
                L[i] += y * a * vol; peak = std::max(peak, std::fabs(y) * a);
                v.pos += v.step;
                if (v.releasing) { v.env *= v.coef; if (v.env < 1e-4f) { v.s = nullptr; break; } }
            }
            keyLevel[v.key] = std::max(keyLevel[v.key], std::min(1.0f, peak));
        }
        if (R) std::memcpy(R, L, n * sizeof(float));
    }

    int voicesPlaying() const { int c = 0; for (auto &v : voice) c += v.s != nullptr; return c; }
    // what the last noteOn started (the test reads it): the file's name, and how far it was repitched in semitones
    const Sample *last = nullptr; int lastShift = 0;

private:
    enum Kind { kNote, kExtra, kHarmonic };
    struct Voice { const Sample *s = nullptr; double pos = 0, step = 1; float gain = 1, env = 1, coef = 1; int key = 0, kind = kNote; bool releasing = false; unsigned long age = 0; };

    // the speed that puts a recording on its note (1: as recorded)
    double tune(const Sample *s) const { return inTune ? std::pow(2.0, -s->cents / 1200.0) : 1.0; }
    float releaseCoef(float seconds) const { return (float)std::exp(std::log(1e-3) / (std::max(0.005f, seconds) * sr)); }
    // a key struck again lets its last sound go quickly, as a string does when it is picked again
    void choke(int key) { for (auto &v : voice) if (v.s && v.key == key && v.kind != kExtra) { v.releasing = true; v.coef = releaseCoef(0.02f); } }
    int nearestZone(int key) const {
        int best = 0;
        for (int i = 1; i < (int)lib->notes.size(); i++) {
            int d = std::abs(lib->notes[i].root - key), bd = std::abs(lib->notes[best].root - key);
            if (d < bd || (d == bd && lib->notes[i].root > key)) best = i;   // a tie is taken from above (moved down)
        }
        return best;
    }
    static int pickLayer(const Zone &z, int want) {
        for (int d = 0; d < kLayers; d++) for (int s : {want + d, want - d}) if (s >= 0 && s < kLayers && !z.layer[s].empty()) return s;
        return -1;
    }
    void start(const Sample *s, int key, double ratio, float gain, int kind) {
        Voice *v = nullptr;
        for (auto &x : voice) if (!x.s) { v = &x; break; }
        if (!v) {   // all busy: the oldest letting-go voice, else the oldest
            for (auto &x : voice) if (x.releasing && (!v || x.age < v->age)) v = &x;
            if (!v) for (auto &x : voice) if (!v || x.age < v->age) v = &x;
        }
        *v = Voice{s, 0, ratio * s->rate / sr, gain, 1, 1, key, kind, false, ++clock};
        last = s; lastShift = (int)std::lround(12 * std::log2(ratio));
    }

    double sr = 48000;
    const Library *lib = nullptr;
    Voice voice[kVoices];
    unsigned long clock = 0;
    std::vector<int> rrNotes, rrExtras, rrHarm;
};

}  // namespace acoustic
