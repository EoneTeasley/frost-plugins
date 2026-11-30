// FROST SAMPLER's recording session: the recording half, grown out of Frost Booth Sheet. Header-only C++17, namespace
// frostsampler, no Apple or Audio Unit code.
//
// It listens from the moment it exists (no RECORD button: the window's RECORDING pill pauses it) and he plays down a
// list (src/note_list.hpp). The session keeps the sound he plays, hears each pluck, says in words whether it counts,
// counts the good ones, moves on by itself when a line has its plucks, and at the end cuts the take into one-shots.
//
// WHAT IS KEPT: not the quiet. Until something sounds over the room, and again after 12 s of nothing over it, the sound
// is only looked at (the meter, the room's noise) and the last second of it is held; the next sound starts a new stretch
// of the take with that second in front of it, so every pluck has the room before it. So a mic track left on all night
// keeps nothing but what was played.
//
// WHERE IT IS KEPT (2026-11-29): with SessionOptions::takeDir set (the plugin sets it), the take is a file of its own as
// it is played (src/take_file.hpp): a crash or a kill keeps it, the next Mic offers it back, and only about the last
// minute of it is in memory. Its most is what one 24-bit WAV holds (about 8 h 17 min at 48 kHz), or until the disk has
// under 2 GB free; either way it pauses and says why. Without a takeDir (the tests' control) it is in memory, 60 minutes
// at most, as before.
//
// WHAT IS ALREADY SAVED counts (setHave): an instrument recorded over several sittings carries on from what its folder
// holds. Those takes count toward each line's plucks; REDO LINE throws them away with the line (the save sets them
// aside); START OVER throws away only this sitting.
//
// WHAT COUNTS IS WHAT GETS CUT. A pluck is found, measured and judged ONCE, while he plays, by the cutter's own steps
// (src/cutter.hpp: onsets, measure, keep) on the take so far, against the line he is on. The count on the window is
// that decision, and cut() files exactly the counted plucks: it only works out where each one starts and ends, from
// the whole take. "What note was this pluck" is Frost Booth Sheet's judgeVotes, through the cutter's judge(): one
// owner. Booth Sheet's HitFinder (by path) is the instant "something was played" and the level meter; it does NOT
// count, because on the Hagstrom's 17-minute take it and the cutter disagree on 132 plucks (it heard 364 where the
// cutter finds 302, 2026-11-24), and only the cutter's plucks become sounds.
//
// The room's noise is the one thing a live session cannot know the way a finished take does (the cutter's is the level
// 10% of the WHOLE take is quieter than, and while he plays that figure drifts up to 2.7 dB as notes ring over each
// other). Live it is the lowest that figure has been since the first second (floorNow); where a sound ends is set at the
// end, from the whole take, so the one-shots' lengths are the cutter's own. Until a second of sound has been heard the
// room is taken as no louder than opt.startFloorDb (-60 dB: his room measures -65; a figure from one pluck would be the
// pluck). The room is learned while nothing is kept too, and START OVER keeps what was learned (the room did not change).
// A room louder than floorNow (a fan comes on, or a room louder than -60 dB from the start) is seen by its quietest
// moments: the level 1% of the last 30 s is quieter than. On his Hagstrom take, played without a stop, that figure rose
// at most 2.6 dB over its lowest and stayed under floorNow (the 10% figure rose 11 dB as notes rang over the gaps, so it
// cannot tell playing from a louder room); when it stands more than 6 dB over floorNow the room is judged that loud
// (floorUse) until it is quiet again.
//
// The buttons: BACK, NEXT (skip), a click on a line (goTo), UNDO TAKE (the pluck just played, or else the last one
// counted), +1 TAKE (count the last refused pluck anyway), REDO LINE (this line again from nothing), PAUSE / RESUME (the
// sound while paused is not kept), START OVER. A line never holds more plucks than it asks for, and once no line owes a
// pluck the sound stops being kept (8 s later, so the last pluck has rung out) until a button makes a line owe again.
//
// NOT the audio thread: feed() grows the take and reads pitch. In the plugin (piece 3) the audio thread hands its
// blocks to a worker that calls feed(), and the window reads the session under a lock.
#pragma once
#include <cstdio>
#include "note_list.hpp"
#include "take_file.hpp"

