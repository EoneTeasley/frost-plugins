// FROST SAMPLER's player: an instrument Frost Sampler recorded, played from the keys by FROST ACOUSTIC'S ENGINE
// (../../FrostAcoustic/src/acoustic.hpp, included by path: its Engine, its Library, its reader of a body's folder; a fix
// there fixes both). Header-only C++17, namespace frostsampler, no Apple or Audio Unit code.
//
// Frost Acoustic knows its instruments as rows written in its own source (bodies.hpp). A recorded instrument has no such
// row, so one is made here at run time from the list it was recorded with (src/note_list.hpp): its tuning, the keys its
// extras and harmonics sit on, its folder. Then Frost Acoustic's own load() reads the folder.
//
// THE KEYS (the same plan as the checkerboard Hagstrom's): notes on C2 (36) to B6 (95), each repitched from the nearest
// recorded pitch; the mutes, body hits and noises on C1 (24) upward, one key a line, in the list's order; the harmonics on
// C7 (96) upward, in pitch order.
//
// HIS PICK, 2026-11-24: "from the keyboard a key plays the string with the recording nearest that note (a tie goes to the
// lower fret)". Where two strings hold one pitch (a guitar's E4: G string fret 9, open high E) the list files both in the
// pitch's folder; here the lower fret's takes are kept for the key and the other string's are set aside by name
// (otherString), for the click on the 3D model that comes with the model.
#pragma once
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include "recorder.hpp"   // readMarker: which list a folder was recorded with

namespace frostsampler {

inline constexpr int kFirstExtraKey = 24, kLowNoteKey = 36, kHighNoteKey = 95, kFirstHarmonicKey = 96;

struct Recorded;
inline std::unique_ptr<Recorded> loadRecordedWith(const std::string &root, const std::string &name, const NoteList &list);

// A recorded instrument, ready for Frost Acoustic's engine.
struct Recorded {
    std::string name;                         // its folder's name
    NoteList list;
    acoustic::Body body{};                    // the row Frost Acoustic's load() reads
    std::shared_ptr<acoustic::Library> lib;   // its recordings; lib->why says why it cannot play
    std::vector<std::string> otherString;     // takes of a pitch's higher-fret string, set aside from the keys
    int keysWithSound = 0;

