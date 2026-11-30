// Re-cuts his checkerboard Hagstrom's 17-minute take with src/cutter.hpp and grades every cut against the 189 one-shots
// the 2026-11-23 scripts made (reference/hagstrom-2026-11-23/cut-report.txt). Nothing is written and nothing is played.
//
//   clang++ -std=c++17 -O2 -arch arm64 tools/cuttest.cpp -o tools/cuttest && tools/cuttest [take.wav]
//   [--control | --control-pitch | --control-keep]   each breaks one thing on purpose and must FAIL
//
// What the session will know live (which line of the list he was on) is given here as the times each part of that take
// started: the table guitar-cut.mjs used, written by hand for this one take. It is the ONE thing here that belongs to this
// take and not to the cutter; which pluck is kept (the line's note by the one judge, loud and long enough) is the
// cutter's own Cutter::keep against the line of that part. --control breaks one number (a pluck needs a 14 dB jump, not
// 9): the grade must then fail, or it proves nothing.
#include "grade_hagstrom.hpp"   // the seven checks, shared with tools/sessiontest.cpp; it brings in src/cutter.hpp
#include "../src/note_list.hpp"  // brings in Frost Acoustic's noteNumber ("C#3" -> 49)
#include "../../FrostSuite/kit/wav.hpp"
#include <cstring>

using namespace frostsampler;
using hagstrom::check;

// a line of the list for that part of the take: the note it asks for (-1: nothing to check)
static boothsheet::Line lineFor(const char *cue, int midi) { return {cue, "", "", midi, 9, true}; }

struct NoteSec { double a, b; std::vector<const char *> want; };   // the notes that part of the take was played for
struct Group { double a, b; const char *folder, *name; Kind kind; };
struct Harm { double a, b; const char *name; int midi; };

