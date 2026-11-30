// Plays his checkerboard Hagstrom's 17-minute take into the recording session (src/session.hpp) AS IF LIVE, in blocks of
// 256 samples, and grades what comes out against the 189 one-shots the 2026-11-23 scripts made, with the same seven
// checks as tools/cuttest (tools/grade_hagstrom.hpp). Nothing is written and nothing is played.
//
//   clang++ -std=c++17 -O2 -arch arm64 tools/sessiontest.cpp -o tools/sessiontest && tools/sessiontest [take.wav]
//   [--control-count | --control-note | --control-harmonics | --control-hands]   each breaks one thing on purpose and must FAIL
//
// The session is given the list AS HE PLAYED IT that day (asPlayed() below: the notes in his order with how many plucks
// of each he played, C#3 and D#3 in turns, the body hits as one line). That list is the ONE thing here that belongs to
// this take. No line button is pressed: the session hears each pluck, counts the good ones and moves to the next line by
// itself, all the way to the end of the list. If it counts one pluck too many or too few anywhere, every line after it
// is judged against the wrong note and the grade fails. The only presses are two +1 TAKE ("count it anyway") on the two
// plucks whose note the pitch finder never reads in its own octave (hagstrom::kKeptByHand), as he would on seeing
// "HEARD C#4, an octave under C#5: not counted."
//
//   --control-count      the list asks for 8 plucks of G2, not the 9 he played: must FAIL
//   --control-note       the list's first line asks for F2, not E2: must FAIL
//   --control-harmonics  a harmonic's note is read three times, like a plucked note, not every 20 ms: must FAIL
//   --control-hands      the two +1 TAKE presses are left out: must FAIL
//
// Before the take: the lists themselves (Booth Sheet's own 30 lines read from its header, the guitar's 34 notes and its
// extras, the banjo's 21, and that each is filed where Frost Acoustic reads), then the buttons on real plucks from the
// take: hands-free count, wrong note, wrong octave, wrong harmonic, UNDO TAKE and REDO LINE (also pressed while a
// pluck is still ringing), +1 TAKE (also with a finger noise after the pluck, and with another line's pluck on the
// window), a clipped pluck, a full line, PAUSE, NEXT / BACK / a click on a line, START OVER (also while paused), a
// pluck played before the window has moved on, the end of the list.
#include "grade_hagstrom.hpp"
#include "hagstrom_list.hpp"   // asPlayed(): the list as he played it that day, shared with tools/rectest.cpp
#include "../src/session.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstring>

using namespace frostsampler;

static void say(bool c, const std::string &what) { if (c) printf("ok    %s\n", what.c_str()); hagstrom::check(c, what); }

static std::vector<float> gTake; static double gRate = 0;
// play seconds a..b of the take into a session, as the plugin would get them
static void play(Session &s, double a, double b) {
    const size_t i0 = (size_t)(a * gRate), i1 = std::min(gTake.size(), (size_t)(b * gRate));
    for (size_t i = i0; i < i1; i += 256) s.feed(gTake.data() + i, std::min<size_t>(256, i1 - i));
}
static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }
static int shotsOf(const CutResult &r, int line) { int n = 0; for (auto &s : r.shots) n += s.line == line; return n; }

