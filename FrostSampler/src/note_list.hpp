// FROST SAMPLER's note lists: what to record, per instrument, as DATA. Header-only C++17, namespace frostsampler.
//
// A list is Frost Booth Sheet's own kind of sheet (boothsheet::Line and boothsheet::Sheet, included by path from
// ../../FrostBoothSheet/src/booth_sheet.hpp, never a copy): the recording session reads any list the same way Booth
// Sheet reads its one. On top of each line a list says what kind of sound it is (which of the cutter's rules keeps
// it), where its one-shots are filed, and which string and fret it is (for the 3D model and the player).
//
//   fromSheet(boothsheet::kSheet)   Booth Sheet's own 30 lines, read from its header as they stand (the Hagstrom's list)
//   fromInstrument(kInstruments[i]) his pick of 2026-11-24: every string on its own at frets 0, 3, 6, 9, 12, plus
//                                   frets 15 and 18 on the two highest (34 notes on a guitar), 9 plucks each; then,
//                                   for a guitar, the mutes, body hits, noises and harmonics, which are Booth Sheet's
//                                   own lines read from its header
//   allLists()                      every list there is; findList(id) finds one by its id
//
// A NEW INSTRUMENT IS ONE ROW of kInstruments (its strings, low to high, as MIDI notes): no code.
//
// WHERE THE SOUNDS ARE FILED is Frost Acoustic's layout, because its engine is what will play them
// (../../FrostAcoustic/src/bodies.hpp says it at its top; acoustic.hpp reads it): "1 Notes/<pitch>/" holds a pitch's
// plucks, whose file names end "NN (soft|medium|hard).wav"; the extras sit in "2 Palm mutes", "3 Chk (muted strums)",
// "4 Body hits", "5 Noises (squeaks, scrapes, taps)" and "6 Harmonics", told apart by the start of the file name. The
// folder names are read from Frost Acoustic's own rows and a note name becomes a number by its own noteNumber, so the
// two cannot drift apart unseen (tools/sessiontest checks each list against Frost Acoustic's reader).
#pragma once
#include <cstdlib>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include "cutter.hpp"   // Kind; it brings in Booth Sheet's Line, Sheet and judgeVotes
#include "../../FrostAcoustic/src/acoustic.hpp"   // the layout's owner: noteNumber, kBodies, the extras' folders

namespace frostsampler {

// What a list adds to one of Booth Sheet's lines.
struct LineInfo {
    Kind kind = Kind::Note;   // which of the cutter's rules keeps its plucks
    std::string folder;       // where its one-shots are filed, inside the instrument's folder ("1 Notes/E2")
    std::string name;         // their file name before the number ("E2" -> "E2 01 (soft).wav"); no two lines share one
    int string = -1;          // which string, counted from the lowest (0), or -1: not one fretted note
    int fret = -1;            // which fret (0 = open), or -1
};

struct NoteList {
    std::string id;            // never changes: a saved session names its list by it
    std::string instrument;    // what it records, in words
    std::vector<boothsheet::Line> lines;   // Booth Sheet's lines: cue, where, section, note, takes, soft/medium/hard
    std::vector<LineInfo> info;            // one per line

    int size() const { return (int)lines.size(); }
    // The list as one of Booth Sheet's sheets, so its own counting (totalTakes, takesDone, loudFor) works on any list.
    boothsheet::Sheet sheet() const { return {id.c_str(), instrument.c_str(), lines.data(), size()}; }