int main(int argc, char **argv) {
    std::string take = hagstrom::takePath();
    bool control = false, controlPitch = false, controlKeep = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--control")) control = true; else if (!strcmp(argv[i], "--control-pitch")) controlPitch = true;
        else if (!strcmp(argv[i], "--control-keep")) controlKeep = true; else take = argv[i];
    }
    const std::string refPath = hagstrom::referencePath(argv[0]);

    std::vector<float> x; double rate = 0;
    if (!frost::wav::readMono(take, x, rate)) { printf("FAIL cannot read %s\n", take.c_str()); return 1; }
    printf("take: %.1f s at %.0f Hz\n", x.size() / rate, rate);

    CutSettings set; if (control) set.jumpDb = 14; if (controlPitch) set.pitchReadings = 1;   // 2nd control: the note from the 120 ms reading alone
    if (controlKeep) set.mutedMinDb = -20;                                      // 3rd control: Cutter::keep's muted floor 10 dB too high
    Cutter cutter(set);
    std::vector<Pluck> ev = cutter.findPlucks(x.data(), x.size(), rate);
    printf("plucks found: %zu (floor %.1f dB)\n", ev.size(), cutter.floorDb);

    const std::vector<NoteSec> notes = {{0, 61, {"E2"}}, {61, 120, {"G2"}}, {120, 176, {"A#2"}},
        {176, 277, {"C#3", "D#3"}}, {277, 315, {"E3"}}, {315, 380, {"G3"}}, {380, 415, {"A#3"}},
        {415, 469, {"C#4"}}, {469, 562, {"E4", "G4"}}, {562, 604, {"A#4"}}, {604, 667.5, {"C#5"}},
        {667.5, 706, {"E5"}}};   // the scripts' table said 668, 0.18 s after the first E5 he played (667.82 s)
    const std::vector<Group> groups = {{711, 719, "2 Palm mutes", "Palm mute E", Kind::Muted}, {719, 727, "2 Palm mutes", "Palm mute A", Kind::Muted},
        {727, 745, "2 Palm mutes", "Palm mute D", Kind::Muted}, {745, 752.5, "3 Chk (muted strums)", "Chk down", Kind::Muted},
        {752.5, 762, "3 Chk (muted strums)", "Chk up", Kind::Muted}, {762, 818, "4 Body hits", "Body hit", Kind::Muted},
        {818, 877, "5 Noises (squeaks, scrapes, taps)", "Noise", Kind::Noise}};
    const std::vector<Harm> harms = {{877, 890, "E4", 64}, {890, 903, "A", 69}, {903, 925, "B3", 59}, {925, 948, "E3", 52}, {948, 975, "E5", 76},
        {975, 1004, "B5", 83}, {1004, 1019, "E6", 88}};

    // one cut: the pluck, where it is filed, and the longest it may be
    frosttune::Analyser reader; reader.prepare(rate);
    struct C { const Pluck *p; std::string folder, base, group; double maxS; Kind kind; };
    std::vector<C> cuts;
    for (const Pluck &e : ev) {
        double t = std::round(e.onset / rate * 100) / 100;   // the scripts kept onsets to 10 ms
        if (t < 706) {
            for (auto &s : notes) if (t >= s.a && t < s.b) {
                // where two notes were played in one part (C#3 and D#3, E4 and G4) the pluck is the one more of its
                // readings named; the plugin never needs this, it is on one line at a time
                const char *w = nullptr; int most = 0, v[12]; e.votes(v);
                for (const char *cue : s.want) {
                    const boothsheet::Line ln = lineFor(cue, acoustic::noteNumber(cue));
                    if (cutter.keep(e, Kind::Note, ln) && v[ln.midi % 12] > most) { most = v[ln.midi % 12]; w = cue; }
                }
                // the one note the judge refuses for its octave and both tools keep by hand (hagstrom::kKeptByHand)
                if (!w && hagstrom::keptByHand(t) && s.want.size() == 1) { w = s.want[0]; printf("  kept by hand: %s at %.2f s\n", hagstrom::keptByHand(t)->what, t); }
                if (w) cuts.push_back({&e, std::string("1 Notes/") + w, w, w, cutter.maxSeconds(Kind::Note), Kind::Note});
            }
            continue;
        }
        bool done = false;
        for (auto &g : groups) if (t >= g.a && t < g.b) { if (cutter.keep(e, g.kind, lineFor(g.name, -1))) cuts.push_back({&e, g.folder, g.name, g.name, cutter.maxSeconds(g.kind), g.kind}); done = true; }
        if (done) continue;
        for (auto &h : harms) if (t >= h.a && t < h.b) {
            // a harmonic's note is read every 20 ms (--control-pitch: once, like everything else in that control)
            Pluck asHarmonic = e; cutter.readNotes(reader, x.data(), x.size(), rate, asHarmonic, controlPitch ? Kind::Note : Kind::Harmonic);
            if (!cutter.keep(asHarmonic, Kind::Harmonic, lineFor(h.name, h.midi))) {
                if (!hagstrom::keptByHand(t)) continue;
                printf("  kept by hand: %s at %.2f s\n", hagstrom::keptByHand(t)->what, t);
            }
            std::string nm = std::string("Harmonic ") + h.name; cuts.push_back({&e, "6 Harmonics", nm, nm, cutter.maxSeconds(Kind::Harmonic), Kind::Harmonic});
        }
    }
    std::vector<OneShot> shots;
    for (auto &c : cuts) {
        size_t next = c.p->index + 1 < (int)ev.size() ? ev[c.p->index + 1].onset : x.size();
        const Cut cut = cutter.cutPluck(x.data(), x.size(), rate, *c.p, next, c.maxS);
        OneShot s; s.kind = c.kind; s.folder = c.folder; s.group = c.group;
        s.onset = c.p->onset; s.start = cut.start; s.end = cut.end; s.peak = cut.peak; s.clipped = cut.clipped;
        shots.push_back(s);
    }
    nameOneShots(shots);   // numbered, soft / medium / hard, levelled: the same naming the recording session uses
    hagstrom::grade(shots, rate, refPath);
    printf("%s%d ok, %d failed\n", control || controlPitch || controlKeep ? "[control] " : "", hagstrom::ok, hagstrom::bad);
    return hagstrom::bad ? 1 : 0;
}
