// THE TAKE ON DISK (src/take_file.hpp, 2026-11-29): his Hagstrom's 17-minute take played in as if live with the take
// kept in a file instead of memory, then killed mid-take, two Mics at once, a take over an hour, a nearly full disk.
// Nothing is played aloud (sound is proved by its samples and levels) and nothing is written outside scratch folders.
//
//   clang++ -std=c++17 -O2 -arch arm64 tools/disktest.cpp -o tools/disktest && tools/disktest [--long] [--small-disk]
//   --long          also feeds 70 minutes of sound (the 60-minute cap is gone): about 3 minutes more
//   --small-disk    also a 1 GB disk image (made and thrown away with hdiutil): the take must stop, in words, not crash
//   --control-disk  one sample is changed as it goes into the file: "on disk = in memory" must FAIL
//   --control-locks left-overs are looked for without the locks: "a living Mic's take is never a left-over" must FAIL
//   --control-memory nothing is let go: "memory stays small" must FAIL
#include "grade_hagstrom.hpp"
#include "hagstrom_list.hpp"
#include "../src/recorder.hpp"
#include <csignal>
#include <cstring>
#include <mach/mach.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;
static void say(bool c, const std::string &what) { if (c) printf("ok    %s\n", what.c_str()); hagstrom::check(c, what); }
static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }
static std::vector<float> gTake; static double gRate = 0;
static std::string num(double v, int d = 1) { char b[64]; snprintf(b, sizeof b, "%.*f", d, v); return b; }
// the process's own memory, as Activity Monitor counts it
static double footprintMB() {
    task_vm_info_data_t v{}; mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&v, &n) == KERN_SUCCESS ? v.phys_footprint / 1048576.0 : -1;
}
static int takeFiles(const fs::path &dir) { int n = 0; std::error_code ec; for (auto &e : fs::directory_iterator(dir, ec)) n += e.path().extension() == kTakeSuffix; return n; }
// the samples a take file holds, read straight from disk (not through any map)
static std::vector<float> fileSamples(const std::string &path) {   // the samples its head says are written (a left-over's own count)
    std::vector<float> v; Leftover o; if (!readTakeHead(path, o)) return v;
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return v; fseek(f, (long)kTakeHead, SEEK_SET);
    v.resize(o.frames); v.resize(fread(v.data(), sizeof(float), v.size(), f));
    fclose(f); return v;
}
// the whole take, as sessiontest plays it: blocks of 256, +1 TAKE 1.6 s after each pluck that needs it, then the end
static void playWhole(Session &s) {
    std::vector<bool> pressed(sizeof(hagstrom::kKeptByHand) / sizeof(hagstrom::kKeptByHand[0]), false);
    for (size_t i = 0; i < gTake.size(); i += 256) {
        s.feed(gTake.data() + i, std::min<size_t>(256, gTake.size() - i));
        for (size_t k = 0; k < pressed.size(); k++) if (!pressed[k] && (i + 256) / gRate >= hagstrom::kKeptByHand[k].at + 1.6) { pressed[k] = true; s.plusTake(); }
    }
    s.pause();
}