    Recorded() = default;
    Recorded(const Recorded &) = delete;      // body points into the strings below
    Recorded &operator=(const Recorded &) = delete;

private:
    friend std::unique_ptr<Recorded> loadRecordedWith(const std::string &, const std::string &, const NoteList &);
    std::deque<std::string> words;            // the body's strings
    std::vector<acoustic::Extra> extras;
    std::vector<acoustic::Harmonic> harmonics;
    const char *keep(const std::string &s) { words.push_back(s); return words.back().c_str(); }
};

// Read instrument `name` from `root` (where instrument folders live), recorded with `list`. Blocking: never on the
// audio thread.
inline std::unique_ptr<Recorded> loadRecordedWith(const std::string &root, const std::string &name, const NoteList &list) {
    auto r = std::make_unique<Recorded>();
    r->name = name; r->list = list;

    // the row: its extras (one key a line, in the list's order) and its harmonics (in pitch order)
    const NoteList &l = r->list;
    int key = kFirstExtraKey;
    std::vector<int> harm;
    for (int i = 0; i < l.size(); i++) {
        const LineInfo &li = l.info[i];
        if (li.kind == Kind::Muted || li.kind == Kind::Noise) r->extras.push_back({key++, r->keep(upper(li.name)), r->keep(li.folder), r->keep(li.name + " "), 0, 0});
        else if (li.kind == Kind::Harmonic && l.lines[i].midi >= 0) harm.push_back(i);
    }
    std::stable_sort(harm.begin(), harm.end(), [&](int a, int b) { return l.lines[a].midi < l.lines[b].midi; });
    key = kFirstHarmonicKey;
    for (int i : harm) r->harmonics.push_back({key++, r->keep(noteWithOctave(l.lines[i].midi)), r->keep(l.info[i].name + " "), l.lines[i].midi});
    acoustic::Body &b = r->body;
    b.id = r->keep(l.id + ":" + name); b.name = r->keep(name); b.folder = r->keep(name);
    int strings = 0;
    for (int i = 0; i < l.size(); i++) if (l.info[i].fret == 0 && l.info[i].string >= 0 && l.info[i].string < 6) { b.tuning[l.info[i].string] = l.lines[i].midi; strings = std::max(strings, l.info[i].string + 1); }
    b.frets = 20; b.lowKey = kLowNoteKey; b.highKey = kHighNoteKey;
    b.extras = r->extras.data(); b.nExtras = (int)r->extras.size();
    b.harmonics = r->harmonics.data(); b.nHarmonics = (int)r->harmonics.size();
    b.model = "";

    r->lib = acoustic::load(b, root);   // Frost Acoustic's own reader
    if (!r->lib->why.empty()) return r;

    // a tie goes to the lower fret: of the lines that share a pitch, only the lowest fret's takes stay on the key
    for (acoustic::Zone &z : r->lib->notes) {
        int best = -1, sharing = 0;
        for (int i = 0; i < l.size(); i++) if (l.info[i].kind == Kind::Note && l.lines[i].midi == z.root && l.info[i].fret >= 0) {
            sharing++;
            if (best < 0 || l.info[i].fret < l.info[best].fret) best = i;
        }
        if (sharing < 2) continue;
        const std::string mine = l.info[best].name + " ";
        bool any = false;
        for (auto &layer : z.layer) for (auto &s : layer) any = any || s.name.compare(0, mine.size(), mine) == 0;
        if (!any) continue;   // the lower fret was not recorded: the other string's takes play
        for (auto &layer : z.layer) {
            std::vector<acoustic::Sample> kept;
            for (auto &s : layer) { if (s.name.compare(0, mine.size(), mine) == 0) kept.push_back(std::move(s)); else r->otherString.push_back(s.name); }
            layer = std::move(kept);
        }
    }
    r->lib->notes.erase(std::remove_if(r->lib->notes.begin(), r->lib->notes.end(), [](const acoustic::Zone &z) { return z.layer[0].empty() && z.layer[1].empty() && z.layer[2].empty(); }), r->lib->notes.end());
    if (r->lib->notes.empty()) r->lib->why = "No notes found in " + r->lib->folder;
    for (int k = 0; k < 128; k++) {
        bool sound = !r->lib->notes.empty() && k >= b.lowKey && k <= b.highKey;
        for (int i = 0; i < b.nExtras; i++) if (b.extras[i].key == k) sound = !r->lib->extras[i].s.empty();
        for (int i = 0; i < b.nHarmonics; i++) if (b.harmonics[i].key == k) sound = !r->lib->harmonics[i].layer[0].empty() || !r->lib->harmonics[i].layer[1].empty() || !r->lib->harmonics[i].layer[2].empty();
        r->keysWithSound += sound;
    }
    return r;
}

// The same, the list read from the folder's "Frost Sampler.txt" (or named by `listId`).
inline std::unique_ptr<Recorded> loadRecorded(const std::string &root, const std::string &name, const std::string &listId = "") {
    NoteList list;
    const std::string id = listId.empty() ? readMarker(root + "/" + name).list : listId;
    if (id.empty() || !findList(id, list)) {
        auto r = std::make_unique<Recorded>(); r->name = name; r->lib = std::make_shared<acoustic::Library>();
        r->lib->why = id.empty() ? "\"" + name + "\" was not recorded by Frost Sampler (it has no " + kMarkerFile + ")." : "\"" + name + "\" was recorded with a list this plugin does not have: " + id;
        return r;
    }
    return loadRecordedWith(root, name, list);
}

// the instruments Frost Sampler has saved under `root`, newest first (folders that hold its "Frost Sampler.txt")
inline std::vector<std::string> recordedInstruments(const std::string &root) {
    namespace fs = std::filesystem; std::error_code ec;
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    for (auto &e : fs::directory_iterator(root, ec)) {
        const fs::path marker = e.path() / kMarkerFile;
        if (e.is_directory(ec) && fs::exists(marker, ec)) found.push_back({fs::last_write_time(marker, ec), e.path().filename().string()});
    }
    std::sort(found.rbegin(), found.rend());
    std::vector<std::string> names; for (auto &f : found) names.push_back(f.second);
    return names;
}

}  // namespace frostsampler