namespace frostsampler {

enum class Why { Counted, ByHand, WrongNote, WrongOctave, NoClearNote, Clipped, TooQuiet, TooShort, LineFull, Undone, NoLine };

// One pluck the session heard, in the order played.
struct Take {
    size_t onset = 0;        // where it starts in the take, in samples
    size_t next = 0;         // where the next pluck started, if one had when this was judged (0: none yet)
    int line = -1;           // the line it was played for
    int number = 0;          // which take of that line it became (1-based), 0 when not counted
    int order = 0;           // the order it was counted in over the whole session (0: never counted)
    float peakDb = -120;
    double soundS = 0;
    Heard heard;             // the note read, for the words
    Pluck pluck;             // as it was measured when it was judged (its onset counts from its stretch of the take)
    size_t stretch = 0;      // where that stretch starts
    Why why = Why::NoLine;
    bool counted = false;
    std::string words;       // what the window says about it
};

struct CutResult {
    std::vector<OneShot> shots;
    std::vector<int> kept;   // how many one-shots each line of the list got
    size_t plucks = 0;       // every pluck the whole take holds
    int ownMeasure = 0;      // counted plucks the whole take did not find again (cut on their own measure)
    float floorDb = -120;    // the room's noise, from the whole take
};

struct SessionOptions {
    bool handsFree = true;     // move to the next line by itself when a line has its plucks
    bool keepClipped = false;  // his pick: a clipped pluck is not counted. true keeps it and marks it "(clipped)"
    double mostSeconds = 0;    // the most a take holds: at that point it pauses. 0: in memory 60 minutes (11.5 MB a minute
                               // at 48 kHz); on disk what one 24-bit WAV holds when it is saved (8 hours at 48 kHz)
    std::string takeDir;       // where the take is kept as it is played (src/take_file.hpp); "": in memory, as before
    float startFloorDb = -60;  // the room is taken as no louder than this until something quieter is heard (-120: none,
                               // the room is whatever was heard first, as before 2026-11-25)
};

class Session {
public:
    using Options = SessionOptions;

    Session(NoteList l, double sampleRate, CutSettings s = {}, Options o = {}) : list(std::move(l)), rate(sampleRate), cutter(s), opt(o) {
        hop = cutter.hopSamples(rate);
        an.prepare(rate); hits.prepare(rate);
        if (!opt.takeDir.empty() && !x.attach(opt.takeDir, rate, &diskNo)) diskNo = "The take is kept in memory (at most 60 minutes): " + diskNo + ".";
        if (opt.mostSeconds <= 0) opt.mostSeconds = x.onDisk() ? takeMostSeconds(rate) : 3600;
        floorNow = opt.startFloorDb; recent.assign(kRecentSteps, 0);
        startOver();
    }