int main(int argc, char **argv) {
    bool controlDisk = false, controlLocks = false, controlMemory = false, longRun = false, smallDisk = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--control-disk")) controlDisk = true; else if (!strcmp(argv[i], "--control-locks")) controlLocks = true;
        else if (!strcmp(argv[i], "--control-memory")) controlMemory = true; else if (!strcmp(argv[i], "--long")) longRun = true;
        else if (!strcmp(argv[i], "--small-disk")) smallDisk = true;
    }
    if (controlMemory) setenv("FROST_SAMPLER_TAKE_HOLD_ALL", "1", 1);
    if (!frost::wav::readMono(hagstrom::takePath(), gTake, gRate)) { printf("FAIL cannot read the take\n"); return 1; }
    printf("take: %.1f s at %.0f Hz\n", gTake.size() / gRate, gRate);
    const fs::path lib = fs::temp_directory_path() / ("frost-sampler-disktest-" + std::to_string(getpid()));
    std::error_code ec; fs::remove_all(lib, ec); fs::create_directories(lib / kLibraryGroup, ec);
    setenv("FROST_ACOUSTIC_SAMPLES", lib.c_str(), 1);
    const std::string takes = instrumentsRoot() + "/" + kTakesInProgress, recovered = instrumentsRoot() + "/" + kRecoveredTakes;
    printf("scratch library: %s\n", lib.c_str());
    SessionOptions keepClips; keepClips.keepClipped = true;
    SessionOptions onDisk = keepClips; onDisk.takeDir = takes;

    // ------------------------------------------------------------ 1) on disk = in memory
    printf("\n-- the 17-minute take as if live, kept ON DISK, against the same in memory%s\n", controlDisk ? " [control: one sample changed going in]" : "");
    {
        const double fp0 = footprintMB();
        Session d(asPlayed(None), gRate, CutSettings{}, onDisk);
        if (controlDisk) d.corruptTakeForControl();
        say(d.onDisk() && fs::exists(d.takeFile()) && d.notOnDisk().empty(), "the session keeps its take in a file: " + fs::path(d.takeFile()).filename().string());
        say(d.mostSeconds() >= 8 * 3600, "on disk a take holds " + num(d.mostSeconds() / 3600, 2) + " hours (the most one 24-bit WAV holds at 48 kHz), not 60 minutes");
        size_t heldMost = 0; double fpMost = 0;
        {
            std::vector<bool> pressed(sizeof(hagstrom::kKeptByHand) / sizeof(hagstrom::kKeptByHand[0]), false);
            for (size_t i = 0; i < gTake.size(); i += 256) {
                d.feed(gTake.data() + i, std::min<size_t>(256, gTake.size() - i));
                for (size_t k = 0; k < pressed.size(); k++) if (!pressed[k] && (i + 256) / gRate >= hagstrom::kKeptByHand[k].at + 1.6) { pressed[k] = true; d.plusTake(); }
                if (i % (256 * 1875) == 0) { heldMost = std::max(heldMost, d.takeHeldBytes()); fpMost = std::max(fpMost, footprintMB() - fp0); }
            }
            d.pause();
        }
        const double keptS = d.seconds();
        Session m(asPlayed(None), gRate, CutSettings{}, keepClips);
        playWhole(m);
        const TakeStore &a = d.take(), &b = m.take();
        bool sameTake = a.size() == b.size() && memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
        const std::vector<float> onFile = fileSamples(d.takeFile());
        const bool sameFile = onFile.size() == b.size() && memcmp(onFile.data(), b.data(), b.size() * sizeof(float)) == 0;
        say(sameTake && sameFile, "the take on disk is the take in memory, sample for sample, read through the map AND straight off the file (" + num(keptS, 1) + " s, " + num(onFile.size() * 4 / 1048576.0, 1) + " MB)");
        const CutResult rd = d.cut(), rm = m.cut();
        bool sameCut = rd.shots.size() == rm.shots.size() && rd.floorDb == rm.floorDb;
        for (size_t i = 0; sameCut && i < rd.shots.size(); i++) sameCut = rd.shots[i].start == rm.shots[i].start && rd.shots[i].end == rm.shots[i].end && rd.shots[i].file == rm.shots[i].file && rd.shots[i].peak == rm.shots[i].peak;
        bool sameSound = sameCut;
        for (size_t i = 0; sameSound && i < rd.shots.size(); i++) sameSound = renderOneShot(a.data(), rd.shots[i], gRate, d.settings()) == renderOneShot(b.data(), rm.shots[i], gRate, m.settings());
        int counted = 0; for (const Take &t : d.takes()) counted += t.counted;
        say(sameCut && sameSound && counted == 191, "the same " + std::to_string(rd.shots.size()) + " one-shots from disk as from memory: where each starts and ends, its name, its level and every sample of its sound (191 counted)");
        printf("grading the on-disk cut against the reference:\n");
        hagstrom::grade(rd.shots, gRate, hagstrom::referencePath(argv[0]));
        // the window of what is held: the file's pages in memory, and the process's own memory, while 17 minutes went in
        const double inMemoryMB = b.size() * 4 / 1048576.0;
        say(heldMost < (size_t)(24 * 1048576) && fpMost < 24, "memory stays small: at most " + num(heldMost / 1048576.0) + " MB of the take's file held, and the process grew at most " + num(fpMost) +
            " MB, while the take grew to " + num(inMemoryMB) + " MB (in memory it would hold all of it)");
    }

    // ------------------------------------------------------------ 2) no 60-minute cap
    if (longRun) {
        printf("\n-- 70 minutes of sound, on disk\n");
        Session d(fromSheet(boothsheet::kSheet), gRate, CutSettings{}, onDisk);   // Booth Sheet's lines: most of the take is the wrong notes, so it keeps going
        size_t heldMost = 0;
        for (int loop = 0; loop < 5 && d.seconds() < 70 * 60; loop++)
            for (size_t i = 0; i < gTake.size() && d.seconds() < 70 * 60; i += 4096) { d.feed(gTake.data() + i, std::min<size_t>(4096, gTake.size() - i)); if (i % (4096 * 400) == 0) heldMost = std::max(heldMost, d.takeHeldBytes()); }
        const size_t fileFrames = fileSamples(d.takeFile()).size();
        say(d.seconds() >= 60 * 60 && !d.isFull() && d.keeping(), "past 60 minutes it is still recording: " + num(d.seconds() / 60, 1) + " minutes kept, not FULL");
        say(fileFrames == d.take().size() && heldMost < (size_t)(24 * 1048576), "the file holds all " + num(fileFrames / gRate / 60, 1) + " minutes and at most " + num(heldMost / 1048576.0) + " MB of it was in memory");
    } else printf("\n-- 70 minutes of sound: not run (--long)\n");

    // ------------------------------------------------------------ 3) killed mid-take
    printf("\n-- FL killed mid-take\n");
    {
        fs::remove_all(takes, ec);
        // (a) killed at a known moment: 120 s of the take in, then SIGKILL (no destructor, no save, nothing tidied)
        pid_t child = fork();
        if (child == 0) {
            Session s(asPlayed(None), gRate, CutSettings{}, onDisk);
            s.labelTake("Killed Hagstrom", "Take 2026-11-29 01.02.03");
            for (size_t i = 0; i < (size_t)(120 * gRate); i += 208) s.feed(gTake.data() + i, std::min<size_t>(208, (size_t)(120 * gRate) - i));
            kill(getpid(), SIGKILL);
        }
        int st = 0; waitpid(child, &st, 0);
        Session same(asPlayed(None), gRate, CutSettings{}, keepClips);
        for (size_t i = 0; i < (size_t)(120 * gRate); i += 208) same.feed(gTake.data() + i, std::min<size_t>(208, (size_t)(120 * gRate) - i));
        std::vector<Leftover> left = findLeftovers(takes, controlLocks);
        const bool killed = WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL;
        const bool found = left.size() == 1 && left[0].instrument == "Killed Hagstrom" && left[0].sitting == "Take 2026-11-29 01.02.03" && left[0].rate == gRate;
        const std::vector<float> got = found ? fileSamples(left[0].path) : std::vector<float>();
        const bool all = got.size() == same.take().size() && memcmp(got.data(), same.take().data(), got.size() * 4) == 0;
        say(killed && found && all, "killed 120 s in: the next start finds its take (\"" + (found ? left[0].instrument : std::string("?")) + "\", " + num(found ? left[0].seconds() : 0, 2) +
            " s), and it is every sample the session had kept, " + std::to_string(got.size()) + " of " + std::to_string(same.take().size()));
        // KEEP IT: a WAV in 0 Recovered takes that reads back as the take, and only then the take file goes
        std::string why; const std::string wav = found ? keepLeftover(left[0], recovered, &why) : "";
        std::vector<float> back; double r = 0; bool readBack = !wav.empty() && frost::wav::readMono(wav, back, r) && back.size() == got.size() && r == gRate;
        double worst = 0; for (size_t i = 0; readBack && i < back.size(); i++) worst = std::max(worst, (double)std::fabs(back[i] - std::max(-1.0f, std::min(1.0f, got[i]))));
        say(readBack && worst < 1.5 / 8388607 && takeFiles(takes) == 0 && findLeftovers(takes).empty(),
            "KEEP IT wrote " + fs::path(wav).filename().string() + " in " + kRecoveredTakes + ": every frame, each within a 24-bit step (worst " + num(worst * 8388607, 2) + " steps), and the take file is gone" + (why.empty() ? "" : " [" + why + "]"));
        // (b) killed from outside at moments nobody chose, while it is writing as fast as it can: five kills, 0.4 s to 2.5 s in.
        // The file must be the take's start to the sample, with nothing after it that was never written (a kill between
        // the file growing and the sound going in left zeros there once: the head's count is why it cannot now).
        std::string kills; bool allPrefix = true; Session ref(asPlayed(None), gRate, CutSettings{}, keepClips); size_t fedRef = 0;
        for (int delayMs : {400, 900, 1400, 1950, 2500}) {
            fs::remove_all(takes, ec);
            int ready[2]; pipe(ready);
            child = fork();
            if (child == 0) {
                Session s(asPlayed(None), gRate, CutSettings{}, onDisk);
                write(ready[1], "x", 1);
                for (;;) for (size_t i = 0; i < gTake.size(); i += 208) s.feed(gTake.data() + i, std::min<size_t>(208, gTake.size() - i));
            }
            char c; read(ready[0], &c, 1); usleep(delayMs * 1000); kill(child, SIGKILL); waitpid(child, &st, 0); close(ready[0]); close(ready[1]);
            left = findLeftovers(takes, controlLocks);
            const std::vector<float> part = left.size() == 1 ? fileSamples(left[0].path) : std::vector<float>();
            for (; fedRef < gTake.size() && ref.take().size() < part.size() + 96000; fedRef += 208) ref.feed(gTake.data() + fedRef, std::min<size_t>(208, gTake.size() - fedRef));
            size_t firstApart = part.size();
            for (size_t i = 0; i < part.size() && i < ref.take().size(); i++) if (part[i] != ref.take().data()[i]) { firstApart = i; break; }
            const bool prefix = left.size() == 1 && part.size() > 0 && part.size() <= ref.take().size() && firstApart == part.size();
            allPrefix = allPrefix && prefix;
            kills += (kills.empty() ? "" : ", ") + num(part.size() / gRate, 1) + " s" + (prefix ? "" : " (apart at sample " + std::to_string(firstApart) + " of " + std::to_string(part.size()) + ")");
            for (const Leftover &o : left) keepLeftover(o, recovered);
        }
        say(allPrefix, "killed from outside five times while writing flat out: each take file found is exactly the take's start, to the sample (" + kills + ")");
    }

    // ------------------------------------------------------------ 4) two Mics, and a living one is never a left-over
    printf("\n-- two Mics at once%s\n", controlLocks ? " [control: left-overs looked for without the locks]" : "");
    {
        fs::remove_all(takes, ec);
        auto one = std::make_unique<Session>(asPlayed(None), gRate, CutSettings{}, onDisk), two = std::make_unique<Session>(asPlayed(None), gRate, CutSettings{}, onDisk);
        one->feed(gTake.data(), 48000 * 10); two->feed(gTake.data() + 48000 * 200, 48000 * 10);
        const std::vector<float> f1 = fileSamples(one->takeFile()), f2 = fileSamples(two->takeFile());
        say(one->takeFile() != two->takeFile() && f1.size() == one->take().size() && f2.size() == two->take().size() &&
            !memcmp(f1.data(), one->take().data(), f1.size() * 4) && !memcmp(f2.data(), two->take().data(), f2.size() * 4), "two Mics keep two files, each holding only its own sound");
        // a third Mic in ANOTHER process, alive and holding its file
        int ready[2], quit[2]; pipe(ready); pipe(quit);
        pid_t other = fork();
        if (other == 0) { Session s(asPlayed(None), gRate, CutSettings{}, onDisk); s.feed(gTake.data(), 48000 * 5); write(ready[1], "x", 1); char c; read(quit[0], &c, 1); _exit(0); }
        char c; read(ready[0], &c, 1);
        const size_t whileAlive = findLeftovers(takes, controlLocks).size();
        say(takeFiles(takes) == 3 && whileAlive == 0, "with three Mics recording (two here, one in another FL) no take is a left-over: " + std::to_string(whileAlive) + " offered");
        kill(other, SIGKILL); int st; waitpid(other, &st, 0);
        const std::vector<Leftover> after = findLeftovers(takes, controlLocks);
        say(after.size() == 1 && after[0].frames == 48000 * 5, "the other FL killed: its take (and only its) is a left-over now (" + std::to_string(after.size()) + ")");
        for (const Leftover &o : findLeftovers(takes)) keepLeftover(o, recovered);
        // a clean close takes its own file away; one told to keep it (plucks no save holds) leaves it for the next start
        const std::string p1 = one->takeFile(), p2 = two->takeFile();
        two->keepTakeFile();
        one.reset(); two.reset();
        const std::vector<Leftover> kept = findLeftovers(takes);
        say(!fs::exists(p1) && fs::exists(p2) && kept.size() == 1 && kept[0].path == p2, "closed cleanly, a Mic takes its file away; closed with plucks no save holds, its take waits for the next start");
        for (const Leftover &o : kept) keepLeftover(o, recovered);
        // START OVER empties the file, and the sound after it is the file's only sound
        Session s(asPlayed(None), gRate, CutSettings{}, onDisk);
        s.feed(gTake.data(), 48000 * 20); s.startOver(); s.feed(gTake.data() + 48000 * 300, 48000 * 3);
        const std::vector<float> f = fileSamples(s.takeFile());
        say(f.size() == s.take().size() && !memcmp(f.data(), s.take().data(), f.size() * 4), "START OVER: the file holds only what came after it (" + num(f.size() / gRate, 2) + " s)");
    }

    // ------------------------------------------------------------ 5) the recorder: the window's words, KEEP IT, the rate
    printf("\n-- the recorder: a left-over on the window, KEEP IT, and FL changing its rate\n");
    {
        fs::remove_all(takes, ec);
        // two Mics killed, made before any recorder thread runs here (a fork beside a running thread is not safe)
        pid_t child = fork();
        if (child == 0) {
            Recorder r(asPlayed(None), "My Hagstrom", onDisk); r.prepare(gRate);
            for (size_t i = 0; i < (size_t)(90 * gRate); i += 208) { r.process(gTake.data() + i, nullptr, 208); if (i % (208 * 400) == 0) r.settle(); }
            r.settle(); kill(getpid(), SIGKILL);
        }
        int st; waitpid(child, &st, 0);
        sleep(1);   // a second later, so it is the newer of the two
        child = fork();
        if (child == 0) { Session x(asPlayed(None), gRate, CutSettings{}, onDisk); x.labelTake("Second", "T"); x.feed(gTake.data(), 48000 * 4); kill(getpid(), SIGKILL); }
        waitpid(child, &st, 0);
        {
            Recorder r(asPlayed(None), "New Instrument", onDisk); r.prepare(gRate); r.settle();
            Snapshot s = r.snapshot();
            say(s.leftovers == 2 && has(s.leftover, "FL closed while Frost Sampler Mic was recording \"My Hagstrom\"") && has(s.leftover, "KEEP IT saves that sound to 6 My Recordings/0 Recovered takes") && has(s.leftover, "(1 more after it.)") && s.onDisk,
                "a new Mic says it at once, oldest first: \"" + s.leftover + "\"");
            r.press(Button::KeepLeftover); r.settle(); r.settle(); s = r.snapshot();
            int wavs = 0; for (auto &e : fs::directory_iterator(recovered, ec)) wavs += e.path().filename().string().rfind("My Hagstrom ", 0) == 0;
            say(s.leftovers == 1 && has(s.leftover, "Kept: 6 My Recordings/0 Recovered takes/My Hagstrom ") && has(s.leftover, "Next: FL closed") && has(s.leftover, "\"Second\"") && wavs == 1, "KEEP IT: \"" + s.leftover + "\"");
            r.press(Button::LeaveLeftover); r.settle(); r.settle(); s = r.snapshot();
            say(s.leftover.empty() && s.leftovers == 0 && takeFiles(takes) == 2, "NOT NOW clears the words and leaves the take on disk (this Mic's own file and the left-over)");
        }
        { Recorder q(asPlayed(None), "x", onDisk); q.prepare(gRate); q.settle(); say(q.snapshot().leftovers == 1 && has(q.snapshot().leftover, "\"Second\""), "and the next Mic offers it again"); }
        for (const Leftover &o : findLeftovers(takes)) keepLeftover(o, recovered);
        // FL changes its rate with a take held; START OVER goes on at the NEW rate (before 2026-11-29 it stayed at the old one)
        Recorder q(asPlayed(None), "Rate", onDisk); q.prepare(48000);
        for (size_t i = 0; i < 48000 * 6; i += 208) q.process(gTake.data() + 48000 * 2 + i, nullptr, 208);
        q.settle(); q.prepare(44100); q.settle();
        const bool changed = q.snapshot().rateChanged; double rate = 0;
        q.press(Button::StartOver); q.settle(); q.settle(); q.withSession([&](Session &x) { rate = x.rate; });
        say(changed && rate == 44100 && !q.snapshot().rateChanged, "FL changed 48000 -> 44100 with a take held: it said so, and START OVER goes on at " + num(rate, 0) + " Hz");
    }

    // ------------------------------------------------------------ 6) a nearly full disk
    if (smallDisk) {
        printf("\n-- a disk with under 2 GB free (a 1 GB disk image)\n");
        const fs::path img = fs::temp_directory_path() / ("frost-sampler-small-" + std::to_string(getpid()) + ".dmg"), mnt = fs::temp_directory_path() / ("frost-sampler-small-" + std::to_string(getpid()));
        fs::create_directories(mnt, ec);
        const std::string mk = "hdiutil create -quiet -size 1g -fs APFS -volname FSSmall '" + img.string() + "' && hdiutil attach -quiet -nobrowse -mountpoint '" + mnt.string() + "' '" + img.string() + "'";
        if (system(mk.c_str()) == 0) {
            SessionOptions o = keepClips; o.takeDir = (mnt / "takes").string();
            Session s(fromSheet(boothsheet::kSheet), gRate, CutSettings{}, o);
            for (size_t i = 0; i < 48000 * 60 && s.keeping(); i += 208) s.feed(gTake.data() + i, 208);
            say(s.onDisk() && s.isFull() && s.fullReason() == Session::Full::Disk && s.seconds() < 6, "it stops keeping sound within 5 s of sound (" + num(s.seconds(), 2) + " s kept), and says the disk is why, not a crash");
            Recorder r(fromSheet(boothsheet::kSheet), "Small", o); r.prepare(gRate);
            for (size_t i = 0; i < 48000 * 20; i += 208) { r.process(gTake.data() + i, nullptr, 208); if (i % (208 * 400) == 0) r.settle(); }
            r.settle(); r.settle(); const Snapshot n = r.snapshot();
            say(n.full && n.fullWhy == 2 && has(n.note, "The disk is nearly full (under 2 GB free)"), "the window says: \"" + n.note + "\"");
        } else say(false, "the disk image could not be made (hdiutil): not tested");
        system(("hdiutil detach -quiet '" + mnt.string() + "'").c_str()); fs::remove(img, ec); fs::remove(mnt, ec);
    } else printf("\n-- a nearly full disk: not run (--small-disk)\n");

    fs::remove_all(lib, ec);
    printf("\n%d ok, %d failed\n", hagstrom::ok, hagstrom::bad);
    return hagstrom::bad ? 1 : 0;
}
