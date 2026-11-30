// The recorder and the player without any Audio Unit: his Hagstrom's 17-minute take goes in through the audio thread's
// ring in FL-sized blocks, the worker feeds the session, the buttons are queued presses, the result is SAVED to a scratch
// sample library, the files are read back, and Frost Acoustic's engine loads the folder and plays keys from it.
// Nothing is played aloud (sound is proved by levels) and nothing is written outside the scratch folder.
//
//   clang++ -std=c++17 -O2 -arch arm64 tools/rectest.cpp -o tools/rectest && tools/rectest [take.wav]
//   [--control-gain | --control-key | --control-sittings]   each breaks one thing on purpose and must FAIL
//
//   --control-gain   the files are written without their group's gain: must FAIL
//   --control-key    a key is asked for the take a semitone away from the one it should play: must FAIL
//   --control-sittings  the second sitting saves as if it were the first (the save before 2026-11-25): must FAIL
#include "grade_hagstrom.hpp"
#include "hagstrom_list.hpp"
#include "../src/player.hpp"
#include <cstring>
#include <unistd.h>

namespace fs = std::filesystem;
static void say(bool c, const std::string &what) { if (c) printf("ok    %s\n", what.c_str()); hagstrom::check(c, what); }
static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

static std::vector<float> gTake; static double gRate = 0;
// play seconds a..b of the take into the recorder as the audio thread would: blocks of 208 (his FL's), the worker
// let catch up every 2 s of sound (a real audio thread is that slow by itself)
static void play(Recorder &r, double a, double b) {
    const size_t i0 = (size_t)(a * gRate), i1 = std::min(gTake.size(), (size_t)(b * gRate));
    size_t sent = 0;
    for (size_t i = i0; i < i1; i += 208) {
        const int n = (int)std::min<size_t>(208, i1 - i);
        r.process(gTake.data() + i, nullptr, n);
        if ((sent += n) >= (size_t)(2 * gRate)) { r.settle(); sent = 0; }
    }
    r.settle();
}
// a button, and the worker given time to run it before more sound comes (in the plugin that is 10 ms)
static void press(Recorder &r, Button b, int arg = 0) { r.settle(); r.press(b, arg); r.settle(); }
// how many files in `dir` start with `prefix`
static int named(const fs::path &dir, const std::string &prefix) { int n = 0; std::error_code ec; for (auto &e : fs::directory_iterator(dir, ec)) n += e.path().filename().string().compare(0, prefix.size(), prefix) == 0; return n; }
// every .wav under `dir` (not in a _replaced folder) and a fingerprint of its bytes
static std::map<std::string, uint64_t> fingerprints(const fs::path &dir) {
    std::map<std::string, uint64_t> out; std::error_code ec;
    for (auto &e : fs::recursive_directory_iterator(dir, ec)) {
        const std::string rel = fs::relative(e.path(), dir, ec).string();
        if (e.path().extension() != ".wav" || rel.rfind("_replaced", 0) == 0) continue;
        std::ifstream f(e.path(), std::ios::binary); uint64_t h = 1469598103934665603ull; char c;
        while (f.get(c)) { h ^= (unsigned char)c; h *= 1099511628211ull; }
        out[rel] = h;
    }
    return out;
}
static int wavs(const fs::path &dir) { int n = 0; std::error_code ec; for (auto &e : fs::recursive_directory_iterator(dir, ec)) n += e.path().extension() == ".wav"; return n; }
// render `seconds` of the engine and return its peak
static float peakOf(acoustic::Engine &e, double seconds) {
    std::vector<float> L((size_t)(seconds * 48000)); float pk = 0;
    for (size_t i = 0; i < L.size(); i += 256) { const int n = (int)std::min<size_t>(256, L.size() - i); e.process(L.data() + i, nullptr, n); for (int k = 0; k < n; k++) pk = std::max(pk, std::fabs(L[i + k])); }
    return pk;
}