    // ------------------------------------------------------------ sound in
    // However the sound arrives (FL's 208 samples, a worker's 10 ms, two seconds at once after a stall), the take is
    // looked at when it reaches each 50 ms mark and never in between, so the answer does not depend on the block size.
    void feed(const float *mono, size_t n) {
        hits.process(mono, nullptr, (int)n);   // the instant flash and the meter run even while the sound is not kept
        while (n > 0 && keeping()) {
            if (quiet) {   // only looking: hold the last second, and start a stretch when something sounds
                // Nothing is owed and nothing is ringing (a folder that already holds the whole list, or the last line
                // done and rung out before): it is not recording, so the pill must not say RECORDING beside ALL DONE.
                if (done()) { px.clear(); pdb.clear(); resting = true; continue; }
                const size_t toStep = hop - (px.size() - pdb.size() * hop), take = std::min(n, toStep);
                px.insert(px.end(), mono, mono + take); mono += take; n -= take;
                if (take < toStep) break;
                const float v = Cutter::stepDb(px.data() + pdb.size() * hop, hop);
                pdb.push_back(v); noteStep(v);
                if (++quietSteps % kLookEvery == 0) learnRoom();   // the room is learned while only looking too
                if (v <= kDigitalSilenceDb) {   // nothing coming in at all (the track is not armed): not even held
                    idleDb.insert(idleDb.end(), pdb.begin(), pdb.end()); pdb.clear(); px.clear();
                    continue;
                }
                if (pdb.size() > kHeldSteps) { idleDb.push_back(pdb.front()); pdb.erase(pdb.begin()); px.erase(px.begin(), px.begin() + hop); }
                // a sound: the held second goes in front of it. Before the room is known (a second of sound), any sound
                // opens the take, so nothing he plays first is lost while the room is still being learned
                if (v > kDigitalSilenceDb && (!floorSet || v > floorUse() + kWakeOverFloorDb)) {
                    openStretch();
                    x.append(px.data(), px.size()); db.insert(db.end(), pdb.begin(), pdb.end());
                    px.clear(); pdb.clear(); quiet = false; loudStep = db.size();
                }
                continue;
            }
            const size_t toStep = (db.size() + 1) * hop - x.size(), take = std::min(n, toStep);
            if (!x.append(mono, take)) { pause(); full = true; fullWhy = Full::Disk; break; }   // the disk would not take it
            mono += take; n -= take;
            if (take < toStep) break;
            const float v = Cutter::stepDb(x.data() + db.size() * hop, hop);
            db.push_back(v); noteStep(v);
            if (v > floorUse() + cutter.settings().endOverFloorDb) loudStep = db.size();
            if (db.size() % kLookEvery == 0) look(false);
            // Nothing is owed (or he is past the last line) and the last pluck has had time to ring out: stop keeping
            // the sound, or a finished session left on a mic track would grow for ever.
            if (done() && x.size() >= idleFrom + (size_t)(cutter.maxSeconds(Kind::Note) * rate)) { closeStretch(); resting = true; continue; }
            // 12 s of nothing over the room: back to only looking
            if (floorSet && db.size() >= loudStep + kQuietSteps) { closeStretch(); quiet = true; continue; }
            // the most a take holds: stop there
            if (x.size() >= (size_t)(opt.mostSeconds * rate)) { pause(); full = true; fullWhy = Full::Most; continue; }
            // on disk: under 2 GB free, stop (looked at every 5 s of sound kept)
            if (x.onDisk() && db.size() % 500 == 0 && freeBytes(x.dir()) < kDiskLowBytes) { pause(); full = true; fullWhy = Full::Disk; }
        }
    }
    // the take holds opt.mostSeconds, or the disk is nearly full, and it has paused (PLAY IT, then START OVER, to go on)
    bool isFull() const { return full; }
    enum class Full { No, Most, Disk };
    Full fullReason() const { return full ? fullWhy : Full::No; }
    double mostSeconds() const { return opt.mostSeconds; }
    // the take on disk (src/take_file.hpp): where, or why it is in memory instead ("" when it was never asked for)
    bool onDisk() const { return x.onDisk(); }
    const std::string &takeFile() const { return x.path(); }
    const std::string &notOnDisk() const { return diskNo; }
    // the names a left-over take file says it was (the recorder sets them), and whether a clean close leaves it
    void labelTake(const std::string &instrument, const std::string &sitting) { x.label(instrument, sitting, list.id); }
    void keepTakeFile(bool k = true) { x.keepOnClose(k); }
    size_t takeHeldBytes() const { return x.heldBytes(); }
    void corruptTakeForControl() { x.corruptForControl = true; }   // tools: --control-disk

    // ------------------------------------------------------------ where he is
    int line() const { return cur; }                                   // list.size() = the list is finished
    bool finished() const { return cur >= list.size(); }
    bool paused() const { return isPaused; }
    bool keeping() const { return !isPaused && !resting; }             // recording (it keeps what sounds over the room)
    bool listeningOnly() const { return keeping() && quiet; }            // recording, and nothing over the room just now
    // a line's takes: this sitting's and the ones its folder already holds
    int count(int l) const { return l >= 0 && l < list.size() ? counts[l] + have[l] : 0; }
    int countNow(int l) const { return l >= 0 && l < list.size() ? counts[l] : 0; }   // this sitting's alone
    int haveBefore(int l) const { return l >= 0 && l < list.size() ? have[l] : 0; }
    bool redone(int l) const { return l >= 0 && l < list.size() && redid[l]; }
    // What the instrument's folder already holds, per line (src/recorder.hpp reads it): they count toward each line.
    // Lines that are full are skipped, and if he is on one, he moves to the first that owes.
    void setHave(std::vector<int> h) {
        h.resize(list.size(), 0);
        for (int l = 0; l < list.size(); l++) h[l] = std::max(0, std::min(h[l], list.lines[l].takes - counts[l]));
        haveFromFolder = h; have = h; redid.assign(list.size(), false);
        if (!finished() && total(cur) >= list.lines[cur].takes) {
            for (int i = 0; i < list.size(); i++) if (total(i) < list.lines[i].takes) { goTo(i); return; }
            goTo(list.size());
        }
        wake();   // fewer in the folder than before (a rename): a line owes again, so listen again
    }
    const std::vector<Take> &takes() const { return heard; }
    const Take *last() const { return heard.empty() ? nullptr : &heard.back(); }
    // The pluck whose words are on the window: the newest one judged that was not just a sound too quiet to keep (a
    // finger on a string after a pluck must not wipe "HEARD D3. Wanted C3: not counted." off the screen), or the one a
    // button last changed. +1 TAKE acts on this one and no other.
    const Take *lastLoud() const { return shown >= 0 && (size_t)shown < heard.size() ? &heard[shown] : nullptr; }
    // every line has its plucks, or he has gone past the last line
    bool done() const { return finished() || linesOwed() == 0; }
    double seconds() const { return (double)x.size() / rate; }
    const CutSettings &settings() const { return cutter.settings(); }
    float roomNoiseNow() const { return floorUse(); }                  // the room's noise as it is judged by while he plays
    float roomRose() const { return rise; }                            // how much louder the room is than floorNow (0: not)
    const TakeStore &take() const { return x; }
    // how loud the next pluck of this line should be (Booth Sheet's soft, medium, hard by thirds)
    boothsheet::Loud loudNow() const {
        if (finished()) return boothsheet::Loud::Any;
        const boothsheet::Line &ln = list.lines[cur];
        return boothsheet::loudFor(ln, std::min(total(cur), ln.takes - 1));
    }
    int plucksCounted() const { int n = 0; for (int c : counts) n += c; return n; }   // this sitting's
    int plucksHave() const { int n = 0; for (int c : have) n += c; return n; }        // the folder's, still standing
    int plucksWanted() const { return boothsheet::totalTakes(list.sheet()); }
    // how many lines still need plucks
    int linesOwed() const { int n = 0; for (int l = 0; l < list.size(); l++) n += total(l) < list.lines[l].takes; return n; }

