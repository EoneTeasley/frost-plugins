// FROST PIANO: a RECORDED piano. Real notes of a real piano, read from a folder of WAVs with an SFZ map beside them (the
// usual shape of a free piano pack, so most packs drop in). Header-only; read by src/piano.hpp.
// His verdict on the first, strings-only build, 2026-11-23: "not even close it needs to sound more real ... it sounds
// very keyboardy". A modelled string has no hammer and no wooden case; a recording has both.
//
// What is read from the .sfz (anything else in it is ignored, and tools/pianotest.cpp lists what was): <control>
// default_path; <global>/<group>/<region> with sample, lokey, hikey, key, pitch_keycenter, lovel, hivel, loop_mode,
// loop_start, loop_end, tune, volume. Each WAV is read with the suite's one reader (kit/wav.hpp), its two sides kept
// apart when it has two: he heard that the video "has more air" and asked "could it be some kind of stereo effect?", and
// measured it was: the video's left and right differ at every pitch, bass included, with no delay between them, which is
// two microphones on a real piano. This pack is that too; reading it as mono threw its room away.
// For every zone the note's own natural fall (dB a second) is measured once, at load: it lets a looped bass note go on
// dying after its loop starts, and lets a piano's row ask for a shorter ring than the recorded piano had.
//
// THE SHOP COPY (2026-11-25, "Yes, pack them in"): a downloaded plugin has no ~/Music/FL Samples, so it carries the pack
// inside itself, as AAC (.m4a beside the same .sfz, which still names .wav). When the pack is not in the sample library it
// is read from bundledRoot() instead, through fileReader(): both are set by the plugin (au/PianoAU.cpp, AudioToolbox), so
// this header still needs no Apple framework (it is also built for the web). tools/ship.sh packs that copy.
#pragma once
#include "../../FrostSuite/kit/wav.hpp"   // frost::wav::readMono (SUITE.md rule 6)
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace piano {

struct Take { std::vector<float> d, r; double rate = 44100; std::string name; };   // d: left (or the one side), r: right, empty for a mono file
struct Zone {
    int lokey = 0, hikey = 127, lovel = 1, hivel = 127, root = 60;
    float tuneCents = 0, volumeDb = 0;
    long loopStart = 0, loopEnd = 0; bool loop = false;
    int take = -1;
    float fall = 20;    // the recorded note's own fall, dB a second, measured over its first seconds
};
struct Recorded {
    std::string folder, why;         // why: empty when ready, else why it cannot play, in words
    std::vector<Take> takes;
    std::vector<Zone> zones;
    std::vector<std::string> skipped;   // opcodes in the map that this reader does not use
    int files = 0; double seconds = 0;
    // the zone for a key struck this hard (the nearest loudness when none covers it); nullptr if no zone has the key
    const Zone *find(int key, int vel) const {
        const Zone *best = nullptr; int miss = 1 << 20;
        for (auto &z : zones) {
            if (key < z.lokey || key > z.hikey) continue;
            int m = vel < z.lovel ? z.lovel - vel : vel > z.hivel ? vel - z.hivel : 0;
            if (m < miss) { miss = m; best = &z; }
        }
        return best;
    }
};

// how one recording is read, its sides kept apart. The suite's WAV reader by default; the plugin swaps in one that also
// opens the .m4a copies a DOWNLOADED plugin carries (au/PianoAU.cpp), as Frost Acoustic's does.
using FileReader = bool (*)(const std::string &path, std::vector<std::vector<float>> &sides, double &rate);
inline FileReader &fileReader() {
    static FileReader r = [](const std::string &p, std::vector<std::vector<float>> &c, double &rate) { return frost::wav::readChannels(p, c, rate); };
    return r;
}
// where a downloaded copy keeps its own recordings (its bundle's Resources/samples, laid out as the sample library is).
// Used only when the sample library does not have the pack. Empty: none.
inline std::string &bundledRoot() { static std::string s; return s; }
// the recording a map names: that file, or (a map says .wav, a downloaded copy carries .m4a) the same name as .m4a
inline bool readTake(const std::string &file, std::vector<std::vector<float>> &sides, double &rate) {
    if (fileReader()(file, sides, rate)) return true;
    const size_t n = file.size();
    return n > 4 && file.compare(n - 4, 4, ".wav") == 0 && fileReader()(file.substr(0, n - 4) + ".m4a", sides, rate);
}

// "60", "c4", "D#3" -> a key number; -1 if it is neither
inline int sfzKey(const std::string &v) {
    if (v.empty()) return -1;
    if (isdigit((unsigned char)v[0])) return atoi(v.c_str());
    static const int semis[7] = {9, 11, 0, 2, 4, 5, 7};   // a b c d e f g
    int letter = tolower((unsigned char)v[0]) - 'a'; if (letter < 0 || letter > 6) return -1;
    size_t i = 1; int n = semis[letter];
    if (i < v.size() && v[i] == '#') { n++; i++; } else if (i < v.size() && v[i] == 'b') { n--; i++; }
    if (i >= v.size()) return -1;
    return (atoi(v.c_str() + i) + 1) * 12 + n;
}

// how fast a recorded note dies: the slope of its level (50 ms steps) from 0.4 s to `until` seconds, dB a second
inline float fallOf(const Take &t, double until) {
    const long step = (long)(0.05 * t.rate), from = (long)(0.4 * t.rate), to = std::min((long)t.d.size(), (long)(until * t.rate));
    double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
    for (long at = from; at + step <= to; at += step) {
        double e = 0; for (long i = at; i < at + step; i++) e += (double)t.d[i] * t.d[i];
        double x = (double)at / t.rate, y = 10 * std::log10(e / step + 1e-20);
        sx += x; sy += y; sxx += x * x; sxy += x * y; n++;
    }
    if (n < 4) return 40;   // too short to measure: a high note, gone in well under a second
    double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    return (float)std::min(120.0, std::max(2.0, -slope));
}

inline std::shared_ptr<Recorded> loadRecorded(const std::string &folder, const std::string &sfzName) {
    auto lib = std::make_shared<Recorded>(); lib->folder = folder;
    std::ifstream in(folder + "/" + sfzName);
    if (!in) { lib->why = "Its recordings are not on this Mac: " + folder; return lib; }
    using Ops = std::map<std::string, std::string>;
    Ops global, group, region; std::string path; int level = 0;   // 1 control, 2 global, 3 group, 4 region
    std::map<std::string, int> takeOf; std::map<std::string, int> unknown;
    auto finish = [&] {
        if (level != 4) return;
        Ops o = global; for (auto &kv : group) o[kv.first] = kv.second; for (auto &kv : region) o[kv.first] = kv.second;
        region.clear();
        auto has = [&](const char *k) { return o.count(k) > 0; };
        if (!has("sample")) return;
        Zone z;
        if (has("key")) z.lokey = z.hikey = z.root = sfzKey(o["key"]);
        if (has("lokey")) z.lokey = sfzKey(o["lokey"]);
        if (has("hikey")) z.hikey = sfzKey(o["hikey"]);
        if (has("pitch_keycenter")) z.root = sfzKey(o["pitch_keycenter"]);
        if (has("lovel")) z.lovel = atoi(o["lovel"].c_str());
        if (has("hivel")) z.hivel = atoi(o["hivel"].c_str());
        if (has("tune")) z.tuneCents = (float)atof(o["tune"].c_str());
        if (has("volume")) z.volumeDb = (float)atof(o["volume"].c_str());
        if (has("loop_start")) z.loopStart = atol(o["loop_start"].c_str());
        if (has("loop_end")) z.loopEnd = atol(o["loop_end"].c_str());
        z.loop = has("loop_mode") && o["loop_mode"].rfind("loop_", 0) == 0 && z.loopEnd > z.loopStart + 16;
        if (z.lokey < 0 || z.hikey < z.lokey || z.root < 0) return;
        std::string file = path + o["sample"]; std::replace(file.begin(), file.end(), '\\', '/');
        auto found = takeOf.find(file);
        if (found == takeOf.end()) {
            Take t; t.name = file;
            std::vector<std::vector<float>> sides;
            if (!readTake(folder + "/" + file, sides, t.rate) || sides.empty()) return;
            t.d = std::move(sides[0]); if (sides.size() > 1) t.r = std::move(sides[1]);
            lib->files++; lib->seconds += t.d.size() / t.rate;
            found = takeOf.emplace(file, (int)lib->takes.size()).first;
            lib->takes.push_back(std::move(t));
        }
        z.take = found->second;
        const Take &t = lib->takes[z.take];
        if (z.loop && z.loopEnd >= (long)t.d.size()) z.loopEnd = (long)t.d.size() - 2;
        if (z.loop && z.loopEnd <= z.loopStart + 16) z.loop = false;
        z.fall = fallOf(t, z.loop ? std::min(4.0, z.loopStart / t.rate - 0.1) : 4.0);
        lib->zones.push_back(z);
    };
    static const char *known[] = {"sample", "lokey", "hikey", "key", "pitch_keycenter", "lovel", "hivel", "loop_mode", "loop_start", "loop_end", "tune", "volume", "default_path"};
    std::string line;
    while (std::getline(in, line)) {
        size_t note = line.find("//"); if (note != std::string::npos) line.erase(note);
        size_t at = 0;
        while (at < line.size()) {
            if (isspace((unsigned char)line[at])) { at++; continue; }
            if (line[at] == '<') {
                size_t close = line.find('>', at); if (close == std::string::npos) break;
                std::string head = line.substr(at + 1, close - at - 1);
                finish();
                if (head == "control") level = 1; else if (head == "global") { level = 2; global.clear(); group.clear(); }
                else if (head == "group") { level = 3; group.clear(); } else if (head == "region") { level = 4; region.clear(); } else level = 0;
                at = close + 1; continue;
            }
            size_t eq = line.find('=', at); if (eq == std::string::npos) break;
            std::string name = line.substr(at, eq - at);
            // the value runs to the next " word=" (a sample's file name may hold spaces) or the end of the line
            size_t end = line.size(), next = eq + 1;
            while ((next = line.find('=', next)) != std::string::npos) {
                size_t w = next; while (w > eq + 1 && (isalnum((unsigned char)line[w - 1]) || line[w - 1] == '_')) w--;
                if (w < next && w > eq + 1 && isspace((unsigned char)line[w - 1])) { end = w; break; }
                next++;
            }
            std::string value = line.substr(eq + 1, end - eq - 1);
            while (!value.empty() && isspace((unsigned char)value.back())) value.pop_back();
            bool is = false; for (const char *k : known) is = is || name == k;
            if (!is) unknown[name]++;
            if (name == "default_path") path = value;
            else if (level == 2) global[name] = value; else if (level == 3) group[name] = value; else if (level == 4) region[name] = value;
            at = end;
        }
    }
    finish();
    for (auto &kv : unknown) lib->skipped.push_back(kv.first + " x" + std::to_string(kv.second));
    if (lib->zones.empty()) lib->why = "No notes could be read from " + folder + "/" + sfzName;
    return lib;
}

// where recorded pianos live: his FL sample library (FROST_PIANO_SAMPLES overrides it, for the tests)
inline std::string sampleRoot() {
    if (const char *e = getenv("FROST_PIANO_SAMPLES")) if (*e) return e;
    const char *h = getenv("HOME");
    return std::string(h ? h : "") + "/Music/FL Samples";
}

// One library per folder for the whole process, kept for its life: every plugin on the same piano shares its memory,
// and the audio thread may hold a plain pointer to it. Blocking (it reads the files): never call on the audio thread.
// A folder that could not be read is tried again next time. His sample library first; when the pack is not there, the
// copy a downloaded plugin carries (bundledRoot()). With neither, the library's own `why` is what the window says.
inline const Recorded *recordedIn(const std::string &relative, const std::string &sfzName) {
    static std::mutex m; static std::map<std::string, std::shared_ptr<Recorded>> kept, failed;
    const std::string folder = sampleRoot() + "/" + relative;
    std::lock_guard<std::mutex> g(m);
    auto have = kept.find(folder);
    if (have != kept.end()) return have->second.get();
    auto lib = loadRecorded(folder, sfzName);
    if (lib->why.empty()) { kept[folder] = lib; return lib.get(); }
    if (!bundledRoot().empty()) {
        const std::string inside = bundledRoot() + "/" + relative;
        have = kept.find(inside);
        if (have != kept.end()) return have->second.get();
        auto own = loadRecorded(inside, sfzName);
        if (own->why.empty()) { kept[inside] = own; return own.get(); }
    }
    // The FIRST failure is the one kept, for the life of the process: an engine holds a plain pointer to it to read its
    // `why`. (Until 2026-11-25 each new failure replaced the last, which freed the one an engine still held whenever a
    // second plugin, or a second piano on the same pack, tried the folder again.)
    auto &first = failed[folder];
    if (!first) first = lib;
    return first.get();
}

}  // namespace piano