int main(int argc, char **argv) {
    std::string take = hagstrom::takePath(); bool controlGain = false, controlKey = false, controlSittings = false;
    for (int i = 1; i < argc; i++) { if (!strcmp(argv[i], "--control-gain")) controlGain = true; else if (!strcmp(argv[i], "--control-key")) controlKey = true; else if (!strcmp(argv[i], "--control-sittings")) controlSittings = true; else take = argv[i]; }
    if (!frost::wav::readMono(take, gTake, gRate)) { printf("FAIL cannot read %s\n", take.c_str()); return 1; }
    printf("take: %.1f s at %.0f Hz\n", gTake.size() / gRate, gRate);

    // a scratch sample library: nothing here touches his real one
    const fs::path lib = fs::temp_directory_path() / ("frost-sampler-rectest-" + std::to_string(getpid()));
    std::error_code ec; fs::remove_all(lib, ec); fs::create_directories(lib / kLibraryGroup, ec);
    setenv("FROST_ACOUSTIC_SAMPLES", lib.c_str(), 1);
    const std::string root = instrumentsRoot();
    printf("scratch library: %s\n", lib.c_str());

    // ------------------------------------------------------------ 1) the whole take through the ring and the worker
    printf("\n-- the 17-minute take through the recorder's threads\n");
    SessionOptions keepClips; keepClips.keepClipped = true;   // that day's cut kept clipped body hits and marked them
    {
        Recorder rec(asPlayed(None), "Scratch Hagstrom", keepClips);
        rec.prepare(gRate);
        size_t sent = 0; size_t pressed = 0; const size_t nPress = sizeof(hagstrom::kKeptByHand) / sizeof(hagstrom::kKeptByHand[0]);
        for (size_t i = 0; i < gTake.size(); i += 208) {
            const int n = (int)std::min<size_t>(208, gTake.size() - i);
            rec.process(gTake.data() + i, nullptr, n);
            if ((sent += n) >= (size_t)(2 * gRate)) { rec.settle(); sent = 0; }
            if (pressed < nPress && (i + n) / gRate >= hagstrom::kKeptByHand[pressed].at + 1.6) { rec.settle(); rec.press(Button::PlusTake); rec.settle(); pressed++; }
        }
        rec.settle();
        const Snapshot before = rec.snapshot();
        std::vector<OneShot> shots; double rate = 0;
        rec.withSession([&](Session &s) { shots = s.cut().shots; rate = s.rate; });
        hagstrom::grade(shots, rate, hagstrom::referencePath(argv[0]));
        say(before.finished && before.plucksCounted == 191 && before.dropped == 0 && before.unsaved && before.saving == 0,
            "the recorder went down the whole list: " + std::to_string(before.plucksCounted) + " of " + std::to_string(before.plucksWanted) + " counted, " + std::to_string(before.dropped) + " samples dropped, not saved yet");

        // SAVE, as the window's button does
        rec.press(Button::Save);
        Snapshot snap; for (int i = 0; i < 3000; i++) { rec.settle(); snap = rec.snapshot(); if (snap.saving >= 2) break; usleep(10000); }
        const fs::path dir = fs::path(root) / "Scratch Hagstrom";
        const Marker mk = readMarker(dir.string());
        say(snap.saving == 2 && !snap.unsaved && has(snap.saveWords, "Saved 191 sounds to 6 My Recordings/Scratch Hagstrom.") && wavs(dir) == 192 && mk.found
            && mk.list == "hagstrom-as-played-2026-11-23" && mk.files.size() == 192,
            "SAVE: \"" + snap.saveWords + "\" (" + std::to_string(wavs(dir)) + " files with the whole take, all listed in " + kMarkerFile + ")");

        // The files themselves, read back, beside HIS OWN one-shots of 2026-11-23 (the files in My Acoustic Guitar, read
        // only): each of the 189 the same length within 10 ms and the same peak within 0.2 dB, and faded in and out.
        const fs::path his = fs::path(take).parent_path().parent_path();
        std::ifstream ref(hagstrom::referencePath(argv[0])); std::string line; int rows = 0, lenOk = 0, dbOk = 0, fadeOk = 0; double worstDb = 0, worstLen = 0;
        std::map<std::string, std::vector<const OneShot *>> byFolder; for (const OneShot &o : shots) byFolder[o.folder].push_back(&o);
        while (std::getline(ref, line)) {
            std::istringstream ss(line); std::string path, a, b, d;
            if (!std::getline(ss, path, '\t') || !std::getline(ss, a, '\t') || !std::getline(ss, b, '\t') || !std::getline(ss, d, '\t')) continue;
            const std::string folder = path.substr(0, path.rfind('/'));
            const OneShot *mine = nullptr; for (const OneShot *o : byFolder[folder]) if (std::fabs(o->start / rate - atof(a.c_str())) <= 0.01) mine = o;
            std::vector<float> x, y; double rx = 0, ry = 0;
            if (!mine || !frost::wav::readMono((dir / mine->folder / mine->file).string(), x, rx) || !frost::wav::readMono((his / path).string(), y, ry)) { printf("  not compared: %s\n", path.c_str()); continue; }
            rows++;
            float px = 0, py = 0; for (float v : x) px = std::max(px, std::fabs(v)); for (float v : y) py = std::max(py, std::fabs(v));
            const double dDb = std::fabs(20 * std::log10((px + 1e-12) / (py + 1e-12))), dLen = std::fabs(x.size() / rx - y.size() / ry);
            worstDb = std::max(worstDb, dDb); worstLen = std::max(worstLen, dLen);
            lenOk += dLen <= 0.01; dbOk += dDb <= 0.2;
            if (dDb > 0.2) printf("  level off %.2f dB: %s\n", dDb, path.c_str());
            fadeOk += std::fabs(x[0]) < 1e-6f && std::fabs(x.back()) < 0.02f * px + 1e-6f;
        }
        say(rows == 189 && lenOk == 189 && dbOk == 189 && fadeOk == 189,
            "the saved files beside his own 189 one-shots of 11-23: lengths within 10 ms " + std::to_string(lenOk) + " (worst " + std::to_string(worstLen * 1000).substr(0, 4) + " ms), peaks within 0.2 dB " + std::to_string(dbOk)
            + " (worst " + std::to_string(worstDb).substr(0, 5) + " dB), faded in and out " + std::to_string(fadeOk));

        // a second save after a pluck is taken back: the file it no longer makes is set aside, never deleted
        press(rec, Button::Undo); rec.press(Button::Save);
        for (int i = 0; i < 3000; i++) { rec.settle(); snap = rec.snapshot(); if (snap.saving >= 2 && has(snap.saveWords, "190")) break; usleep(10000); }
        int aside = 0; for (auto &e : fs::recursive_directory_iterator(dir, ec)) aside += e.path().extension() == ".wav" && has(e.path().string(), "_replaced");
        say(has(snap.saveWords, "Saved 190 sounds") && aside == 1 && wavs(dir) == 192, "a later save sets aside the one file it no longer makes (" + std::to_string(aside) + " in _replaced), and deletes nothing");

        // Frost Acoustic's engine on that folder: the Hagstrom's own keys
        auto inst = loadRecordedWith(root, "Scratch Hagstrom", asPlayed(None));
        acoustic::Engine eng; eng.prepare(48000); eng.setLibrary(inst->lib.get());
        eng.noteOn(40 + (controlKey ? 1 : 0), 30); const std::string soft = eng.last ? eng.last->name : ""; const int softShift = eng.lastShift; const float softPk = peakOf(eng, 0.5);
        eng.noteOn(40, 120); const std::string hard = eng.last ? eng.last->name : ""; const float hardPk = peakOf(eng, 0.5);
        eng.noteOn(42, 80); const std::string fSharp = eng.last ? eng.last->name : ""; const int fShift = eng.lastShift;
        say(inst->lib->why.empty() && inst->lib->notes.size() == 14 && has(soft, "E2 ") && has(soft, "(soft)") && softShift == 0 && has(hard, "E2 ") && has(hard, "(hard)") && softPk > 0.01f && hardPk > softPk
            && has(fSharp, "G2 ") && fShift == -1,
            "Frost Acoustic's engine plays the saved folder: 14 pitches; E2 soft \"" + soft + "\" peak " + std::to_string(softPk).substr(0, 5) + ", hard \"" + hard + "\" peak " + std::to_string(hardPk).substr(0, 5) + "; F#2 is G2 moved down a fret");
        eng.allOff();
        eng.noteOn(24, 100); const std::string mute = eng.last ? eng.last->name : "";
        eng.noteOn(96, 100); const std::string harm = eng.last ? eng.last->name : "";
        say(has(mute, "Palm mute E ") && has(harm, "Harmonic E3 ") && inst->body.nExtras == 7 && inst->body.nHarmonics == 7 && inst->keysWithSound == 60 + 7 + 7,
            "its extras sit on C1 up (\"" + mute + "\") and its harmonics on C7 up in pitch order (\"" + harm + "\"); " + std::to_string(inst->keysWithSound) + " keys make a sound");
    }

    // ------------------------------------------------------------ 2) a real list, a tie between two strings, safety
    printf("\n-- the guitar's own list: two strings that hold one note, the files' names, what a save refuses\n");
    {
        NoteList g; findList("guitar-34", g);
        Recorder rec(g, "  Scratch: New/Acoustic.  ");
        rec.prepare(gRate);
        play(rec, 0, 61);                                   // E2 x9 on line 1 (low E string, open)
        press(rec, Button::GoTo, 18); play(rec, 469, 486);   // E4 on the G string's 9th fret: his E4 plucks
        press(rec, Button::GoTo, 27); play(rec, 500, 512);   // E4 again on the open high E
        press(rec, Button::GoTo, 34); play(rec, 711, 719);   // palm mute E
        press(rec, Button::GoTo, 47); play(rec, 877, 890);   // the E4 harmonic
        const Snapshot s = rec.snapshot();
        const SaveReport rep = rec.saveNow();
        const fs::path dir = fs::path(root) / "Scratch New Acoustic";
        say(s.counts[0] == 9 && s.counts[18] >= 3 && s.counts[27] == 3 && s.counts[34] == 3 && s.counts[47] == 3 && rep.ok && rep.folder == dir.string()
            && named(dir / "1 Notes" / "E2", "E2 low E string open ") == 9 && named(dir / "1 Notes" / "E4", "E4 G string fret 9 ") == s.counts[18] && named(dir / "1 Notes" / "E4", "E4 high E string open ") == 3
            && fs::exists(dir / "2 Palm mutes" / "Palm mute E 01.wav") && named(dir / "6 Harmonics", "Harmonic E4 ") == 3,
            "five lines of the guitar's list recorded and saved under a cleaned name (\"" + fs::path(rep.folder).filename().string() + "\", " + std::to_string(rep.files) + " sounds: "
            + std::to_string(s.counts[0]) + " E2, " + std::to_string(s.counts[18]) + " + " + std::to_string(s.counts[27]) + " E4, " + std::to_string(s.counts[34]) + " palm mutes, " + std::to_string(s.counts[47]) + " harmonics), in Frost Acoustic's folders");
        auto inst = loadRecorded(root, "Scratch New Acoustic");   // the list is read from the folder's own text file
        acoustic::Engine eng; eng.prepare(48000); eng.setLibrary(inst->lib.get());
        bool onlyOpen = true; int e4Takes = 0;
        for (int i = 0; i < 12; i++) { eng.noteOn(64, 30 + 8 * i); if (eng.last) { e4Takes++; onlyOpen = onlyOpen && has(eng.last->name, "E4 high E string open "); } }
        eng.noteOn(24, 90); const std::string mute = eng.last ? eng.last->name : "";
        eng.noteOn(98, 90); const std::string harm = eng.last ? eng.last->name : "";   // harmonics in pitch order: E3, B3, E4 ...
        say(inst->lib->why.empty() && inst->list.id == "guitar-34" && onlyOpen && e4Takes == 12 && (int)inst->otherString.size() == s.counts[18] && has(mute, "Palm mute E ") && has(harm, "Harmonic E4 "),
            "a tie goes to the lower fret: the E4 key plays only the open high E's takes (" + std::to_string(inst->otherString.size()) + " G-string takes set aside for the model); the list comes from " + kMarkerFile);

        // what a save refuses
        fs::create_directories(fs::path(root) / "His Own Folder" / "sub", ec); { std::ofstream f((fs::path(root) / "His Own Folder" / "his.txt").string()); f << "his"; }
        rec.rename("His Own Folder"); const SaveReport own = rec.saveNow();
        rec.rename(" ./ "); const SaveReport blank = rec.saveNow();
        Recorder empty(g, "Scratch Empty"); empty.prepare(gRate); const SaveReport none = empty.saveNow();
        say(!own.ok && has(own.why, "did not make") && !fs::exists(fs::path(root) / "His Own Folder" / kMarkerFile) && !blank.ok && has(blank.why, "name") && !none.ok && has(none.why, "Nothing is counted")
            && !fs::exists(fs::path(root) / "Scratch Empty"),
            "a save refuses a folder Frost Sampler did not make (\"" + own.why + "\"), a blank name, and a session with nothing counted");

        // the sample rate changes with a take in memory: it is kept, and nothing new is taken until START OVER
        rec.prepare(44100); play(rec, 61, 70);
        const Snapshot changed = rec.snapshot();
        press(rec, Button::StartOver); rec.prepare(44100);
        const Snapshot fresh = rec.snapshot();
        say(changed.rateChanged && changed.plucksCounted == s.plucksCounted && !fresh.rateChanged && fresh.plucksCounted == 0 && fresh.seconds == 0,
            "FL changing its sample rate keeps the take as it is and takes nothing new until START OVER");
        say(has(changed.note, "FL changed its sample rate, so nothing new is kept"), "and the window says so: \"" + changed.note + "\"");
    }
    {   // a fan comes on: the window says the room got louder, and that a soft pluck can be lost; fan off, it says quiet again
        NoteList g; findList("guitar-34", g);
        Recorder rec(g, "Scratch Fan"); rec.prepare(gRate);
        uint32_t sd = 7; std::vector<float> blk(208);
        auto noise = [&](double seconds, float gain) {
            size_t sent = 0;
            for (size_t i = 0; i < (size_t)(seconds * gRate); i += 208) {
                for (float &v : blk) { sd = sd * 1664525u + 1013904223u; v = 0.00129f * gain * ((sd >> 8) / 8388608.0f - 1.0f); }
                rec.process(blk.data(), nullptr, 208);
                if ((sent += 208) >= (size_t)(2 * gRate)) { rec.settle(); sent = 0; }
            }
            rec.settle();
        };
        noise(20, 1); const std::string before = rec.snapshot().note;
        noise(60, 5.62f); const std::string loud = rec.snapshot().note;
        noise(40, 1); const std::string after = rec.snapshot().note;
        say(!has(before, "room got") && has(loud, "The room got about") && has(loud, "A soft pluck can be lost") && has(after, "The room is quiet again"),
            "a fan 15 dB over the room: the window says \"" + loud + "\", and once it stops \"" + after + "\"");
    }

    // ------------------------------------------------------------ 2b) one instrument, several sittings
    printf("\n-- one instrument over three sittings (a 300-pluck list is not played in one go)\n");
    {
        NoteList g; findList("guitar-34", g);
        const fs::path dir = fs::path(root) / "Scratch Sittings";
        int e4First = 0;
        {   // sitting 1: nine E2 and some E4 on the G string, saved
            Recorder one(g, "Scratch Sittings"); one.prepare(gRate);
            play(one, 0, 61); press(one, Button::GoTo, 18); play(one, 469, 486);
            e4First = one.snapshot().counts[18];
            const SaveReport r = one.saveNow();
            say(r.ok && r.files == 9 + e4First, "sitting 1 saves " + std::to_string(r.files) + " sounds (9 E2, " + std::to_string(e4First) + " E4)");
        }
        const std::map<std::string, uint64_t> first = fingerprints(dir);
        usleep(1100000);   // a sitting is named to the second
        {   // sitting 2, the same name: it starts from what the folder holds and numbers its own after it
            Recorder two(g, "Scratch Sittings"); two.prepare(gRate);
            const Snapshot at = two.snapshot();
            const bool carried = at.plucksHave == 9 + e4First && at.counts[0] == 9 && at.counts[18] == e4First && at.line == 1 && has(at.note, "already holds");
            press(two, Button::GoTo, 18); play(two, 469, 486);        // the same E4 again: they count after the first sitting's
            press(two, Button::GoTo, 0); play(two, 0, 20);            // E2 is full from before: refused
            const Snapshot mid = two.snapshot();
            std::string fullWords; two.withSession([&](Session &s) { for (const Take &t : s.takes()) if (t.line == 0 && t.why == Why::LineFull) { fullWords = t.words; break; } });
            SaveReport r;
            if (controlSittings) {   // the control: saved under the first sitting's name, as one sitting
                const Marker mk = readMarker(dir.string()); const std::string firstSitting = mk.sitting.empty() ? "" : mk.sitting[0];
                two.withSession([&](Session &s) { r = saveInstrument(s, root, "Scratch Sittings", firstSitting); });
            } else r = two.saveNow();
            const std::map<std::string, uint64_t> after = fingerprints(dir);
            int kept = 0; for (auto &f : first) kept += after.count(f.first) && after.at(f.first) == f.second;
            int aside = 0; for (auto &e : fs::recursive_directory_iterator(dir, ec)) aside += e.path().extension() == ".wav" && has(e.path().string(), "_replaced");
            const int e4Now = mid.counts[18] - e4First;
            const Marker mk = readMarker(dir.string());
            say(carried && r.ok && kept == (int)first.size() && aside == 0 && (int)after.size() == (int)first.size() + e4Now + 1 && mk.files.size() == after.size()
                && named(dir / "1 Notes" / "E4", "E4 G string fret 9 ") == mid.counts[18] && has(fullWords, "has its 9"),
                "sitting 2 starts carrying " + std::to_string(at.plucksHave) + " plucks (\"" + at.note + "\"), adds " + std::to_string(e4Now) + " E4 numbered after them, refuses the full E2 (\"" + fullWords + "\"); every one of sitting 1's "
                + std::to_string(first.size()) + " files is still there, byte for byte (" + std::to_string(kept) + "), nothing set aside (" + std::to_string(aside) + ")");
        }
        if (!controlSittings) {
            usleep(1100000);
            // sitting 3: REDO LINE on the E4 line sets the earlier sittings' E4 takes aside (moved, not deleted)
            Recorder three(g, "Scratch Sittings"); three.prepare(gRate);
            const int before = wavs(dir);
            const int e4Before = three.snapshot().counts[18];
            press(three, Button::GoTo, 18); press(three, Button::RedoLine); play(three, 469, 486);
            const int e4New = three.snapshot().counts[18];
            const SaveReport r = three.saveNow();
            int aside = 0; for (auto &e : fs::recursive_directory_iterator(dir, ec)) aside += e.path().extension() == ".wav" && has(e.path().string(), "_replaced");
            say(r.ok && aside == e4Before && wavs(dir) == before + e4New + 1 && named(dir / "1 Notes" / "E4", "E4 G string fret 9 ") == e4New + aside - aside,
                "sitting 3's REDO LINE on E4 sets the " + std::to_string(e4Before) + " earlier E4 aside (" + std::to_string(aside) + " in _replaced) and keeps its own " + std::to_string(e4New) + "; nothing deleted (" + std::to_string(wavs(dir)) + " files)");
            // and another list into the same folder is refused
            NoteList banjo; findList("banjo-21", banjo);
            Recorder four(banjo, "Scratch Sittings"); four.prepare(gRate); play(four, 0, 30);
            const Snapshot b = four.snapshot(); const SaveReport no = four.saveNow();
            say(!no.ok && has(no.why, "another list") && has(b.note, "another list"), "a banjo sitting under the guitar's name is refused before and at the save (\"" + no.why + "\")");
        }
    }

    // ------------------------------------------------------------ 3) the controls
    if (controlGain) {
        // the same save with the gain left out: the levels check must fail
        NoteList g; findList("guitar-34", g);
        Recorder rec(g, "Scratch Control"); rec.prepare(gRate); play(rec, 0, 61);
        std::vector<OneShot> shots; rec.withSession([&](Session &s) { shots = s.cut().shots; for (OneShot &o : shots) o.gain = 1;
            float loudest = 0; for (const OneShot &o : shots) { const auto x = renderOneShot(s.take().data(), o, s.rate, s.settings()); for (float v : x) loudest = std::max(loudest, std::fabs(v)); }
            say(std::fabs(20 * std::log10(loudest) + 1) <= 0.2, "[control] a group's loudest sound is at -1 dBFS (written without its gain it is " + std::to_string(20 * std::log10(loudest)).substr(0, 6) + " dB)"); });
    } else {
        NoteList g; findList("guitar-34", g);
        Recorder rec(g, "Scratch Level"); rec.prepare(gRate); play(rec, 0, 61);
        rec.withSession([&](Session &s) { float loudest = 0; for (const OneShot &o : s.cut().shots) { const auto x = renderOneShot(s.take().data(), o, s.rate, s.settings()); for (float v : x) loudest = std::max(loudest, std::fabs(v)); }
            say(std::fabs(20 * std::log10(loudest) + 1) <= 0.2, "a group's loudest sound is written at -1 dBFS (" + std::to_string(20 * std::log10(loudest)).substr(0, 6) + " dB)"); });
    }

    fs::remove_all(lib, ec);   // the scratch library only
    printf("\n%s%d ok, %d failed\n", controlGain || controlKey || controlSittings ? "[control] " : "", hagstrom::ok, hagstrom::bad);
    return hagstrom::bad ? 1 : 0;
}