    const NoteList list;
    const double rate;
    boothsheet::HitFinder hits;   // Frost Booth Sheet's, by path: hits (the flash), lastPeakDb, levelDb (the meter)

    // ------------------------------------------------------------ the buttons
    void goTo(int l) { goToFrom(l, x.size()); }
    void next() { goTo(cur + 1); }
    void back() { if (cur > 0) goTo(cur - 1); }

    // Take back the pluck he just played, if one is still ringing and not judged yet; otherwise the last pluck that was
    // counted, wherever it is, and go to its line. With nothing to take back, nothing changes.
    bool undoTake() {
        const size_t before = heard.size();
        look(true);   // what is still ringing is judged now, on what there is of it
        long t = -1;
        for (size_t i = heard.size(); i-- > before;) if (heard[i].line >= 0 && heard[i].why != Why::TooQuiet) { t = (long)i; break; }
        if (t < 0) for (size_t i = 0; i < heard.size(); i++) if (heard[i].counted && (t < 0 || heard[i].order > heard[t].order)) t = (long)i;
        if (t < 0) return false;
        Take &k = heard[t];
        const int l = k.line;
        k.words = k.counted ? "Take " + std::to_string(k.number) + " taken back." : std::string("Taken back.");
        if (k.counted) counts[l]--;
        k.counted = false; k.number = 0; k.order = 0; k.why = Why::Undone;
        shown = t; idleFrom = x.size();
        if (l != cur) goTo(l); else wake();
        return true;
    }
    // Count the pluck whose words are on the window anyway (lastLoud), if it was refused and is on this line: he heard
    // it and it was right. A sound too quiet to keep is never on the window; when the pluck there was counted, or the
    // line is full, there is nothing to add.
    bool plusTake() {
        look(false);
        if (finished() || shown < 0 || total(cur) >= list.lines[cur].takes) return false;
        Take &t = heard[shown];
        if (t.line != cur || t.counted || t.why == Why::Undone || t.why == Why::NoLine || t.why == Why::TooQuiet) return false;
        t.counted = true; t.why = Why::ByHand; ++counts[cur]; t.number = total(cur); t.order = ++counted;
        t.words = "TAKE " + std::to_string(t.number) + " COUNTED BY HAND.";
        idleFrom = x.size();
        moveOnIfDone(cur, 0);
        return true;
    }
    // This line again from nothing: every pluck played for it so far is thrown away, one still ringing included (it
    // is thrown away when its turn to be judged comes; other lines' plucks are judged as usual).
    void redoLine() {
        if (finished()) return;
        look(false);
        long last = -1;
        for (size_t i = 0; i < heard.size(); i++) {
            Take &t = heard[i];
            if (t.line != cur || t.why == Why::Undone) continue;
            t.counted = false; t.number = 0; t.order = 0; t.why = Why::Undone; t.words = "Thrown away: the line is being played again."; last = (long)i;
        }
        counts[cur] = 0; deadBefore[cur] = x.size();
        if (have[cur]) { have[cur] = 0; redid[cur] = true; }   // the folder's takes of this line go too (set aside at the save)
        if (last >= 0) shown = last;
        idleFrom = x.size();
        wake();
    }
    // Stop keeping the sound. What was ringing is judged on what there is of it.
    void pause() {
        if (isPaused) return;
        if (!resting && !quiet) closeStretch();
        isPaused = true;
    }
    // A full take does not go on (PLAY IT, then START OVER).
    void resume() {
        if (!isPaused || full) return;
        isPaused = false;
        if (resting) return;
        quiet = true; px.clear(); pdb.clear();   // it starts by listening, and the next sound opens a stretch
    }
    // This sitting thrown away, back on the first line that owes. A pause stays a pause: it does not start recording by
    // itself. What the folder already holds still counts (REDO LINE's throwing it away is undone too).
    void startOver() {
        x.clear(); db.clear(); heard.clear(); spans.clear(); segs.clear(); idleDb.clear(); px.clear(); pdb.clear();
        counts.assign(list.size(), 0); deadBefore.assign(list.size(), 0); cur = 0; counted = 0; shown = -1; decided = -1;
        haveFromFolder.resize(list.size(), 0); have = haveFromFolder; redid.assign(list.size(), false);
        // the room as learned so far (floorNow, floorSet, the last 30 s) stays: START OVER does not change the room
        resting = false; idleFrom = 0; quiet = true; loudStep = 0; full = false; fullWhy = Full::No; quietSteps = 0;
        spans.push_back({0, list.size() ? 0 : -1});
        if (plucksHave()) setHave(haveFromFolder);
    }