    // Add a line. The words are kept by the list (and by its copies), so a Line's pointers stay good.
    void add(const std::string &cue, const std::string &where, const std::string &section, int midi, int takes, bool dynamics, LineInfo li) {
        if (!words) words = std::make_shared<std::deque<std::string>>();
        auto keep = [&](const std::string &s) { words->push_back(s); return words->back().c_str(); };
        lines.push_back({keep(cue), keep(where), keep(section), midi, takes, dynamics});
        info.push_back(std::move(li));
    }
    // Add one of Booth Sheet's own lines as it stands (its words live in Booth Sheet's header).
    void add(const boothsheet::Line &line, LineInfo li) { lines.push_back(line); info.push_back(std::move(li)); }

private:
    std::shared_ptr<std::deque<std::string>> words;
};

// "PALM MUTE E" -> "Palm mute E": a cue as a file name (the first letter and single letters stay capitals)
inline std::string fileWords(const std::string &cue) {
    std::string out; size_t i = 0;
    while (i < cue.size()) {
        size_t j = cue.find(' ', i); if (j == std::string::npos) j = cue.size();
        std::string w = cue.substr(i, j - i);
        bool isNote = !w.empty() && w[0] >= 'A' && w[0] <= 'G' && (w.size() == 1 || w.find_first_of("0123456789#") != std::string::npos);
        if (!isNote) for (size_t k = (out.empty() ? 1 : 0); k < w.size(); k++) w[k] = (char)tolower((unsigned char)w[k]);
        out += (out.empty() ? "" : " ") + w;
        i = j + 1;
    }
    return out;
}

// Booth Sheet's sections, as the cutter's kinds: a body hit is kept by the same rule as a muted strum.
inline Kind kindOfSection(const std::string &section) {
    return section == "NOTES" ? Kind::Note : section == "NOISES" ? Kind::Noise : section == "HARMONICS" ? Kind::Harmonic : Kind::Muted;
}

inline std::string noteWithOctave(int midi) { return std::string(boothsheet::noteName(midi)) + std::to_string(midi / 12 - 1); }

// ---------------------------------------------------------------- Frost Acoustic's layout
inline constexpr const char *kNotesFolder = "1 Notes";          // acoustic.hpp reads "1 Notes/<pitch>/"
inline constexpr const char *kHarmonicsFolder = "6 Harmonics";  // and "6 Harmonics"
// The folder Frost Acoustic keeps one kind of extra in: the folder of its first row whose files start with `words`
// ("Palm mute" -> "2 Palm mutes"). Empty if it has no such row.
inline std::string extrasFolder(const std::string &words) {
    const acoustic::Body &b = acoustic::kBodies[0];
    for (int i = 0; i < b.nExtras; i++) if (std::string(b.extras[i].prefix).compare(0, words.size(), words) == 0) return b.extras[i].folder;
    return {};
}
// Where a line that is not a fretted note is filed, and under what name.
inline LineInfo sheetLineInfo(const boothsheet::Line &ln) {
    LineInfo li; li.kind = kindOfSection(ln.section); li.name = fileWords(ln.cue);
    const std::string cue = ln.cue, section = ln.section;
    if (li.kind == Kind::Note) li.folder = std::string(kNotesFolder) + "/" + (ln.midi >= 0 ? noteWithOctave(ln.midi) : li.name);
    else if (li.kind == Kind::Harmonic) li.folder = kHarmonicsFolder;
    else if (li.kind == Kind::Noise) li.folder = extrasFolder("Noise");
    else li.folder = extrasFolder(section == "BODY HITS" ? "Body hit" : cue.compare(0, 3, "CHK") == 0 ? "Chk" : "Palm mute");
    if (li.folder.empty()) li.folder = fileWords(section);   // a kind Frost Acoustic has no folder for yet
    return li;
}

// One of Booth Sheet's sheets as a list: every line as it stands, in its order.
inline NoteList fromSheet(const boothsheet::Sheet &s) {
    NoteList l; l.id = s.id; l.instrument = s.instrument;
    for (int i = 0; i < s.count; i++) l.add(s.lines[i], sheetLineInfo(s.lines[i]));
    return l;
}

// ---------------------------------------------------------------- an instrument, as its strings

struct StringSpec {
    const char *name;   // as he says it: "low E", "A", "4th"
    int open;           // the open string's MIDI note
    int lastFret;       // the highest fret recorded on it: 12, 18 on the two highest strings, 0 = open only
};
struct Instrument {
    const char *id;     // never changes
    const char *name;
    int strings;        // how many of `string` are used, lowest first (the order they are recorded in)
    StringSpec string[8];
    const boothsheet::Sheet *extras;   // after the notes: this sheet's lines that are not notes (mutes, body hits,
                                       // noises, harmonics), as they stand. nullptr: notes only
};

// The frets recorded on a string, up to its lastFret: three frets apart, so no note is more than 1.5 frets from a recording.
inline constexpr int kListFrets[] = {0, 3, 6, 9, 12, 15, 18};
inline constexpr int kPlucksPerNote = 9;   // 3 soft, 3 medium, 3 hard

inline constexpr const int *kStandardTuning = acoustic::kBodies[0].tuning;   // a guitar's six open strings: the Hagstrom's row
inline constexpr Instrument kInstruments[] = {
    // his pick: 6 strings x frets 0, 3, 6, 9, 12 = 30, plus frets 15 and 18 on the B and high E = 34 notes
    {"guitar-34", "Acoustic guitar, standard tuning", 6,
     {{"low E", kStandardTuning[0], 12}, {"A", kStandardTuning[1], 12}, {"D", kStandardTuning[2], 12}, {"G", kStandardTuning[3], 12},
      {"B", kStandardTuning[4], 18}, {"high E", kStandardTuning[5], 18}},
     // the plan's "mutes, body, noises, harmonics" for a guitar are Booth Sheet's own 17 lines, in standard tuning
     &boothsheet::kSheet},
    // his pick: "its 4 long strings the same, the short 5th string open" = 21 notes. Open G tuning (g D G B D), the
    // usual one, is ASSUMED. Frost Tuner's own table also holds "BANJO LOW A" (a A E A E), made 2026-11-20 on his word
    // "my low is already in A": which tuning he samples in is his to say when the banjo comes; it is these five numbers.
    {"banjo-21", "5-string banjo, open G tuning", 5,
     {{"4th", 50, 12}, {"3rd", 55, 12}, {"2nd", 59, 12}, {"1st", 62, 12}, {"short 5th", 67, 0}},
     nullptr},   // notes only: its mutes and harmonics are not written yet (build step 5)
};

inline std::string ordinal(int n) {
    const char *e = (n % 100 >= 11 && n % 100 <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
    return std::to_string(n) + e;
}
inline std::string upper(std::string s) { for (char &c : s) c = (char)toupper((unsigned char)c); return s; }

// The list for an instrument: one line per string and fret, lowest string first, 9 plucks each going soft, medium, hard;
// then its extras. A line is filed under its pitch, as Frost Acoustic reads notes, and its file name says the string and
// fret. Two strings can hold the same note (a guitar's E4 is the G string's 9th fret and the open high E): those two
// lines share the pitch's folder, each under its own name, so today's engine plays them as one note and one that knows
// strings can tell them apart.
inline NoteList fromInstrument(const Instrument &in) {
    NoteList l; l.id = in.id; l.instrument = in.name;
    for (int s = 0; s < in.strings; s++) {
        const StringSpec &st = in.string[s];
        for (int fret : kListFrets) {
            if (fret > st.lastFret) break;
            const int midi = st.open + fret;
            const std::string cue = noteWithOctave(midi);
            LineInfo li; li.kind = Kind::Note; li.string = s; li.fret = fret;
            li.name = cue + " " + st.name + " string " + (fret ? "fret " + std::to_string(fret) : std::string("open"));
            li.folder = std::string(kNotesFolder) + "/" + cue;
            l.add(cue, std::string(st.name) + " string, " + (fret ? ordinal(fret) + " fret" : std::string("open")), "NOTES · " + upper(st.name) + " STRING", midi, kPlucksPerNote, true, li);
        }
    }
    if (in.extras) for (int i = 0; i < in.extras->count; i++) {
        boothsheet::Line ln = in.extras->lines[i];
        if (kindOfSection(ln.section) == Kind::Note) continue;
        // Booth Sheet leaves a harmonic's note unchecked when its own live reading cannot reach it (E6, 1319 Hz). The
        // cutter reads up to 1400 Hz, so here the note the cue names is checked.
        if (ln.midi < 0 && kindOfSection(ln.section) == Kind::Harmonic) {
            const std::string cue = ln.cue; const size_t sp = cue.rfind(' ');
            ln.midi = acoustic::noteNumber(sp == std::string::npos ? cue : cue.substr(sp + 1));
        }
        l.add(ln, sheetLineInfo(ln));
    }
    return l;
}
// how many of a list's lines are notes
inline int notesIn(const NoteList &l) { int n = 0; for (const LineInfo &li : l.info) n += li.kind == Kind::Note; return n; }

// From the keyboard: how far (in frets) note `midi` is from the nearest recording on this list.
inline int fretsFromARecording(const NoteList &l, int midi) {
    int best = 1000;
    for (int i = 0; i < l.size(); i++) if (l.info[i].kind == Kind::Note && l.lines[i].midi >= 0) best = std::min(best, std::abs(l.lines[i].midi - midi));
    return best;
}

// Every list there is: Booth Sheet's own first, then one per instrument.
inline std::vector<NoteList> allLists() {
    std::vector<NoteList> all;
    all.push_back(fromSheet(boothsheet::kSheet));
    for (const Instrument &in : kInstruments) all.push_back(fromInstrument(in));
    return all;
}
inline bool findList(const std::string &id, NoteList &out) {
    for (NoteList &l : allLists()) if (l.id == id) { out = l; return true; }
    return false;
}

}  // namespace frostsampler
