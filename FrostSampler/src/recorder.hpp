// FROST SAMPLER's recorder: the recording session (src/session.hpp) run from a plugin, and the saving of what it cut.
// Header-only C++17, namespace frostsampler, no Apple or Audio Unit code, so tools/rectest.cpp runs it bare.
//
// THREE THREADS, and what each may touch:
//   the audio thread   process(): mixes the block to mono into a ring. Never locks, never allocates.
//   the worker         every 10 ms takes what is in the ring and feeds the Session, runs the buttons that were pressed,
//                      saves when asked, and leaves a Snapshot for the window. It is the only thread that touches the Session.
//   the window         press() queues a button, snapshot() copies the last Snapshot. Neither waits on the Session.
//
// SAVING (never on the audio thread): the session's one-shots, cut and levelled, each written through the suite's one
// writer (../../FrostSuite/kit/wav.hpp) into the instrument's own folder in his FL sample library,
// "6 My Recordings/<instrument>/", in the folders Frost Acoustic reads (src/note_list.hpp), with the whole take in
// "0 Full takes". A text file in the folder ("Frost Sampler.txt") says which list it was recorded from and lists every file
// written, each with the sitting that wrote it, so a later save knows which files are its own: one that is no longer
// wanted is MOVED into "_replaced <time>", never deleted, and a folder that holds sounds Frost Sampler did not make is
// refused.
//
// SEVERAL SITTINGS, ONE INSTRUMENT: a list of 300-odd plucks is not played in one go. A sitting that saves into a folder
// an earlier sitting filled never touches the earlier files: its own are numbered after them ("E2 04 (soft).wav" after
// three), and the earlier takes count toward each line when the sitting starts (Session::setHave), so it carries on.
// Only REDO LINE sets an earlier sitting's takes of that line aside (moved, not deleted). A folder recorded with another
// list is refused: one folder, one list.
#pragma once
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <map>
#include <condition_variable>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <thread>
#include "session.hpp"
#include "take_file.hpp"
#include "../../FrostSuite/kit/wav.hpp"