    // ------------------------------------------------------------ the end: the take as one-shots
    // Every counted pluck, cut. Which plucks they are was decided while he played; here each one is found again in the
    // whole take (whose room noise is now known) so its start and end are the cutter's own. Nothing is written here
    // (saving is ../FrostSuite/kit/wav.hpp's writer, in piece 3, never on the audio thread).
    CutResult cut() const {
        CutResult r; r.kept.assign(list.size(), 0);
        r.floorDb = roomNoise();
        const size_t near = (size_t)(cutter.settings().mergeS * rate);   // two starts closer than this are one pluck
        frosttune::Analyser reader; reader.prepare(rate);
        for (size_t si = 0; si < segs.size(); si++) {
            const size_t a = segs[si], b = si + 1 < segs.size() ? segs[si + 1] : x.size();
            if (b <= a) continue;
            const float *seg = x.data() + a, *segDb = db.data() + a / hop;
            const size_t n = b - a, nh = n / hop;
            const std::vector<Pluck> ev = cutter.findPlucksOver(seg, n, rate, segDb, nh, r.floorDb);
            r.plucks += ev.size();
            std::vector<bool> used(ev.size(), false);
            for (const Take &t : heard) {
                if (!t.counted || t.stretch != a) continue;
                // The same pluck in the whole take: the one that starts nearest (the two can differ by a step or a
                // quiet lead-in), or else the one this pluck sits inside (live, a lower noise figure can split one
                // pluck in two: 685.5 s on the Hagstrom take).
                long j = -1; size_t bestD = near;
                for (size_t i = 0; i < ev.size(); i++) {
                    const size_t d = ev[i].onset > t.pluck.onset ? ev[i].onset - t.pluck.onset : t.pluck.onset - ev[i].onset;
                    if (!used[i] && d < bestD) { bestD = d; j = (long)i; }
                }
                if (j < 0) for (size_t i = 0; i < ev.size(); i++)
                    if (!used[i] && ev[i].onset <= t.pluck.onset && (i + 1 == ev.size() || ev[i + 1].onset > t.pluck.onset)) j = (long)i;
                Pluck p; size_t next = n;
                if (j >= 0) { used[j] = true; p = ev[j]; if ((size_t)j + 1 < ev.size()) next = ev[j + 1].onset; }
                else {   // the whole take does not start a pluck there: measure this one again where it was heard
                    for (const Pluck &e : ev) if (e.onset > t.pluck.onset) { next = e.onset; break; }
                    p = cutter.measure(reader, seg, n, rate, segDb, nh, r.floorDb, t.pluck.onset / hop, next / hop, list.info[t.line].kind);
                    r.ownMeasure++;
                }
                const Kind k = list.info[t.line].kind;
                const Cut c = cutter.cutPluck(seg, n, rate, p, next, cutter.maxSeconds(k));
                OneShot s; s.line = t.line; s.kind = k; s.folder = list.info[t.line].folder; s.group = list.info[t.line].name;
                s.onset = a + p.onset; s.start = a + c.start; s.end = a + c.end; s.peak = c.peak; s.clipped = c.clipped; s.byHand = t.why == Why::ByHand;
                r.shots.push_back(s); r.kept[t.line]++;
            }
        }
        nameOneShots(r.shots);
        return r;
    }

private:
    struct Span { size_t from; int line; };
    static constexpr size_t kLookEvery = 5;        // the take is looked at every 50 ms of sound
    static constexpr double kMargin = 0.05;        // on top of what the cutter says a pluck needs before it can be measured
    static constexpr float kDigitalSilenceDb = -110;   // nothing coming in at all (the track is not armed)
    static constexpr size_t kFloorAfterSteps = 100;    // the room's noise is trusted from the first second of sound
    static constexpr size_t kRecentSteps = 3000;       // the last 30 s, for a room that gets louder
    static constexpr float kRoomRoseDb = 6;            // the 30 s quietest figure over floorNow that means a louder room