int main(int argc, char **argv) {
    std::string take = hagstrom::takePath();
    Control control = None; bool controlSeed = false;   // --control-seed: the room is not capped before it is known (-120)
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--control-seed")) { controlSeed = true; continue; }
        if (!strcmp(argv[i], "--control-count")) control = Count; else if (!strcmp(argv[i], "--control-note")) control = Note;
        else if (!strcmp(argv[i], "--control-harmonics")) control = Harmonics; else if (!strcmp(argv[i], "--control-hands")) control = Hands; else take = argv[i];
    }
    if (!frost::wav::readMono(take, gTake, gRate)) { printf("FAIL cannot read %s\n", take.c_str()); return 1; }
    printf("take: %.1f s at %.0f Hz\n", gTake.size() / gRate, gRate);

    // ------------------------------------------------------------ 1) the lists
    printf("\n-- the lists\n");
    {
        const NoteList b = fromSheet(boothsheet::kSheet);
        bool same = b.size() == boothsheet::kLineCount;
        for (int i = 0; same && i < b.size(); i++) {
            const boothsheet::Line &m = b.lines[i], &o = boothsheet::kLines[i];
            same = m.cue == o.cue && m.where == o.where && m.section == o.section && m.midi == o.midi && m.takes == o.takes && m.dynamics == o.dynamics;
        }
        int kinds[4] = {0, 0, 0, 0}; for (auto &li : b.info) kinds[(int)li.kind]++;
        say(same && boothsheet::totalTakes(b.sheet()) == 169 && boothsheet::totalTakes(b.sheet()) == boothsheet::totalTakes(),
            "Booth Sheet's own list is in the data as it stands: its 30 lines, 169 takes, read from its header");
        say(kinds[0] == 13 && kinds[1] == 9 && kinds[2] == 2 && kinds[3] == 6 && b.info[0].folder == "1 Notes/E2" && b.info[0].name == "E2"
            && b.info[13].folder == "2 Palm mutes" && b.info[13].name == "Palm mute E" && b.info[16].folder == "3 Chk (muted strums)" && b.info[18].folder == "4 Body hits"
            && b.info[18].name == "Kick" && b.info[22].folder == "5 Noises (squeaks, scrapes, taps)" && b.info[24].folder == "6 Harmonics" && b.info[24].name == "Harmonic E3",
            "its lines get the cutter's kinds (13 notes, 9 muted and body hits, 2 noises, 6 harmonics) and the folders My Acoustic Guitar has");

        NoteList g; const bool gotG = findList("guitar-34", g);
        int far = 0; for (int m = 40; m <= 64 + 19; m++) far = std::max(far, fretsFromARecording(g, m));
        say(gotG && notesIn(g) == 34 && std::string(g.lines[0].cue) == "E2" && std::string(g.lines[6].cue) == "C3"
            && std::string(g.lines[6].where) == "A string, 3rd fret" && g.info[6].string == 1 && g.info[6].fret == 3 && g.lines[33].midi == 82 && g.lines[33].takes == 9,
            "the guitar's list: 34 notes, 9 plucks each, line 7 is C3 on the A string's 3rd fret, the last note is A#5");
        say(far == 1, "from the keyboard no note up to the 19th fret is more than 1.5 frets from a recording (furthest: " + std::to_string(far) + ")");
        bool twice = false;
        for (int i = 0; i < g.size(); i++) for (int j = i + 1; j < g.size(); j++) if (g.info[i].name == g.info[j].name) twice = true;
        say(!twice && g.info[18].name == "E4 G string fret 9" && g.info[27].name == "E4 high E string open" && g.info[18].folder == "1 Notes/E4" && g.info[27].folder == "1 Notes/E4",
            "a note two strings hold (E4: G string fret 9, open high E) is two lines under two names in the one pitch folder; no two lines share a name");
        // after the notes: Booth Sheet's own lines that are not notes, as they stand (the same words, read from its header)
        bool extras = g.size() == 34 + 17 && boothsheet::totalTakes(g.sheet()) == 306 + 52;
        for (int i = 0; extras && i < 17; i++) { const boothsheet::Line &m = g.lines[34 + i], &o = boothsheet::kLines[13 + i]; extras = m.cue == o.cue && m.where == o.where && m.takes == o.takes; }
        say(extras && g.info[34].kind == Kind::Muted && g.info[34].folder == "2 Palm mutes" && g.info[34].name == "Palm mute E" && g.info[39].folder == "4 Body hits"
            && g.info[50].kind == Kind::Harmonic && g.info[50].folder == "6 Harmonics" && g.lines[50].midi == 88 && boothsheet::kLines[29].midi == -1,
            "then the guitar's mutes, body hits, noises and harmonics: Booth Sheet's own 17 lines (51 lines, 358 plucks), the E6 harmonic's note checked");
        // Every list is filed where Frost Acoustic's engine reads: a note's folder is its pitch by Frost Acoustic's own
        // noteNumber, every harmonic's file name and pitch are a row of its Hagstrom body, and the extras its rows name
        // sit in the folders those rows name. (Its reader is acoustic.hpp, included by path through note_list.hpp.)
        bool readable = true; int rowsMet = 0;
        for (const NoteList &l : allLists()) for (int i = 0; i < l.size(); i++) {
            const LineInfo &li = l.info[i]; const boothsheet::Line &ln = l.lines[i];
            if (li.kind == Kind::Note) { const std::string leaf = li.folder.substr(li.folder.rfind('/') + 1); if (li.folder.compare(0, 8, "1 Notes/") || acoustic::noteNumber(leaf) != ln.midi) { readable = false; printf("  not readable: %s\n", li.folder.c_str()); } }
            else if (li.kind == Kind::Harmonic) {
                bool row = false; for (const acoustic::Harmonic &h : acoustic::kHagstromHarmonics) if (li.name + " " == h.prefix && (ln.midi < 0 || ln.midi == h.midi)) row = true;
                if (!row || li.folder != "6 Harmonics") { readable = false; printf("  no harmonic row: %s\n", li.name.c_str()); }
            } else for (const acoustic::Extra &x : acoustic::kHagstromExtras) if (li.name + " " == x.prefix) { rowsMet++; if (li.folder != x.folder) { readable = false; printf("  wrong folder: %s\n", li.name.c_str()); } }
        }
        say(readable && rowsMet == 10, "every list files its sounds where Frost Acoustic reads them: notes by pitch, harmonics and extras in its own folders and names");
        NoteList bj; const bool gotB = findList("banjo-21", bj);
        say(gotB && bj.size() == 21 && notesIn(bj) == 21 && std::string(bj.lines[20].where) == "short 5th string, open" && bj.lines[20].midi == 67, "the banjo's list: 21 notes, the short 5th string open only");
        // the banjo's open strings against Frost Tuner's own "BANJO" row (5 g, 4 D, 3 G, 2 B, 1 D), by note name
        bool tuned = false;
        for (const frosttune::Instrument &in : frosttune::kInstruments) if (std::string(in.name) == "BANJO") {
            tuned = in.count == 5 && kInstruments[1].strings == 5;
            for (int i = 0; tuned && i < 5; i++) tuned = kInstruments[1].string[i].open % 12 == in.pc[i < 4 ? i + 1 : 0];
        }
        say(tuned, "the banjo's five open strings are Frost Tuner's BANJO row (open G); his low-A banjo would be another row");
        NoteList none; say(!findList("no-such-list", none) && allLists().size() == 3, "three lists; a name that is not a list finds nothing");
    }

    // ------------------------------------------------------------ 2) the buttons, on real plucks
    printf("\n-- the buttons, on real plucks from the take\n");
    Session::Options keepClips; keepClips.keepClipped = true;
    {
        Session s(asPlayed(None), gRate);
        play(s, 0, 54.0);
        const bool waiting = s.line() == 0 && s.count(0) == 8;   // the 9th (53.30 s) is still ringing: not judged yet
        play(s, 54.0, 61);
        say(waiting && s.count(0) == 9 && s.line() == 1, "hands-free: nine E2 plucks counted, then it moves to G2 by itself (and not before the 9th has rung)");
        const Take &t = s.takes()[0];
        say(t.counted && t.number == 1 && has(t.words, "HEARD E2") && has(t.words, "Take 1 counted."), "a counted pluck says so: \"" + t.words + "\"");
        // REDO LINE: back to E2, throw it away, play it again
        s.goTo(0); s.redoLine();
        const bool emptied = s.count(0) == 0 && s.line() == 0;
        play(s, 0, 61);
        const CutResult r = s.cut();
        bool late = true; for (auto &sh : r.shots) if (sh.line == 0 && sh.start < (size_t)(61 * gRate)) late = false;
        say(emptied && s.count(0) == 9 && s.line() == 1 && shotsOf(r, 0) == 9 && late, "REDO LINE: the line's nine are thrown away, played again, and only the new nine are cut");
        s.startOver();
        say(s.seconds() == 0 && s.line() == 0 && s.count(0) == 0 && s.takes().empty() && s.cut().shots.empty(), "START OVER: nothing kept, back on line 1");
    }
    {
        Session s(asPlayed(None), gRate);
        s.next();
        play(s, 0, 12);
        const Take *t = s.last();
        say(s.line() == 1 && s.count(1) == 0 && t && t->why == Why::WrongNote && has(t->words, "HEARD E") && has(t->words, "Wanted G2: not counted."),
            std::string("NEXT, then a wrong note is not counted, in words: \"") + (t ? t->words : "") + "\"");
        s.back(); const bool b0 = s.line() == 0; s.goTo(5); const bool b5 = s.line() == 5; s.goTo(999);
        say(b0 && b5 && s.finished() && s.line() == s.list.size(), "BACK, a click on a line, and past the last line the list is finished");
    }
    {
        Session s(asPlayed(None), gRate);
        play(s, 0, 20);
        const bool three = s.count(0) == 3;
        const bool undid = s.undoTake();
        const bool two = s.count(0) == 2;
        play(s, 20, 61);
        const CutResult r = s.cut();
        bool gone = true; for (auto &sh : r.shots) if (std::fabs(sh.start / gRate - 16.54) < 0.05) gone = false;
        say(three && undid && two && s.count(0) == 8 && s.line() == 0 && shotsOf(r, 0) == 8 && gone, "UNDO TAKE: the third pluck (16.54 s) is taken back, is not cut, and the line still owes one");
        const bool nothingToCount = !s.plusTake() && s.count(0) == 8;   // the last pluck of the line was counted: +1 TAKE has nothing to add
        play(s, 46, 61);                        // two more E2: the ninth moves it on
        const bool movedOn = s.count(0) == 9 && s.line() == 1 && s.loudNow() == boothsheet::Loud::Soft;
        const bool undidAcross = s.undoTake() && s.line() == 0 && s.count(0) == 8 && s.loudNow() == boothsheet::Loud::Hard;
        say(nothingToCount && movedOn && undidAcross && s.plucksCounted() == 8 && s.plucksWanted() == 191,
            "UNDO TAKE right after a line finished goes back to it; +1 TAKE with nothing refused does nothing; soft, medium, hard follow the count");
    }
    {
        // the buttons pressed FAST, while the pluck is still ringing and has not been judged (the E2 at 16.54 s is 0.66 s old)
        Session u(asPlayed(None), gRate);
        play(u, 0, 17.2);
        const bool two = u.count(0) == 2;
        const bool undid = u.undoTake() && u.count(0) == 2 && u.last() && u.last()->why == Why::Undone && std::fabs(u.last()->onset / gRate - 16.54) < 0.05;
        play(u, 17.2, 22);
        say(two && undid && u.count(0) == 2 && shotsOf(u.cut(), 0) == 2, "UNDO TAKE pressed 0.7 s after a pluck takes back THAT pluck (16.54 s), not the good one before it, and it is not counted later");
        Session r(asPlayed(None), gRate);
        play(r, 0, 17.2); r.redoLine();
        const bool emptied = r.count(0) == 0;
        play(r, 17.2, 22);
        say(emptied && r.count(0) == 0 && r.cut().shots.empty(), "REDO LINE pressed 0.7 s after a pluck throws that pluck away too");
        // nothing to take back: nothing changes
        Session n(asPlayed(None), gRate);
        n.next(); n.next();
        say(!n.undoTake() && n.line() == 2 && n.plucksCounted() == 0, "UNDO TAKE with nothing to take back changes nothing (it stays on line 3)");
    }
    {
        // +1 TAKE and a finger noise: on the G2 line he plays an E2 (5.54 s, refused), then a sound too quiet to keep
        // (the take from 120.5 s: what the join leaves is a -40 dB bump, under the -40 a note needs)
        Session s(asPlayed(None), gRate);
        s.next();
        play(s, 0, 9); play(s, 120.5, 122.0);
        const Take *noise = s.last(), *shown = s.lastLoud();
        const bool junkAfter = noise && noise->why == Why::TooQuiet && shown && shown != noise && shown->why == Why::WrongNote && shown->words == "HEARD E2. Wanted G2: not counted.";
        const std::string noiseWords = noise ? noise->words : "";
        const bool took = s.plusTake();
        const CutResult r = s.cut();
        say(junkAfter && took && s.count(1) == 1 && r.shots.size() == 1 && std::fabs(r.shots[0].onset / gRate - 5.54) < 0.05 && r.shots[0].byHand && r.shots[0].line == 1,
            "+1 TAKE counts the refused pluck whose words are on the window, not the finger noise after it (\"" + noiseWords + "\")");
        // +1 TAKE acts on the pluck on the window and no other: G2 line, an E2 refused; a click on A#2, another E2
        // refused there; a click back on G2. The words on the window are the A#2 line's: +1 TAKE has nothing to count.
        Session o(asPlayed(None), gRate);
        o.goTo(1); play(o, 0, 9); o.goTo(2); play(o, 9, 14); o.goTo(1);
        const bool onWindow = o.lastLoud() && o.lastLoud()->words == "HEARD E2. Wanted A#2: not counted.";
        say(onWindow && !o.plusTake() && o.plucksCounted() == 0, "+1 TAKE does nothing when the pluck on the window was played for another line");
        // UNDO TAKE's own words go on the window: two E2 counted, NEXT, a wrong note there, UNDO
        Session u(asPlayed(None), gRate);
        play(u, 0, 14); u.next(); play(u, 14, 20);
        const bool wrongShown = u.lastLoud() && u.lastLoud()->why == Why::WrongNote;
        const bool undid = u.undoTake();
        say(wrongShown && undid && u.line() == 0 && u.count(0) == 1 && u.lastLoud() && u.lastLoud()->words == "Take 2 taken back.", "UNDO TAKE puts its own words on the window (\"Take 2 taken back.\") and goes to that line");
    }
    {
        // the octave: on the guitar's list, the 12th-fret E3 line, he plays the OPEN low E (E2) instead
        NoteList g; findList("guitar-34", g);
        Session s(g, gRate);
        s.goTo(4);
        play(s, 0, 30);
        const Take *t = s.lastLoud();
        int octave = 0; for (const Take &k : s.takes()) octave += k.why == Why::WrongOctave;
        say(std::string(g.lines[4].cue) == "E3" && s.count(4) == 0 && octave == 5 && t && t->words == "HEARD E2, an octave under E3: not counted.",
            std::string("the right name in the wrong octave is not counted: five open E2 on the E3 line, \"") + (t ? t->words : "") + "\"");
        // and the other way, where the finder's slips go: E5 plucks (675-706 s) on the E4 line
        NoteList l; LineInfo a; a.kind = Kind::Note; a.folder = "1 Notes/E4"; a.name = "E4"; l.id = "e4"; l.instrument = "e4"; l.add("E4", "", "NOTES", 64, 9, true, a);
        Session h(l, gRate); play(h, 672, 706);
        int loud = 0; for (const Take &k : h.takes()) loud += k.why != Why::TooQuiet;
        say(h.count(0) == 0 && loud >= 7, "seven E5 on the E4 line: " + std::to_string(h.count(0)) + " counted");
    }
    {
        // harmonics, read every 20 ms: the right ones count, a wrong harmonic does not
        auto line = [](const char *name, int midi) { NoteList l; LineInfo li; li.kind = Kind::Harmonic; li.folder = "6 Harmonics"; li.name = name; l.id = name; l.instrument = name; l.add(upper(name), "", "HARMONICS", midi, 9, true, li); return l; };
        Session e4(line("Harmonic E4", 64), gRate); play(e4, 877, 890);            // his three E4 harmonics
        Session b3onE4(line("Harmonic E4", 64), gRate); play(b3onE4, 903, 925);    // his three B3 harmonics, on the E4 line
        Session b5onE5(line("Harmonic E5", 76), gRate); play(b5onE5, 975, 1004);   // his five B5 harmonics, on the E5 line
        Session e5onB5(line("Harmonic B5", 83), gRate); play(e5onB5, 948, 975);    // his four E5 harmonics, on the B5 line
        say(e4.count(0) == 3 && b3onE4.count(0) == 0 && b5onE5.count(0) == 0 && e5onB5.count(0) == 0,
            "harmonics: his three E4 count on the E4 line; B3 harmonics on it, B5 on the E5 line and E5 on the B5 line count " + std::to_string(b3onE4.count(0)) + ", " + std::to_string(b5onE5.count(0)) + ", " + std::to_string(e5onB5.count(0)));
    }
    {
        // he does not wait for the window: the first G2 comes 1.15 s after the ninth E2, before the line has changed
        Session s(asPlayed(None), gRate);
        play(s, 0, 54.40); play(s, 61.62, 70);          // the G2 at 61.67 s lands at 54.45 s
        const Take *first = nullptr; for (const Take &t : s.takes()) if (!first && t.onset / gRate > 54.42 && t.why != Why::TooQuiet) first = &t;
        say(s.count(0) == 9 && first && first->line == 1 && first->counted && first->number == 1 && s.count(1) == 2,
            std::string("a G2 played 1.15 s after the ninth E2, before the window moved, is the G2 line's first take (\"") + (first ? first->words : "") + "\")");
        // NEXT pressed half a second after a pluck, then REDO LINE on the new line: the pluck still counts for its own line
        Session n(asPlayed(None), gRate);
        play(n, 0, 17.04); n.next(); n.redoLine(); play(n, 17.04, 20);
        say(n.count(0) == 3 && n.count(1) == 0 && n.line() == 1, "NEXT half a second after a pluck, then REDO LINE on the new line: the pluck still counts for its own line");
        // START OVER while paused stays paused
        Session p(asPlayed(None), gRate);
        play(p, 0, 12); p.pause(); p.startOver(); play(p, 0, 12);
        const bool stayed = p.paused() && p.seconds() == 0 && p.plucksCounted() == 0;
        p.resume(); play(p, 0, 12);
        say(stayed && p.count(0) == 2 && p.cut().shots.size() == 2, "START OVER while paused stays paused (nothing is kept until he resumes)");
    }
    {
        // a line never holds more than it asks for; and once nothing is owed the sound stops being kept
        NoteList l; LineInfo a; a.kind = Kind::Note; a.folder = "1 Notes/E2"; a.name = "E2"; l.id = "three"; l.instrument = "three E2";
        l.add("E2", "", "NOTES", 40, 3, true, a);
        Session s(l, gRate);
        play(s, 0, 22);                          // three E2: the list is finished about 18 s in
        const bool done = s.finished() && s.count(0) == 3 && s.keeping();
        s.goTo(0); play(s, 22, 28);              // back on the full line: the E2 at 22.96 s
        const Take *t = s.lastLoud();
        const bool full = t && t->why == Why::LineFull && s.count(0) == 3 && !s.plusTake() && s.cut().shots.size() == 3;
        const std::string words = t ? t->words : "";
        play(s, 28, 61);                         // nothing owed: 8 s after the click at 22 s it stops keeping
        const double kept = s.seconds();
        s.goTo(0); play(s, 0, 20);               // a click on a full line does not start it again
        const bool stillResting = !s.keeping() && s.seconds() == kept;
        s.redoLine();                            // REDO LINE makes the line owe three again: it keeps sound again
        const bool woke = s.keeping() && s.count(0) == 0;
        play(s, 0, 22);
        say(done && full && kept > 29.9 && kept < 30.1 && stillResting && woke && s.count(0) == 3 && s.cut().shots.size() == 3,
            "a full line takes no more (\"" + words + "\"); 8 s after nothing is owed the sound stops being kept (" + std::to_string(kept).substr(0, 4) + " s of 61), a click on a full line leaves it so, REDO LINE starts it again");
    }
    {
        // the track was not armed for three seconds (digital silence), then he plays: the room's noise is still the room's
        Session s(asPlayed(None), gRate), plain(asPlayed(None), gRate);
        const std::vector<float> zeros((size_t)(3 * gRate), 0.f);
        s.feed(zeros.data(), zeros.size());
        play(s, 0, 61); play(plain, 0, 61);
        const CutResult a = s.cut(), b = plain.cut();
        bool same = a.shots.size() == 9 && b.shots.size() == 9 && a.floorDb == b.floorDb;
        // nothing coming in is not kept at all now: the take starts where the sound does
        for (size_t i = 0; same && i < 9; i++) same = a.shots[i].start == b.shots[i].start && a.shots[i].end == b.shots[i].end;
        say(same && s.count(0) == 9 && s.seconds() == plain.seconds(), "three seconds of nothing coming in before he plays change no cut and are not kept (room noise " + std::to_string(a.floorDb).substr(0, 5) + " dB both ways, " + std::to_string(s.seconds()).substr(0, 4) + " s kept both ways)");
    }
    {
        Session s(asPlayed(None), gRate);
        play(s, 0, 23.5);                       // E2 at 22.96 s is half a second old
        s.pause();
        const Take *t = s.last();
        const bool cutShort = t && t->why == Why::TooShort && !t->counted && has(t->words, "Let it ring");
        const std::string words = t ? t->words : "";
        const double held = s.seconds();
        play(s, 23.5, 30);                      // not kept: the E2 at 27.79 s is never heard
        const bool still = s.paused() && s.seconds() == held && s.count(0) == 3;
        s.resume();
        play(s, 30, 61);
        const CutResult r = s.cut();
        const size_t splice = (size_t)(held * gRate);
        bool clean = true, placed = false;
        for (auto &sh : r.shots) { if (sh.start < splice && sh.end > splice) clean = false; if (std::fabs(sh.start / gRate - (33.15 - 6.5)) < 0.01) placed = true; }
        say(cutShort && still && s.count(0) == 7 && shotsOf(r, 0) == 7 && clean && placed && std::fabs(s.seconds() - 54.5) < 0.02,
            "PAUSE: the pluck it cut short is not counted (\"" + words + "\"), nothing is kept while paused, no one-shot crosses the join");
    }
    {
        NoteList l; LineInfo li; li.kind = Kind::Muted; li.folder = "4 Body hits"; li.name = "Body hit"; l.id = "body"; l.instrument = "body hits";
        l.add("BODY HIT", "", "BODY HITS", -1, 18, true, li);
        Session s(l, gRate);                    // his pick: a clipped pluck is not counted
        play(s, 762, 766.5);
        const Take *t = s.last();
        const bool refused = t && t->why == Why::Clipped && s.count(0) == 0 && has(t->words, "TOO LOUD");
        const std::string words = t ? t->words : "";
        const bool byHand = s.plusTake() && s.count(0) == 1 && s.last()->why == Why::ByHand;
        play(s, 766.5, 772);                    // 767.24 s clips again, 769.48 s does not
        const CutResult r = s.cut();
        say(refused && byHand && s.count(0) == 2 && r.shots.size() == 2 && r.shots[0].byHand && r.shots[0].clipped && has(r.shots[0].file, "(clipped)") && !r.shots[1].clipped,
            "a clipped pluck is not counted (\"" + words + "\"); +1 TAKE counts it anyway and it is cut, marked (clipped)");
        Session k(l, gRate, {}, keepClips);
        play(k, 762, 772);
        say(k.count(0) == 3 && k.cut().shots.size() == 3, "with clipped plucks kept (how the 2026-11-23 cut was made) all three body hits count");
    }
    {
        NoteList l; LineInfo a; a.kind = Kind::Note; a.folder = "1 Notes/E2"; a.name = "E2"; LineInfo b = a; b.folder = "1 Notes/G2"; b.name = "G2";
        l.id = "two"; l.instrument = "two notes"; l.add("E2", "", "NOTES", 40, 9, true, a); l.add("G2", "", "NOTES", 43, 9, true, b);
        Session s(l, gRate);
        s.goTo(1); play(s, 61, 120);
        const bool wentBack = s.count(1) == 9 && s.line() == 0;
        const bool undoFollows = s.undoTake() && s.line() == 1 && s.count(1) == 8;   // the last pluck counted was a G2: UNDO goes to it
        play(s, 104, 120); s.goTo(0);            // the last two G2 again (the ninth sends it to E2 by itself)
        const bool again = s.count(1) == 9 && s.line() == 0;
        play(s, 0, 61);
        Session::Options byHandOnly; byHandOnly.handsFree = false;
        Session m(l, gRate, {}, byHandOnly); play(m, 0, 61);
        say(wentBack && undoFollows && again && s.finished() && s.linesOwed() == 0 && m.count(0) == 9 && m.line() == 0,
            "a line done out of order sends it to the line still owed, UNDO TAKE goes to the line of the last pluck counted, then the list finishes; with hands-free off it counts but stays put");
    }

    {
        // the lists the plugin will really offer, through the session: the take's first three notes are their first three lines
        bool ok = true; std::string said;
        for (const char *id : {"guitar-34", "booth-sheet-2026-11-23"}) {
            NoteList l; findList(id, l);
            Session s(l, gRate);
            play(s, 0, 176);
            if (!(s.count(0) == 9 && s.count(1) == 9 && s.count(2) == 9 && s.line() == 3 && s.cut().shots.size() == 27)) ok = false;
            said += std::string(said.empty() ? "" : ", ") + id + " " + std::to_string(s.count(0)) + "/" + std::to_string(s.count(1)) + "/" + std::to_string(s.count(2));
        }
        say(ok, "the guitar's list and Booth Sheet's own list, played the take's E2, G2 and A#2: nine each, then on to line 4 (" + said + ")");
    }

    {
        // a mic track left on: ten minutes of a quiet room keep about 12 s, and the next pluck still counts as it would have
        Session s(asPlayed(None), gRate), plain(asPlayed(None), gRate);
        std::vector<float> room((size_t)(600 * gRate)); uint32_t seed = 7;
        for (float &v : room) { seed = seed * 1664525u + 1013904223u; v = 0.00129f * ((seed >> 8) / 8388608.0f - 1.0f); }   // -62.6 dB, the take's own room
        for (size_t i = 0; i < room.size(); i += 256) s.feed(room.data() + i, std::min<size_t>(256, room.size() - i));
        const double keptQuiet = s.seconds();
        play(s, 0, 61); play(plain, 0, 61);
        const CutResult a = s.cut(), b = plain.cut();
        // the room it heard is a copy of the take's (-62.6 dB), so where a ringing note sinks into it moves a little: the
        // starts must be where they were, the names the same, the lengths within 0.1 s
        bool same = a.shots.size() == b.shots.size() && s.count(0) == plain.count(0) && s.count(0) == 9;
        long worst = 0;
        for (size_t i = 0; same && i < a.shots.size(); i++) {
            const long da = (long)(a.shots[i].start - a.shots[0].start), dbb = (long)(b.shots[i].start - b.shots[0].start);
            worst = std::max(worst, std::labs((long)(a.shots[i].end - a.shots[i].start) - (long)(b.shots[i].end - b.shots[i].start)));
            same = std::labs(da - dbb) <= 48 && a.shots[i].file == b.shots[i].file;
        }
        say(keptQuiet < 14 && !s.listeningOnly() && same && worst <= (long)(0.1 * gRate),
            "ten minutes of a quiet room keep " + std::to_string(keptQuiet).substr(0, 4) + " s, not 600; the nine E2 after them count, start and are named as without them (lengths within " + std::to_string(worst * 1000.0 / gRate).substr(0, 4) + " ms; room " + std::to_string(a.floorDb).substr(0, 5) + " dB vs " + std::to_string(b.floorDb).substr(0, 5) + ")");
        // and after the plucks, a quiet spell closes the stretch: nothing more is kept until the next sound
        const double before = s.seconds();
        for (size_t i = 0; i < room.size(); i += 256) s.feed(room.data() + i, std::min<size_t>(256, room.size() - i));
        say(s.listeningOnly() && s.seconds() - before < 13, "ten more minutes of room after the plucks add " + std::to_string(s.seconds() - before).substr(0, 4) + " s, then it only listens");
    }
    {
        // THE ROOM, the three ways it went wrong before 2026-11-25 (round 2 of the review):
        // (1) a pluck in the first moments after the plugin starts: the room was "whatever is sounding" (the pluck)
        Session plain(asPlayed(None), gRate); play(plain, 0, 12);
        const Take *p0 = nullptr; for (const Take &t : plain.takes()) if (t.counted) { p0 = &t; break; }
        const CutResult pc = plain.cut();
        SessionOptions seed; if (controlSeed) seed.startFloorDb = -120;
        bool early = false; std::string said; double off = 99;
        if (p0 && !pc.shots.empty()) {
            const double t0 = p0->onset / gRate;
            Session f(asPlayed(None), gRate, CutSettings{}, seed); play(f, t0 - 0.05, t0 + 6.4);
            const Take *q = nullptr; for (const Take &t : f.takes()) if (std::fabs(t.onset / gRate - 0.05) < 0.015) q = &t;
            said = q ? q->words : "not heard where it starts";
            const CutResult fc = f.cut();
            if (!fc.shots.empty()) off = std::fabs(fc.shots[0].start / gRate + (t0 - 0.05) - pc.shots[0].start / gRate);
            early = q && q->counted && std::fabs(q->soundS - p0->soundS) < 0.1 && off < 0.01;
        }
        say(early, std::string("a pluck 0.05 s after the plugin starts counts, rings as long as in the whole take, and its sound starts where it does there (") +
            std::to_string(off * 1000).substr(0, 4) + " ms off; \"" + said + "\")" + (controlSeed ? " [control: no start figure]" : ""));
        // (2) START OVER while a note still rings: the room it had learned is kept, so the next pluck is judged as before
        Session a(asPlayed(None), gRate); play(a, 0, 61);
        std::vector<const Take *> as; for (const Take &t : a.takes()) if (t.counted) as.push_back(&t);
        bool carried = false; double d = 99;
        if (as.size() >= 6) {
            const double at = as[3]->onset / gRate + 0.4;   // the 4th E2 is ringing
            Session b(asPlayed(None), gRate); play(b, 0, at);
            const float before = b.roomNoiseNow();
            b.startOver(); play(b, at, 61);
            const Take *first = nullptr; for (const Take &t : b.takes()) if (t.counted) { first = &t; break; }
            if (first) d = std::fabs(first->soundS - as[4]->soundS);
            carried = first && d < 0.05 && b.roomNoiseNow() <= before + 0.01f;
        }
        say(carried, "START OVER while an E2 rings keeps the room it learned: the next E2 counts and rings as long as without the START OVER (within " + std::to_string(d * 1000).substr(0, 4) + " ms)");
        // (3) a room that gets louder (a fan, 15 dB): seen within about 30 s, then it stops keeping the fan; quiet again, it is the old room
        std::vector<float> room((size_t)(20 * gRate)), fan((size_t)(120 * gRate)); uint32_t sd = 11;
        for (float &v : room) { sd = sd * 1664525u + 1013904223u; v = 0.00129f * ((sd >> 8) / 8388608.0f - 1.0f); }
        for (float &v : fan) { sd = sd * 1664525u + 1013904223u; v = 0.00129f * 5.62f * ((sd >> 8) / 8388608.0f - 1.0f); }
        Session r(asPlayed(None), gRate);
        for (size_t i = 0; i < room.size(); i += 256) r.feed(room.data() + i, std::min<size_t>(256, room.size() - i));
        const double k0 = r.seconds(); const float quietRoom = r.roomNoiseNow();
        for (size_t i = 0; i < fan.size(); i += 256) r.feed(fan.data() + i, std::min<size_t>(256, fan.size() - i));
        const double keptFan = r.seconds() - k0; const float rose = r.roomRose();
        const bool listening = r.listeningOnly();
        play(r, 0, 14);   // his E2s with the fan off again
        say(rose > 12 && listening && keptFan < 50 && r.count(0) >= 2 && r.roomRose() == 0 && std::fabs(r.roomNoiseNow() - quietRoom) < 1.5,
            "a fan 15 dB over the room: judged " + std::to_string(rose).substr(0, 4) + " dB louder, " + std::to_string(keptFan).substr(0, 4) + " s of its 120 kept, then only listening; fan off, the E2s count (" + std::to_string(r.count(0)) + ") against the quiet room again");
        // (4) his nine E2s played OVER that fan (on for 60 s before he starts): the loud ones count and ring as long as in a
        // quiet room; his softest (peak -35 dB, about 12 dB over the fan) is lost under it, which is why the window says
        // the room got louder. Counted: at least 8, and none of them judged more than 0.1 s off the quiet room's length.
        {
            Session q(asPlayed(None), gRate); play(q, 0, 61);
            std::vector<double> quietLen; for (const Take &t : q.takes()) if (t.counted) quietLen.push_back(t.soundS);
            Session f(asPlayed(None), gRate);
            std::vector<float> mix((size_t)(20 * gRate)); uint32_t sf = 11;
            for (float &v : mix) { sf = sf * 1664525u + 1013904223u; v = 0.00129f * ((sf >> 8) / 8388608.0f - 1.0f); }
            const size_t lead = (size_t)(60 * gRate), n = (size_t)(61 * gRate);
            for (size_t i = 0; i < lead + n; i++) {
                sf = sf * 1664525u + 1013904223u; const float noise = 0.00129f * 5.62f * ((sf >> 8) / 8388608.0f - 1.0f);
                mix.push_back(noise + (i >= lead && i - lead < gTake.size() ? gTake[i - lead] : 0.f));
            }
            float roseDuring = 0;
            for (size_t i = 0; i < mix.size(); i += 256) { f.feed(mix.data() + i, std::min<size_t>(256, mix.size() - i)); roseDuring = std::max(roseDuring, f.roomRose()); }
            // pluck by pluck, in order: each counted one against the same pluck in the quiet room (the lost one skipped, once)
            std::vector<double> fanLen; for (const Take &t : f.takes()) if (t.counted) fanLen.push_back(t.soundS);
            double worst = 0; size_t qi = 0; int skipped = 0;
            for (double L : fanLen) {
                while (qi < quietLen.size() && std::fabs(quietLen[qi] - L) > 0.1 && skipped < 1 && qi + 1 < quietLen.size() && std::fabs(quietLen[qi + 1] - L) <= 0.1) { qi++; skipped++; }
                if (qi >= quietLen.size()) { worst = 9; break; }
                worst = std::max(worst, std::fabs(quietLen[qi] - L)); qi++;
            }
            say(f.count(0) >= 8 && roseDuring > 12 && worst <= 0.1 && quietLen.size() == 9,
                "his nine E2s over a fan 15 dB louder: " + std::to_string(f.count(0)) + " of 9 count (his softest, -35 dB, is lost under it), each within " + std::to_string(worst * 1000).substr(0, 5) + " ms of the same pluck's quiet-room length; the room read " + std::to_string(roseDuring).substr(0, 4) + " dB louder");
        }
    }
    {
        // the most a take holds: it pauses there and will not resume
        SessionOptions o; o.mostSeconds = 30;
        Session s(asPlayed(None), gRate, CutSettings{}, o);
        play(s, 0, 61);
        const double kept = s.seconds();
        s.resume();
        say(s.isFull() && s.paused() && kept >= 29.9 && kept <= 30.1, "a take that reaches its most (30 s here, 60 minutes in the plugin) pauses at " + std::to_string(kept).substr(0, 4) + " s and does not resume");
    }
    {
        // an instrument recorded in two sittings: three E2 already in the folder count, this sitting takes six, numbered on
        Session s(asPlayed(None), gRate);
        std::vector<int> have(s.list.size(), 0); have[0] = 3;
        s.setHave(have);
        const bool start = s.count(0) == 3 && s.countNow(0) == 0 && s.plucksHave() == 3;
        play(s, 0, 61);
        std::string first; for (const Take &t : s.takes()) if (t.counted) { first = t.words; break; }
        const bool took = s.count(0) == 9 && s.countNow(0) == 6 && s.line() == 1 && shotsOf(s.cut(), 0) == 6 && has(first, "Take 4 counted");
        s.goTo(0); s.redoLine();
        say(start && took && s.count(0) == 0 && s.redone(0) && s.plucksHave() == 0,
            "three E2 from an earlier sitting count: this one takes six (its first says \"" + first + "\"), then moves on; REDO LINE throws all nine away");
        // a full line from before is skipped at the start
        Session t(asPlayed(None), gRate); std::vector<int> full(t.list.size(), 0); full[0] = 9; t.setHave(full);
        say(t.line() == 1, "a line the folder already has all of is skipped: it starts on line 2");
    }

    // ------------------------------------------------------------ 3) the whole take, as if live
    printf("\n-- the 17-minute take, as if live%s\n", control == Count ? " [control: the list asks for 8 G2]" : control == Note ? " [control: line 1 asks for F2]" : control == Harmonics ? " [control: harmonics read three times]" : control == Hands ? " [control: no +1 TAKE]" : "");
    CutSettings how;
    if (control == Harmonics) { how.harmonicFromS = 0.12; how.harmonicEveryS = 0.24; how.harmonicToS = 0.60; }   // 120, 360 and 600 ms
    Session s(asPlayed(control), gRate, how, keepClips);   // that day's cut kept clipped body hits and marked them
    struct Press { double at; const char *want; bool done; std::string said; bool took; };
    std::vector<Press> presses;   // 1.6 s after each pluck hagstrom::kKeptByHand names: he has read the words by then
    for (const hagstrom::ByHand &k : hagstrom::kKeptByHand) presses.push_back({k.at + 1.6, k.words, false, "", false});
    float roseMost = 0;   // his own playing must never read as a louder room
    for (size_t i = 0; i < gTake.size(); i += 256) {
        s.feed(gTake.data() + i, std::min<size_t>(256, gTake.size() - i)); roseMost = std::max(roseMost, s.roomRose());
        if (control != Hands) for (Press &p : presses) if (!p.done && (i + 256) / gRate >= p.at) { p.done = true; p.said = s.lastLoud() ? s.lastLoud()->words : ""; p.took = s.plusTake(); }
    }
    s.pause();   // the end of the take: whatever was still ringing is judged
    const CutResult r = s.cut();
    int counted = 0; for (const Take &t : s.takes()) counted += t.counted;
    printf("plucks found: %zu (room noise %.1f dB from the whole take, %.1f dB while playing); the session heard %zu, counted %d; one-shots %zu\n", r.plucks, r.floorDb, s.roomNoiseNow(), s.takes().size(), counted, r.shots.size());
    hagstrom::grade(r.shots, gRate, hagstrom::referencePath(argv[0]));
    say(roseMost == 0, "17 minutes of his playing never read as a louder room (most: " + std::to_string(roseMost).substr(0, 4) + " dB over)");
    say(s.finished() && s.linesOwed() == 0, "it went down the whole list by itself: every line got its plucks and the list finished, no line button pressed");
    bool sameCounts = counted == (int)r.shots.size();
    for (int l = 0; l < s.list.size(); l++) if (s.count(l) != r.kept[l]) { sameCounts = false; printf("  line %d %s: counted %d, cut %d\n", l + 1, s.list.lines[l].cue, s.count(l), r.kept[l]); }
    say(sameCounts && r.ownMeasure == 0, "every counted pluck is cut, line by line (" + std::to_string(counted) + " counted, " + std::to_string(r.shots.size()) + " cut), each found again in the whole take");
    // FL hands a plugin its sound in blocks of its own size (208 samples on his setup), not 256: the answer must not
    // depend on it. The whole take again in 208s and in 4096s, the same two presses.
    if (control == None) for (size_t block : {(size_t)208, (size_t)4096}) {
        Session b(asPlayed(None), gRate, {}, keepClips);
        std::vector<bool> pressed(presses.size(), false);
        for (size_t i = 0; i < gTake.size(); i += block) {
            b.feed(gTake.data() + i, std::min(block, gTake.size() - i));
            for (size_t k = 0; k < presses.size(); k++) if (!pressed[k] && (i + block) / gRate >= presses[k].at) { pressed[k] = true; b.plusTake(); }
        }
        b.pause();
        const CutResult rb = b.cut();
        bool same = rb.shots.size() == r.shots.size();
        for (size_t i = 0; same && i < r.shots.size(); i++) same = rb.shots[i].start == r.shots[i].start && rb.shots[i].end == r.shots[i].end && rb.shots[i].file == r.shots[i].file && rb.shots[i].folder == r.shots[i].folder;
        say(same && b.finished(), "the same " + std::to_string(r.shots.size()) + " one-shots, sample for sample, when the take comes in blocks of " + std::to_string(block));
    }
    if (control != Hands) say(presses.size() == 2 && presses[0].took && presses[1].took && presses[0].said == presses[0].want && presses[1].said == presses[1].want,
        "the two plucks never read in their own octave were refused in words (\"" + presses[0].said + "\", \"" + presses[1].said + "\") and +1 TAKE counted each");
    int byHand = 0, takenBack = 0, weak = 0; std::string weakWords;
    for (const Take &t : s.takes()) {
        byHand += t.why == Why::ByHand; takenBack += t.why == Why::Undone;
        if (std::fabs(t.onset / gRate - 963.35) < 0.03) {   // the weak E5 harmonic three readings miss: counted by itself
            int own = 0; for (int i = 0; i < t.pluck.readings; i++) own += t.pluck.readMidi[i] == s.list.lines[t.line].midi;
            weak += t.why == Why::Counted && own > 0;
            weakWords = t.words + " (E5 in " + std::to_string(own) + " of its " + std::to_string(t.pluck.readings) + " readings)";
        }
    }
    say(weak == 1, "the weak E5 harmonic at 963.35 s is counted by itself: " + weakWords);
    say(byHand == (control == Hands ? 0 : 2) && takenBack == 0, "no other button was pressed: " + std::to_string(byHand) + " counted by hand, " + std::to_string(takenBack) + " taken back");
    // every note and harmonic it cut has a file name Frost Acoustic's reader finds its loudness in
    int unnamed = 0; for (const OneShot &o : r.shots) if ((o.kind == Kind::Note || o.kind == Kind::Harmonic) && acoustic::layerOf(o.file) < 0) unnamed++;
    say(unnamed == 0, "every note and harmonic it cut is named soft, medium or hard the way Frost Acoustic reads it");

    printf("\n%s%d ok, %d failed\n", control != None ? "[control] " : "", hagstrom::ok, hagstrom::bad);
    return hagstrom::bad ? 1 : 0;
}