namespace frostsampler {

inline constexpr const char *kLibraryGroup = "6 My Recordings";   // his sample library's group for what he records
inline constexpr const char *kMarkerFile = "Frost Sampler.txt";
inline constexpr const char *kTakesFolder = "0 Full takes";

// where recorded instruments live: his FL sample library (Frost Acoustic's own root; FROST_ACOUSTIC_SAMPLES moves it for tests)
inline std::string instrumentsRoot() { return acoustic::sampleRoot() + "/" + kLibraryGroup; }

// an instrument's name as a folder name: no slashes, colons or leading dots, one space at a time, trimmed, 60 bytes at most cut between letters ("" if nothing is left)
inline std::string folderName(const std::string &name) {
    std::string out;
    for (unsigned char c : name) {   // a run of spaces is one space
        const char ch = (c == '/' || c == ':' || c == '\\' || c < 0x20) ? ' ' : (char)c;
        if (ch == ' ' && !out.empty() && out.back() == ' ') continue;
        out += ch;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    size_t a = 0; while (a < out.size() && (out[a] == ' ' || out[a] == '.')) a++;
    out = out.substr(a);
    if (out.size() > 60) {   // cut on a letter's first byte, never inside one (UTF-8 continuation bytes are 10xxxxxx)
        size_t n = 60; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80) n--;
        out.resize(n);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

inline std::string stamp(const char *format) {
    std::time_t t = std::time(nullptr); std::tm tm{}; localtime_r(&t, &tm);
    char b[64]; std::strftime(b, sizeof b, format, &tm); return b;
}

// What a folder's "Frost Sampler.txt" says: the list it was recorded from and the files Frost Sampler wrote there, each
// with the sitting that wrote it ("<sitting>\t<file>"; a line with no tab is from before sittings were written down).
struct Marker {
    bool found = false; std::string list, instrument;
    std::vector<std::string> files, sitting;   // the same length: sitting[i] wrote files[i]
};
inline Marker readMarker(const std::string &folder) {
    Marker m; std::ifstream f(folder + "/" + kMarkerFile); std::string line; bool inFiles = false;
    if (!f) return m;
    m.found = true;
    while (std::getline(f, line)) {
        if (inFiles) {
            if (line.empty()) continue;
            const size_t tab = line.find('\t');
            m.sitting.push_back(tab == std::string::npos ? std::string("earlier") : line.substr(0, tab));
            m.files.push_back(tab == std::string::npos ? line : line.substr(tab + 1));
            continue;
        }
        if (line.rfind("list: ", 0) == 0) m.list = line.substr(6);
        else if (line.rfind("instrument: ", 0) == 0) m.instrument = line.substr(12);
        else if (line == "files:") inFiles = true;
    }
    return m;
}

// A line's files are "<its folder>/<its name> NN...wav": this is the part before the number.
inline std::string linePrefix(const NoteList &l, int i) { return l.info[i].folder + "/" + l.info[i].name + " "; }
// The number after a line's prefix in a file's path, or 0.
inline int fileNumber(const std::string &file, const std::string &prefix) {
    if (file.compare(0, prefix.size(), prefix) != 0) return 0;
    int n = 0; size_t i = prefix.size();
    if (i >= file.size() || !isdigit((unsigned char)file[i])) return 0;
    for (; i < file.size() && isdigit((unsigned char)file[i]); i++) n = n * 10 + (file[i] - '0');
    return n;
}
// How many of `files` belong to each line of `l`. Lines that share a folder and a name (two stretches of one note) share
// its files, the first line first, each up to its takes.
inline std::vector<int> takesPerLine(const NoteList &l, const std::vector<std::string> &files) {
    std::vector<int> per(l.size(), 0);
    std::vector<bool> doneLine(l.size(), false);
    for (int i = 0; i < l.size(); i++) {
        if (doneLine[i]) continue;
        const std::string p = linePrefix(l, i);
        int n = 0; for (const std::string &f : files) n += fileNumber(f, p) > 0;
        for (int j = i; j < l.size(); j++) if (!doneLine[j] && linePrefix(l, j) == p) { per[j] = std::min(n, l.lines[j].takes); n -= per[j]; doneLine[j] = true; }
    }
    return per;
}

// What an instrument's folder already holds for `list`, written by sittings other than `sitting`: the takes per line,
// and why the folder cannot take this list at all ("" when it can).
struct Holds { std::vector<int> per; int takes = 0; std::string why; };
inline Holds folderHolds(const std::string &root, const std::string &instrument, const NoteList &list, const std::string &sitting) {
    namespace fs = std::filesystem; std::error_code ec;
    Holds h; h.per.assign(list.size(), 0);
    const std::string name = folderName(instrument);
    if (name.empty()) return h;
    const fs::path dir = fs::path(root) / name;
    const Marker m = readMarker(dir.string());
    if (!m.found) {
        if (fs::exists(dir, ec) && !fs::is_empty(dir, ec)) h.why = "\"" + name + "\" already holds sounds Frost Sampler did not make. Pick another name.";
        return h;
    }
    std::vector<std::string> theirs;
    for (size_t i = 0; i < m.files.size(); i++) if (m.sitting[i] != sitting && fs::exists(dir / m.files[i], ec)) theirs.push_back(m.files[i]);
    if (!m.list.empty() && m.list != list.id && !theirs.empty()) {
        NoteList other; const std::string was = findList(m.list, other) ? other.instrument : m.list;
        h.why = "\"" + name + "\" was recorded with another list (" + was + "). Give this one another name.";
        return h;
    }
    h.per = takesPerLine(list, theirs);
    for (int n : h.per) h.takes += n;
    return h;
}

struct SaveReport { bool ok = false; int files = 0, setAside = 0, earlier = 0; std::string folder, why; };

// Cut the session and write it. `root` is where instrument folders live; `takeName` names this sitting (its whole take's
// file, and the sitting its files are written down under: the same on every save of one sitting, so a later save
// replaces its own files and no one else's).
inline SaveReport saveInstrument(const Session &s, const std::string &root, const std::string &instrument, const std::string &takeName) {
    namespace fs = std::filesystem;
    SaveReport r; std::error_code ec;
    const std::string name = folderName(instrument);
    if (name.empty()) { r.why = "Give the instrument a name first."; return r; }
    const fs::path dir = fs::path(root) / name; r.folder = dir.string();
    const Holds holds = folderHolds(root, instrument, s.list, takeName);
    if (!holds.why.empty()) { r.why = holds.why; return r; }
    const CutResult cut = s.cut();
    if (cut.shots.empty()) { r.why = "Nothing is counted yet, so there is nothing to save."; return r; }
    if (!fs::is_directory(fs::path(root), ec)) { r.why = "His sample library is not there: " + root; return r; }
    const Marker old = readMarker(dir.string());

    // the earlier sittings' files (kept, unless REDO LINE threw their line away) and this sitting's own from its last save
    std::vector<std::pair<std::string, std::string>> earlier;   // sitting, file
    std::set<std::string> mine, theirs;
    const fs::path aside = dir / ("_replaced " + stamp("%Y-%m-%d %H.%M.%S"));
    auto setAside = [&](const std::string &f) {
        fs::create_directories((aside / f).parent_path(), ec);
        fs::rename(dir / f, aside / f, ec);
        if (!ec) r.setAside++;
    };
    for (size_t i = 0; i < old.files.size(); i++) {
        const std::string &f = old.files[i];
        if (!fs::exists(dir / f, ec)) continue;
        if (old.sitting[i] == takeName) { mine.insert(f); continue; }
        bool redone = false;
        for (int l = 0; l < s.list.size() && !redone; l++) redone = s.redone(l) && fileNumber(f, linePrefix(s.list, l)) > 0;
        if (redone) { setAside(f); continue; }
        earlier.push_back({old.sitting[i], f}); theirs.insert(f);
    }
    r.earlier = (int)earlier.size() - (int)std::count_if(earlier.begin(), earlier.end(), [](auto &e) { return e.second.compare(0, strlen(kTakesFolder), kTakesFolder) == 0; });

    // this sitting's files are numbered after the earlier sittings' (a file name never comes back to another sitting's)
    std::vector<std::string> written;
    auto fail = [&](const std::string &what) { r.why = "Could not write " + what + "."; return r; };
    std::map<std::string, int> after;   // per prefix: the highest number an earlier sitting used
    for (const OneShot &o : cut.shots) {
        const std::string prefix = o.folder + "/" + o.group + " ";
        if (!after.count(prefix)) { int n = 0; for (const std::string &f : theirs) n = std::max(n, fileNumber(f, prefix)); after[prefix] = n; }
        // the shot's own number and what follows it ("01 (soft).wav")
        const std::string own = o.file.substr(o.group.size() + 1);
        size_t d = 0; int num = 0; while (d < own.size() && isdigit((unsigned char)own[d])) num = num * 10 + (own[d++] - '0');
        const std::string rest = own.substr(d);
        std::string rel;
        for (num += after[prefix];; num++) {   // and never onto a file that is not this sitting's
            char b[16]; snprintf(b, sizeof b, "%02d", num);
            rel = (fs::path(o.folder) / (o.group + " " + b + rest)).string();
            if (mine.count(rel) || !fs::exists(dir / rel, ec)) break;
        }
        const fs::path path = dir / rel;
        fs::create_directories(path.parent_path(), ec);
        if (!frost::wav::writeMono24(path.string(), renderOneShot(s.take().data(), o, s.rate, s.settings()), s.rate)) return fail(rel);
        written.push_back(rel);
    }
    {   // the whole take, as it was played (its quiet spells left out)
        std::string rel = (fs::path(kTakesFolder) / (takeName + ".wav")).string();
        for (int k = 2; !mine.count(rel) && fs::exists(dir / rel, ec); k++) rel = (fs::path(kTakesFolder) / (takeName + " (" + std::to_string(k) + ").wav")).string();
        fs::create_directories((dir / rel).parent_path(), ec);
        frost::wav::Writer w;
        const TakeStore &x = s.take();
        bool ok = w.open((dir / rel).string(), 1, s.rate);
        for (size_t i = 0; ok && i < x.size(); i += 1 << 16) ok = w.write(x.data() + i, std::min<size_t>(1 << 16, x.size() - i));
        if (!(ok && w.finish())) { w.cancel(); return fail(rel); }
        written.push_back(rel);
    }
    // files this sitting's last save wrote that this one did not: set aside, never deleted
    const std::set<std::string> now(written.begin(), written.end());
    for (const std::string &f : mine) if (!now.count(f)) setAside(f);

    std::vector<std::string> all;
    for (auto &e : earlier) all.push_back(e.second);
    all.insert(all.end(), written.begin(), written.end());
    const std::vector<int> per = takesPerLine(s.list, all);
    std::ofstream m((dir / kMarkerFile).string(), std::ios::trunc);
    m << "Frost Sampler\ninstrument: " << name << "\nlist: " << s.list.id << "\nsaved: " << stamp("%Y-%m-%d %H:%M") << "\nrate: " << (long)s.rate
      << "\nsounds: " << (int)all.size() << "\n\nwhat the folder holds, every sitting together:\n";
    for (int l = 0; l < s.list.size(); l++) m << "  " << s.list.lines[l].cue << " (" << s.list.lines[l].where << "): " << per[l] << " of " << s.list.lines[l].takes << "\n";
    m << "\nEvery file below was written by Frost Sampler, after the sitting that wrote it. A later save of that sitting moves the\n"
         "ones it no longer makes into a \"_replaced\" folder; another sitting never touches them (REDO LINE sets its line's aside).\nfiles:\n";
    for (auto &e : earlier) m << e.first << "\t" << e.second << "\n";
    for (const std::string &f : written) m << takeName << "\t" << f << "\n";
    if (!m.good()) return fail(kMarkerFile);
    r.ok = true; r.files = (int)cut.shots.size();
    return r;
}

// Every time an instrument is saved in this process: players in the same plugin bundle look here to load it again.
struct SavedNews { std::mutex m; uint64_t count = 0; std::string folder, list; };
inline SavedNews &savedNews() { static SavedNews n; return n; }

enum class Button { Back, Next, GoTo, Undo, PlusTake, RedoLine, Pause, Resume, StartOver, Save, KeepLeftover, LeaveLeftover };

// What the window draws, copied whole.
struct Snapshot {
    bool ready = false;            // a session exists (the plugin has been told its sample rate)
    std::string instrument, listId, listName;
    int line = 0, lines = 0;
    bool finished = false, paused = false, keeping = false, done = false;
    std::vector<int> counts;       // per line
    int loud = 3;                  // boothsheet::Loud of the next pluck (0 soft, 1 medium, 2 hard, 3 any)
    int plucksCounted = 0, plucksWanted = 0;
    double seconds = 0;            // of take kept
    std::string said[2];           // the newest words, then the ones before
    int saidKind[2] = {0, 0};      // 0 nothing, 1 counted, 2 not counted, 3 a button's words
    float levelDb = -120; uint32_t hits = 0; float lastPeakDb = -120;
    uint64_t dropped = 0;          // samples the worker was too slow to take (should stay 0)
    double sinceAudio = 1e9;       // seconds since the host last sent sound
    int saving = 0;                // 0 idle, 1 saving now, 2 saved, 3 could not save
    std::string saveWords;         // "Saved 306 sounds to ..." or why not
    bool unsaved = false;          // counted plucks that no save holds yet
    bool rateChanged = false;      // FL changed its sample rate with a take in memory: START OVER to go on
    int plucksHave = 0;            // takes earlier sittings left in the instrument's folder (they count)
    bool full = false;             // the take holds the most it can, or the disk is nearly full: it stopped
    int fullWhy = 0;               // 1 the most one take holds, 2 the disk
    double mostSeconds = 0;        // the most one take holds
    bool onDisk = false;           // the take is kept in a file as it is played (src/take_file.hpp)
    std::string leftover;          // a take FL lost (it closed while a Mic was recording), in words: KEEP IT / NOT NOW
    int leftovers = 0;             // how many such takes are waiting
    bool listening = false;        // recording, and nothing over the room just now (nothing is being kept)
    std::string note;              // the recorder's own words: what the folder holds, why it cannot save there, a full take
    uint32_t noteSerial = 0;       // goes up each time `note` is said again
};

// A new sitting's name, which is also its whole take's file name: the time, to the second, and never the same twice in
// one process (two Frost Sampler Mics, or START OVER twice in a second).
inline std::string newSitting() {
    static std::mutex m; static std::string last; static int again = 0;
    std::lock_guard<std::mutex> g(m);
    const std::string t = "Take " + stamp("%Y-%m-%d %H.%M.%S");
    if (t == last.substr(0, t.size())) return last = t + " (" + std::to_string(++again + 1) + ")";
    again = 0; return last = t;
}

class Recorder {
public:
    static constexpr uint32_t kRingFrames = 1u << 19;   // ~11 s at 48 kHz: the worker takes it every 10 ms

    Recorder(NoteList l, std::string instrumentName, SessionOptions o = {}) : list(std::move(l)), instrument(std::move(instrumentName)), options(o), ring(kRingFrames) {
        takeName = newSitting();
        if (!options.takeDir.empty()) { leftovers = findLeftovers(options.takeDir); sayLeftover(); }
        worker = std::thread([this] { loop(); });
    }
    ~Recorder() {
        { std::lock_guard<std::mutex> g(m); quit = true; }
        cv.notify_all(); worker.join();
        // plucks that no save holds (the save on the way out could not be made): the take's file stays for the next start
        if (session && unsaved) session->keepTakeFile();
    }

    // the plugin's sample rate (Initialize). A session with sound in it at another rate is kept as it is.
    void prepare(double sampleRate) {
        std::lock_guard<std::mutex> g(m);
        if (session && session->seconds() > 0 && session->rate != sampleRate) {
            // the take in memory is at the old rate: nothing new is kept, and the window says why, at once
            if (!rateChanged) say("FL changed its sample rate, so nothing new is kept. PLAY IT saves what you have, then START OVER goes on at the new rate.");
            rateChanged = true; newRate = sampleRate; publish(); return;
        }
        rateChanged = false;
        if (!session || session->rate != sampleRate) { newSession(sampleRate); refresh(); }
        tail.store(head.load(std::memory_order_acquire), std::memory_order_release);
        publish();
    }

    // ---- the audio thread: never locks, never allocates. l, r: the block's channels (r null for a mono input)
    void process(const float *l, const float *r, int n) {
        lastBlock.store(nowSeconds(), std::memory_order_relaxed);
        uint32_t w = head.load(std::memory_order_relaxed), rd = tail.load(std::memory_order_acquire);
        const uint32_t room = kRingFrames - (w - rd);
        const int take = (int)std::min<uint32_t>(room, (uint32_t)n);
        for (int i = 0; i < take; i++) ring[(w + i) & (kRingFrames - 1)] = r ? 0.5f * (l[i] + r[i]) : l[i];
        head.store(w + take, std::memory_order_release);
        if (take < n) dropped.fetch_add(n - take, std::memory_order_relaxed);
    }

    // ---- the window
    void press(Button b, int arg = 0) { { std::lock_guard<std::mutex> g(pressLock); pressed.push_back({b, arg}); } cv.notify_all(); }
    Snapshot snapshot() { std::lock_guard<std::mutex> g(snapLock); Snapshot s = snap; s.sinceAudio = sinceAudio(); return s; }
    // a new name for the instrument (its folder when saved)
    void rename(const std::string &name) { { std::lock_guard<std::mutex> g(m); instrument = name; label(); refresh(); publish(); } }
    // another list: the session starts over on it
    bool chooseList(const std::string &id) {
        NoteList l; if (!findList(id, l)) return false;
        std::lock_guard<std::mutex> g(m);
        list = l;
        takeName = newSitting();
        if (session) newSession(session->rate); unsaved = false; said[0] = said[1] = ""; saidKind[0] = saidKind[1] = 0; shownSeen = -1;
        fullSaid = false; refresh();
        publish();
        return true;
    }
    std::string instrumentName() { std::lock_guard<std::mutex> g(m); return instrument; }
    std::string listId() { std::lock_guard<std::mutex> g(m); return list.id; }
    std::string sitting() { std::lock_guard<std::mutex> g(m); return takeName; }   // this sitting's name (its take's file)
    double sinceAudio() const { const double t = lastBlock.load(std::memory_order_relaxed); return t > 0 ? nowSeconds() - t : 1e9; }

    // wait until the worker has taken everything sent so far and run every button pressed (tests; the plugin's teardown)
    bool settle(double timeoutSeconds = 5) {
        const double until = nowSeconds() + timeoutSeconds;
        for (;;) {
            bool idle;
            { std::lock_guard<std::mutex> g(m); std::lock_guard<std::mutex> p(pressLock);
              idle = pressed.empty() && tail.load(std::memory_order_acquire) == head.load(std::memory_order_acquire); }
            if (idle) return true;
            if (nowSeconds() > until) return false;
            cv.notify_all(); std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    // save now, on the caller's thread (the plugin being taken off the track with plucks no save holds; tests)
    SaveReport saveNow() { settle(); std::lock_guard<std::mutex> g(m); return save(); }
    // the session itself, for a test: `f` runs with the worker held off
    template <class F> void withSession(F f) { settle(); std::lock_guard<std::mutex> g(m); if (session) f(*session); }

    static double nowSeconds() { using namespace std::chrono; return duration<double>(steady_clock::now().time_since_epoch()).count(); }

private:
    struct Press { Button b; int arg; };

    void loop() {
        std::unique_lock<std::mutex> lk(m);
        std::vector<float> chunk;
        while (!quit) {
            cv.wait_for(lk, std::chrono::milliseconds(10));
            // the ring: everything the audio thread has written since last time
            uint32_t rd = tail.load(std::memory_order_relaxed); const uint32_t w = head.load(std::memory_order_acquire);
            chunk.clear();
            for (; rd != w; rd++) chunk.push_back(ring[rd & (kRingFrames - 1)]);
            tail.store(w, std::memory_order_release);
            if (session && !rateChanged && !chunk.empty()) session->feed(chunk.data(), chunk.size());
            // a room that got louder (a fan, an air conditioner) can hide a soft pluck completely: say so once, while it lasts
            if (session && !roomLoudSaid && session->roomRose() > 0) {
                roomLoudSaid = true;
                say("The room got about " + std::to_string((int)std::lround(session->roomRose())) + " dB louder (a fan? an air conditioner?). A soft pluck can be lost under it: play a little harder, or turn it off.");
            } else if (session && roomLoudSaid && session->roomRose() == 0) {
                roomLoudSaid = false;
                if (note.rfind("The room got about", 0) == 0) say("The room is quiet again.");
            }
            if (session && session->isFull() && !fullSaid) {
                fullSaid = true;
                if (session->fullReason() == Session::Full::Disk)
                    say("The disk is nearly full (under 2 GB free), so it stopped keeping sound. PLAY IT saves what you have; free some space, then START OVER goes on.");
                else say(hoursWords(session->mostSeconds()) + " are held, the most one take keeps, so it stopped. PLAY IT saves them, then START OVER goes on.");
            }
            // the buttons, in the order they were pressed
            std::vector<Press> todo;
            { std::lock_guard<std::mutex> p(pressLock); todo.swap(pressed); }
            for (const Press &p : todo) run(p);
            publish();
        }
    }
    void run(const Press &p) {
        if (!session) return;
        Session &s = *session;
        switch (p.b) {
            case Button::Back: s.back(); break;
            case Button::Next: s.next(); break;
            case Button::GoTo: s.goTo(p.arg); break;
            case Button::Undo: s.undoTake(); break;
            case Button::PlusTake: s.plusTake(); break;
            case Button::RedoLine: s.redoLine(); break;
            case Button::Pause: s.pause(); break;
            case Button::Resume: s.resume(); break;
            case Button::StartOver:
                if (rateChanged && newRate > 0 && newRate != s.rate) { takeName = newSitting(); newSession(newRate); }   // FL's new rate (2026-11-29: it went on at the old one)
                else { s.startOver(); takeName = newSitting(); label(); }
                rateChanged = false; unsaved = false;
                said[0] = said[1] = ""; saidKind[0] = saidKind[1] = 0; shownSeen = -1; savedCount = 0; saving = 0; saveWords.clear();
                fullSaid = false; refresh();   // what this sitting saved before now counts as an earlier sitting's
                break;
            case Button::KeepLeftover: {
                if (leftovers.empty()) break;
                std::string why; const std::string got = keepLeftover(leftovers.front(), instrumentsRoot() + "/" + kRecoveredTakes, &why);
                if (got.empty()) leftoverWords = "Could not keep it: " + why + ".";
                else {
                    leftovers.erase(leftovers.begin()); kept++; sayLeftover();
                    const std::string keptWords = "Kept: " + std::string(kLibraryGroup) + "/" + kRecoveredTakes + "/" + std::filesystem::path(got).filename().string() + ".";
                    leftoverWords = leftoverWords.empty() ? keptWords : keptWords + " Next: " + leftoverWords;
                }
                break;
            }
            case Button::LeaveLeftover: leftovers.clear(); leftoverWords.clear(); break;   // still on disk: offered again next time
            case Button::Save: {
                saving = 1; saveWords = "Saving..."; publish();
                const SaveReport r = save();
                saving = r.ok ? 2 : 3;
                char b[256];
                if (r.ok && r.earlier) snprintf(b, sizeof b, "Saved %d sounds to %s/%s, beside the %d from before.", r.files, kLibraryGroup, folderName(instrument).c_str(), r.earlier);
                else if (r.ok) snprintf(b, sizeof b, "Saved %d sounds to %s/%s.", r.files, kLibraryGroup, folderName(instrument).c_str());
                saveWords = r.ok ? std::string(b) : r.why;
                break;
            }
        }
    }
    // a new session at `rate` (the caller holds m), its take on disk where the plugin asked, named for a left-over
    void newSession(double rate) {
        session = std::make_unique<Session>(list, rate, CutSettings{}, options);
        if (!session->notOnDisk().empty()) say(session->notOnDisk());
        label();
    }
    void label() { if (session) session->labelTake(folderName(instrument), takeName); }
    // the left-over takes, in words (the caller holds m, or the constructor)
    void sayLeftover() {
        if (leftovers.empty()) { leftoverWords.clear(); return; }
        const Leftover &o = leftovers.front();
        char when[64]; std::time_t t = (std::time_t)o.began; std::tm tm{}; localtime_r(&t, &tm); std::strftime(when, sizeof when, "%b %d at %H:%M", &tm);
        const std::string howLong = hoursWords(o.seconds());   // "20 seconds", "12 minutes", "2 hours 5 min"
        leftoverWords = "FL closed while Frost Sampler Mic was recording" + std::string(o.instrument.empty() ? "" : " \"" + o.instrument + "\"") + " (" + when + ", " + howLong + " of sound). KEEP IT saves that sound to " + kLibraryGroup + "/" + kRecoveredTakes + ".";
        if (leftovers.size() > 1) leftoverWords += " (" + std::to_string(leftovers.size() - 1) + " more after it.)";
    }
    static std::string hoursWords(double s) {
        if (s < 59.5) { const int sec = std::max(1, (int)std::lround(s)); return std::to_string(sec) + " second" + (sec == 1 ? "" : "s"); }
        const int all = (int)std::lround(s / 60), h = all / 60, mn = all % 60;   // whole minutes first: 7199 s is 2 hours, never "1 hour 60 min"
        if (h == 0) return std::to_string(mn) + " minute" + (mn == 1 ? "" : "s");
        return std::to_string(h) + " hour" + (h == 1 ? "" : "s") + (mn ? " " + std::to_string(mn) + " min" : std::string());
    }
    SaveReport save() {
        if (!session) { SaveReport r; r.why = "Nothing is recorded yet."; return r; }
        const SaveReport r = saveInstrument(*session, instrumentsRoot(), instrument, takeName);
        if (r.ok) {
            unsaved = false; savedCount = session->plucksCounted();
            SavedNews &n = savedNews(); std::lock_guard<std::mutex> g(n.m); n.count++; n.folder = r.folder; n.list = list.id;
        }
        return r;
    }
    // What the instrument's folder already holds for this list (a caller holding m): it counts toward each line, and
    // the window says so, or says why this folder cannot take this list.
    void refresh() {
        if (!session) return;
        const Holds h = folderHolds(instrumentsRoot(), instrument, list, takeName);
        session->setHave(h.per);
        const std::string name = folderName(instrument);
        if (!h.why.empty()) say(h.why);
        else if (h.takes > 0) say("\"" + name + "\" already holds " + std::to_string(h.takes) + " of this list's plucks from before: they count, and this carries on from them.");
        else if (!note.empty()) say("");
    }
    void say(const std::string &w) { note = w; noteSerial++; }
    // the Snapshot the window reads (worker, or a caller holding m)
    void publish() {
        Snapshot s;
        s.instrument = instrument; s.listId = list.id; s.listName = list.instrument; s.lines = list.size();
        s.dropped = dropped.load(std::memory_order_relaxed); s.saving = saving; s.saveWords = saveWords; s.rateChanged = rateChanged;
        if (session) {
            const Session &q = *session;
            s.ready = true; s.line = q.line(); s.finished = q.finished(); s.paused = q.paused(); s.keeping = q.keeping(); s.done = q.done();
            s.counts.resize(list.size()); for (int l = 0; l < list.size(); l++) s.counts[l] = q.count(l);
            s.plucksHave = q.plucksHave(); s.full = q.isFull(); s.listening = q.listeningOnly();
            s.fullWhy = (int)q.fullReason(); s.mostSeconds = q.mostSeconds(); s.onDisk = q.onDisk();
            s.loud = (int)q.loudNow(); s.plucksCounted = q.plucksCounted(); s.plucksWanted = q.plucksWanted(); s.seconds = q.seconds();
            s.levelDb = q.hits.levelDb.load(std::memory_order_relaxed); s.hits = q.hits.hits.load(std::memory_order_relaxed);
            s.lastPeakDb = q.hits.lastPeakDb.load(std::memory_order_relaxed);
            // the words: the pluck on the window, and the one that was there before it
            if (const Take *t = q.lastLoud()) {
                const long at = (long)(t - q.takes().data());
                if (at != shownSeen || t->words != said[0]) {
                    if (at != shownSeen) { said[1] = said[0]; saidKind[1] = saidKind[0]; }
                    said[0] = t->words; saidKind[0] = t->counted ? 1 : t->why == Why::Undone ? 3 : 2; shownSeen = at;
                }
            }
            if (q.plucksCounted() != savedCount) unsaved = q.plucksCounted() > 0;
        }
        s.note = note; s.noteSerial = noteSerial;
        s.leftover = leftoverWords; s.leftovers = (int)leftovers.size();
        s.said[0] = said[0]; s.said[1] = said[1]; s.saidKind[0] = saidKind[0]; s.saidKind[1] = saidKind[1]; s.unsaved = unsaved;
        std::lock_guard<std::mutex> g(snapLock); snap = std::move(s);
    }

    NoteList list;
    std::string instrument, takeName;
    SessionOptions options;
    std::unique_ptr<Session> session;

    std::vector<float> ring;
    std::atomic<uint32_t> head{0}, tail{0};
    std::atomic<uint64_t> dropped{0};
    std::atomic<double> lastBlock{0};

    std::mutex m; std::condition_variable cv; std::thread worker; bool quit = false;   // m: the session and everything below
    std::mutex pressLock; std::vector<Press> pressed;
    std::mutex snapLock; Snapshot snap;
    std::string said[2]; int saidKind[2] = {0, 0}; long shownSeen = -1;
    int saving = 0; std::string saveWords; bool unsaved = false, rateChanged = false; int savedCount = 0;
    std::string note; uint32_t noteSerial = 0; bool fullSaid = false, roomLoudSaid = false;
    double newRate = 0;                         // the rate FL changed to while a take was held
    std::vector<Leftover> leftovers; std::string leftoverWords; int kept = 0;   // takes FL lost, found at the start
};

}  // namespace frostsampler