    Cutter cutter;
    Options opt;
    size_t hop = 480;
    frosttune::Analyser an;

    TakeStore x;                  // the take: every stretch recorded, end to end (in memory, or a file: src/take_file.hpp)
    std::string diskNo;           // why the take is not on disk, when it was asked to be
    std::vector<float> db;        // its loudness in 10 ms steps
    std::vector<size_t> segs;     // where each stretch starts (a new one after every pause)
    std::vector<Span> spans;      // which line he was on, from which sample
    std::vector<Take> heard;
    std::vector<int> counts;
    int cur = 0;
    long decided = -1;            // the step of the last pluck judged in this stretch (-1: none)
    float floorNow = -120;        // the room's noise, as far as it is known while he plays (the lowest it has been)
    bool floorSet = false;
    std::vector<float> recent;    // the last kRecentSteps steps (not digital silence), a ring
    size_t recentAt = 0, recentN = 0, quietSteps = 0;
    float rise = 0;               // how much louder the room's quietest moments are than floorNow (0 under kRoomRoseDb)
    float floorUse() const { return floorNow + rise; }
    bool isPaused = false;
    bool resting = false;         // nothing is owed and the sound is no longer kept
    size_t idleFrom = 0;          // where in the take the count or the line last changed
    int counted = 0;              // how many plucks have been counted so far, for their order
    long shown = -1;              // the take whose words are on the window (lastLoud)
    std::vector<size_t> deadBefore;   // per line: plucks that started before this were thrown away by REDO LINE
    std::vector<int> have, haveFromFolder;   // per line: takes the folder already holds (still standing; as read)
    std::vector<bool> redid;          // per line: REDO LINE threw the folder's takes away
    // only looking, not keeping (before the first sound, and after a quiet spell): the last second, held
    static constexpr size_t kHeldSteps = 100;          // 1 s
    static constexpr size_t kQuietSteps = 1200;        // 12 s of nothing over the room
    static constexpr float kWakeOverFloorDb = 12;      // a sound this far over the room opens a stretch (a pluck needs 15)
    bool quiet = true;
    std::vector<float> px, pdb, idleDb;   // the held second and its steps; the steps looked at and let go (the room's noise)
    size_t loudStep = 0;              // the last 10 ms step that stood over the room
    bool full = false;                // the most a take holds, or the disk nearly full
    Full fullWhy = Full::No;

    // Go to a line; the line counts from sample `from` on (now, for a button; where the next pluck started, when the
    // session moves on by itself and that pluck is already ringing).
    void goToFrom(int l, size_t from) {
        cur = std::max(0, std::min(l, list.size()));
        idleFrom = x.size();
        if (!spans.empty() && spans.back().from > from) from = x.size();   // a button was pressed since: it stands
        if (resting && !done()) { resting = false; quiet = true; px.clear(); pdb.clear(); from = x.size(); }
        if (quiet) from = x.size();   // nothing is ringing in a stretch: the line counts from the next sound on
        spans.push_back({from, cur < list.size() ? cur : -1});
    }
    // A button made a line owe a pluck again while the sound was not being kept: listen again (the next sound opens a stretch).
    void wake() {
        if (!resting || done()) return;
        resting = false; quiet = true; px.clear(); pdb.clear();
        spans.push_back({x.size(), cur < list.size() ? cur : -1});
    }

    int total(int l) const { return counts[l] + have[l]; }

    // A stretch of the take ends (a pause, the end of the list, a quiet spell): what is ringing is judged, and it ends on
    // a whole 10 ms step.
    void closeStretch() { look(true); x.resize(db.size() * hop); }
    void openStretch() { segs.push_back(x.size()); decided = -1; }

    // The room's noise over the take so far: the level 10% of it is quieter than (the cutter's own figure), leaving
    // out digital silence (a track that was not armed yet), which is no room at all.
    float roomNoise(size_t *steps = nullptr) const {
        std::vector<float> real; real.reserve(db.size() + idleDb.size() + pdb.size());
        for (float v : db) if (v > kDigitalSilenceDb) real.push_back(v);
        for (float v : idleDb) if (v > kDigitalSilenceDb) real.push_back(v);   // the quiet that was looked at, not kept
        if (quiet) for (float v : pdb) if (v > kDigitalSilenceDb) real.push_back(v);   // the held second (not yet in db)
        if (steps) *steps = real.size();
        return Cutter::floorOf(std::move(real));
    }

    // The room's noise so far. The cutter's figure climbs while notes ring over each other, so from the first second on
    // the lowest it has been is kept; before that it is no louder than opt.startFloorDb.
    void learnRoom() {
        size_t steps = 0;
        const float f = roomNoise(&steps);
        if (!steps) return;
        // never louder than opt.startFloorDb from what was heard alone: the first second may be one ringing note. A room
        // that really is louder than that is seen by noteStep (its quietest moments), as a louder room is.
        if (opt.startFloorDb <= -120) floorNow = floorSet ? std::min(floorNow, f) : f;   // no start figure (the old way)
        else floorNow = std::min(floorSet ? floorNow : opt.startFloorDb, f);
        if (steps >= kFloorAfterSteps) floorSet = true;
    }
    // every 10 ms step, kept or only looked at: the last 30 s, and whether its quietest moments rose
    void noteStep(float v) {
        if (v <= kDigitalSilenceDb) return;
        recent[recentAt] = v; recentAt = (recentAt + 1) % kRecentSteps; recentN = std::min(recentN + 1, kRecentSteps);
        if (recentN < kRecentSteps || recentAt % 10) return;   // a full 30 s, looked at every 100 ms
        std::vector<float> w(recent); const size_t k = kRecentSteps / 100;
        std::nth_element(w.begin(), w.begin() + k, w.end());
        const float q = w[k];
        rise = q - floorNow > kRoomRoseDb ? q - floorNow : 0;
    }

    int lineAt(size_t sample) const {
        int l = -1;
        for (const Span &s : spans) { if (s.from > sample) break; l = s.line; }
        return l;
    }
    // Find the plucks in the take so far that can be judged now, and judge them. `all`: judge every pluck there is,
    // on what there is of it (a pause, a button that needs the count right).
    void look(bool all) {
        if (!keeping() || quiet || db.empty() || segs.empty()) return;
        learnRoom();
        const size_t seg0 = segs.back() / hop, nh = db.size();
        if (nh <= seg0) return;
        // Carry on from the last pluck judged: from there on the plucks are the ones the whole take will give.
        const std::vector<size_t> on = cutter.onsets(db.data() + seg0, nh - seg0, floorUse(), decided >= 0 ? decided - (long)seg0 : -1);
        const size_t s0 = segs.back();
        for (size_t i = 0; i < on.size(); i++) {
            const size_t h = seg0 + on[i];
            const bool hasNext = i + 1 < on.size();
            const size_t endStep = hasNext ? seg0 + on[i + 1] : nh;
            const int l = lineAt(h * hop);
            const double have = (double)(nh - h) * cutter.settings().hopS;
            if (!all) {
                const Kind k = l >= 0 ? list.info[l].kind : Kind::Noise;
                const bool readsNote = l >= 0 && list.lines[l].midi >= 0 && (k == Kind::Note || k == Kind::Harmonic);
                if (have < cutter.secondsToMeasure(k, readsNote) + kMargin) break;                                    // not all of it is here yet
                if (!hasNext && have < (l >= 0 ? cutter.minSoundS(k) : 0) + cutter.settings().endHoldS + kMargin) break;   // still ringing: wait
            }
            Pluck p = cutter.measure(an, x.data() + s0, x.size() - s0, rate, db.data() + seg0, nh - seg0, floorUse(), h - seg0, endStep - seg0, l >= 0 ? list.info[l].kind : Kind::Note);
            judgeTake(p, s0, l, hasNext ? endStep * hop : 0);
            decided = (long)h;
        }
    }

    void judgeTake(const Pluck &p, size_t s0, int l, size_t nextOnset) {
        Take t; t.onset = s0 + p.onset; t.next = nextOnset; t.line = l; t.peakDb = p.peakDb; t.soundS = p.soundS; t.pluck = p; t.stretch = s0;
        if (l < 0) { t.words = "Not recording: the list is finished."; heard.push_back(t); return; }
        const boothsheet::Line &ln = list.lines[l];
        const Kind k = list.info[l].kind;
        t.heard = judge(p, ln);
        const Cut c = cutter.cutPluck(x.data() + s0, x.size() - s0, rate, p, nextOnset ? nextOnset - s0 : x.size() - s0, cutter.maxSeconds(k));
        const Refusal no = cutter.refusal(p, k, ln);   // the cutter's own reason, in the order it is told
        const std::string heardName = t.heard.midi >= 0 ? noteWithOctave(t.heard.midi) : std::string();
        char buf[200];
        if (t.onset < deadBefore[l]) {
            t.why = Why::Undone; snprintf(buf, sizeof buf, "Thrown away: the line is being played again.");
        } else if (no == Refusal::TooQuiet) {
            // one decimal, two when one would print the limit itself ("-40.0, it needs -40" reads as a contradiction)
            const bool close = std::lround(p.peakDb * 10) == std::lround(cutter.minDb(k) * 10);
            t.why = Why::TooQuiet; snprintf(buf, sizeof buf, close ? "Too quiet (%.2f dB, it needs %.0f): not counted." : "Too quiet (%.1f dB, it needs %.0f): not counted.", p.peakDb, cutter.minDb(k));
        } else if (no == Refusal::WrongNote) {
            t.why = t.heard.midi >= 0 ? Why::WrongNote : Why::NoClearNote;
            if (t.heard.midi >= 0) snprintf(buf, sizeof buf, "HEARD %s. Wanted %s: not counted.", heardName.c_str(), ln.cue);
            else snprintf(buf, sizeof buf, "No clear note. Wanted %s: not counted.", ln.cue);
        } else if (no == Refusal::WrongOctave) {
            // the right name in the wrong octave: the open string where the 12th fret was asked, or a weak high note read low
            const int oct = (int)std::lround(std::abs(ln.midi - t.heard.midi) / 12.0);
            const std::string by = oct == 1 ? "an octave" : std::to_string(oct) + " octaves";
            t.why = Why::WrongOctave;
            snprintf(buf, sizeof buf, "HEARD %s, %s %s %s: not counted.", heardName.c_str(), by.c_str(), t.heard.midi < ln.midi ? "under" : "over", noteWithOctave(ln.midi).c_str());
        } else if (c.clipped && !opt.keepClipped) {
            t.why = Why::Clipped; snprintf(buf, sizeof buf, "TOO LOUD, it clipped: not counted.");
        } else if (no == Refusal::TooShort) {
            t.why = Why::TooShort; snprintf(buf, sizeof buf, "Rang %.1f s. Let it ring %.1f s: not counted.", p.soundS, cutter.minSoundS(k));
        } else if (total(l) >= ln.takes) {
            t.why = Why::LineFull; snprintf(buf, sizeof buf, "%s has its %d. REDO LINE to play it again: not counted.", ln.cue, ln.takes);
        } else {
            t.counted = true; t.why = Why::Counted; ++counts[l]; t.number = total(l); t.order = ++counted;
            if ((k == Kind::Note || k == Kind::Harmonic) && ln.midi >= 0) {   // the note was read, in its own octave
                const int c100 = (int)std::lround(t.heard.cents);
                if (std::abs(c100) < 3) snprintf(buf, sizeof buf, "HEARD %s, in tune. Take %d counted.", heardName.c_str(), t.number);
                else snprintf(buf, sizeof buf, "HEARD %s, %d cents %s. Take %d counted.", heardName.c_str(), std::abs(c100), c100 > 0 ? "sharp" : "flat", t.number);
            } else snprintf(buf, sizeof buf, "TAKE %d COUNTED.", t.number);
        }
        t.words = buf;
        const bool good = t.counted, loud = t.why != Why::TooQuiet;
        heard.push_back(t);
        if (loud) shown = (long)heard.size() - 1;
        if (good) { idleFrom = x.size(); moveOnIfDone(l, nextOnset); }
    }

    // `nextOnset`: where the next pluck started, if one already has (it is the new line's first pluck: he did not wait
    // for the window to change), or 0.
    void moveOnIfDone(int l, size_t nextOnset) {
        if (!opt.handsFree || l != cur || total(l) < list.lines[l].takes) return;
        const size_t from = nextOnset ? nextOnset : x.size();
        // the next line that still needs plucks: after this one first, then any before it
        for (int i = cur + 1; i < list.size(); i++) if (total(i) < list.lines[i].takes) { goToFrom(i, from); return; }
        for (int i = 0; i < cur; i++) if (total(i) < list.lines[i].takes) { goToFrom(i, from); return; }
        goToFrom(list.size(), from);
    }
};

}  // namespace frostsampler
