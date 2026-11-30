// FROST SAMPLER's take ON DISK (2026-11-29, his pick of 2026-11-27: "Full: no limit + crash-safe"). Header-only C++17,
// POSIX only (no Apple or Audio Unit code), namespace frostsampler.
//
// The take the session keeps (src/session.hpp, Session::x) is a TakeStore. With no folder it is a std::vector, as before
// (the tests that build a Session bare). With a folder (the plugin: "6 My Recordings/.Frost Sampler takes in progress")
// it is a FILE MAPPED INTO MEMORY: the sound goes into the file as it is kept, every reader still sees one run of samples
// from data(), so the live judging, the end cut and the save read exactly what they read from memory before (sessiontest
// --on-disk proves it sample for sample), and:
//   - A CRASH OR A KILLED FL KEEPS IT. The file is shared with the system's file cache, which writes it out whether the
//     process lives or not; the file's length is always what was kept (it grows with every block, on the recorder's
//     worker thread, never the audio thread). A power cut can lose the last few seconds (asked out every second).
//   - MEMORY STAYS SMALL. Every 30 s the part older than the last 60 s is written out and let go (madvise), so what is
//     held is about a minute however long the take is (tools/disktest measures it). Reading it back (the cut, the save)
//     brings pages in from the file and the system can drop them again.
//   - NO 60-MINUTE CAP. A take stops at what one WAV file can hold when it is saved (24-bit mono at 48 kHz: 8 hours of
//     playing; quiet is not kept) or when the disk has under 2 GB free, and the window says which.
//   - TWO MICS, TWO FILES. Each file has a name of its own (mkstemps) and is LOCKED (flock) while its owner lives; the
//     lock goes when the process dies, which is how a left-over is told from a take being recorded right now.
//
// LEFT-OVERS: a take file whose owner is gone (FL crashed or was killed mid-sitting) is found when a Mic starts
// (findLeftovers) and the window offers to keep it: KEEP IT writes it through the suite's one WAV writer
// (../../FrostSuite/kit/wav.hpp) into "6 My Recordings/0 Recovered takes/", reads the WAV back to prove every sample is
// there, and only then lets the take file go (it is Frost Sampler's working copy; the WAV is his). Not kept, it stays
// where it is and is offered again next time. A cleanly closed Mic removes its own take file: what it held was saved
// (PLAY IT, or the save on the way out) or was never counted, exactly as when the take lived in memory; one closed
// with plucks that no save holds is left for the next start to offer.
//
// The file: a 16384-byte head (FSM_TAKE_MAGIC, the rate, when it began, the instrument, sitting and list as the
// recorder last named them), then the samples as 32-bit floats, mono, nothing after them. Not a WAV: the suite has one
// WAV writer and this is not a second one.
#pragma once
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../../FrostSuite/kit/wav.hpp"

namespace frostsampler {

inline constexpr const char *kTakesInProgress = ".Frost Sampler takes in progress";   // hidden in Finder and FL's browser
inline constexpr const char *kRecoveredTakes = "0 Recovered takes";
inline constexpr const char *kTakeSuffix = ".fstake";
inline constexpr size_t kTakeHead = 16384;              // the head; the samples start on a page of their own
inline constexpr char kTakeMagic[16] = {'F','R','O','S','T','S','A','M','P','L','E','R','T','A','K','1'};
inline constexpr double kDiskLowBytes = 2.0e9;          // under this free, a take stops
// the most a take holds: what one 24-bit mono WAV can (4 GB; the save writes the whole take as one), at this rate
inline double takeMostSeconds(double rate) { return std::floor((4294967295.0 - 64) / (3.0 * std::max(1.0, rate))); }
inline double freeBytes(const std::string &dir) { struct statfs s{}; return statfs(dir.c_str(), &s) == 0 ? (double)s.f_bavail * s.f_bsize : 1e18; }

struct TakeHead {   // as laid out at the front of the file
    char magic[16]; double rate; int64_t began; char instrument[256]; char sitting[128]; char list[64];
    int64_t frames;   // how many samples are fully written: set AFTER each copy, so a kill between growing the file and
                      // filling it (the end of the file still zeros) never counts the unfilled part
};
static_assert(sizeof(TakeHead) < kTakeHead, "the head fits");

class TakeStore {
public:
    TakeStore() = default;
    TakeStore(const TakeStore &) = delete;
    TakeStore &operator=(const TakeStore &) = delete;
    ~TakeStore() { close(keepFile); }

    // Put the take in a file of its own in `dir` (made if missing). false, with the take left in memory and `why` in
    // words, when the folder or the file cannot be made. Only on an empty take.
    bool attach(const std::string &dir, double rate, std::string *why = nullptr) {
        namespace fs = std::filesystem; std::error_code ec;
        if (n) { if (why) *why = "a take is already being kept"; return false; }
        fs::create_directories(dir, ec);
        std::string t = dir + "/Take-XXXXXX" + kTakeSuffix;
        std::vector<char> name(t.begin(), t.end()); name.push_back(0);
        int f = mkstemps(name.data(), (int)strlen(kTakeSuffix));
        if (f < 0) { if (why) *why = "could not make a file in " + dir + " (" + strerror(errno) + ")"; return false; }
        fchmod(f, 0644);
        if (flock(f, LOCK_EX | LOCK_NB) != 0) { ::close(f); unlink(name.data()); if (why) *why = "could not lock the take's file"; return false; }
        // room for the most a take holds, plus a margin; the file itself is only ever as long as what was kept
        const size_t reserve = kTakeHead + (size_t)((takeMostSeconds(rate) + 600) * rate) * sizeof(float);
        if (ftruncate(f, (off_t)kTakeHead) != 0) { ::close(f); unlink(name.data()); if (why) *why = "could not write the take's file"; return false; }
        void *m = mmap(nullptr, reserve, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
        if (m == MAP_FAILED) { ::close(f); unlink(name.data()); if (why) *why = std::string("could not map the take's file (") + strerror(errno) + ")"; return false; }
        fd = f; base = (char *)m; mapped = reserve; filePath = name.data(); folder = dir;
        TakeHead *h = head(); memset(h, 0, sizeof *h);
        memcpy(h->magic, kTakeMagic, 16); h->rate = rate; h->began = (int64_t)std::time(nullptr);
        mem.clear(); mem.shrink_to_fit();
        return true;
    }
    bool onDisk() const { return base != nullptr; }
    const std::string &path() const { return filePath; }
    const std::string &dir() const { return folder; }
    // the names the recorder knows, written into the head so a left-over says whose it was
    void label(const std::string &instrument, const std::string &sitting, const std::string &list) {
        if (!base) return;
        TakeHead *h = head();
        auto put = [](char *to, size_t cap, const std::string &s) { memset(to, 0, cap); memcpy(to, s.data(), std::min(cap - 1, s.size())); };
        put(h->instrument, sizeof h->instrument, instrument); put(h->sitting, sizeof h->sitting, sitting); put(h->list, sizeof h->list, list);
    }
    // a clean close leaves the file behind for the next start to offer (plucks that no save holds)
    void keepOnClose(bool k = true) { keepFile = k; }

    // ---- the take, as the session uses it
    size_t size() const { return n; }
    bool empty() const { return n == 0; }
    const float *data() const { return base ? (const float *)(base + kTakeHead) : mem.data(); }
    float *data() { return base ? (float *)(base + kTakeHead) : mem.data(); }
    // false when the disk would not take it (the take stays as it was)
    bool append(const float *a, size_t k) {
        if (!k) return true;
        if (!base) { mem.insert(mem.end(), a, a + k); n = mem.size(); return true; }
        if (kTakeHead + (n + k) * sizeof(float) > mapped) { writeFailed = true; return false; }
        if (!reserve(kTakeHead + (n + k) * sizeof(float))) { writeFailed = true; return false; }   // the disk said no: stop, never crash
        if (ftruncate(fd, (off_t)(kTakeHead + (n + k) * sizeof(float))) != 0) { writeFailed = true; return false; }
        memcpy(data() + n, a, k * sizeof(float));
        if (corruptForControl && n <= 480000 && n + k > 480000) data()[480000] += 0.25f;   // tools: --control-disk
        n += k;
        head()->frames = (int64_t)n;   // after the copy: what a left-over is read up to
        tidy();
        return true;
    }
    void resize(size_t k) {   // only ever shorter (the end of a stretch is cut back to a whole step)
        if (k >= n) return;
        n = k;
        if (!base) { mem.resize(k); return; }
        head()->frames = (int64_t)n;   // before the file is cut: never a count past its end
        if (ftruncate(fd, (off_t)(kTakeHead + n * sizeof(float))) != 0) writeFailed = true;
        reservedTo = kTakeHead + n * sizeof(float);   // what was set aside past the end may have gone with it
    }
    void clear() { resize(0); if (!base) mem.clear(); sinceAsked = sinceLetGo = 0; }
    bool failed() const { return writeFailed; }   // a write the disk refused (the session stops keeping)
    // the most of the take that is in memory right now (pages of the file held, or the vector), in bytes: the test's measure
    size_t heldBytes() const {
        if (!base) return mem.capacity() * sizeof(float);
        const size_t len = kTakeHead + n * sizeof(float), page = (size_t)getpagesize(), pages = (len + page - 1) / page;
        std::vector<char> in(pages);
        if (mincore(base, len, in.data()) != 0) return 0;
        size_t held = 0; for (char c : in) held += (c & MINCORE_INCORE) ? page : 0;
        return held;
    }
    bool corruptForControl = false;

private:
    static constexpr size_t kAskEvery = 48000;           // ask the system to write out about once a second of sound
    static constexpr size_t kLetGoEvery = 48000 * 30;    // and every 30 s let go of what is older than the last 60 s
    static constexpr size_t kKeepRecent = 48000 * 60;
    TakeHead *head() { return (TakeHead *)base; }
    // Space on the disk set aside before a byte is written into the map: a write into a mapped file the disk cannot hold
    // kills the process (SIGBUS), and in FL that is FL. 64 MB at a time; false when the disk will not give it.
    static constexpr size_t kReserveStep = 64u << 20;
    bool reserve(size_t upto) {
        if (upto <= reservedTo) return true;
        struct stat st{}; if (fstat(fd, &st) != 0) return false;
        const size_t have = std::max((size_t)st.st_size, reservedTo);
        const size_t want = std::max(upto, have + kReserveStep) - (size_t)st.st_size;
        fstore_t fs{F_ALLOCATEALL, F_PEOFPOSMODE, 0, (off_t)want, 0};
        if (fcntl(fd, F_PREALLOCATE, &fs) == 0) { reservedTo = (size_t)st.st_size + want; return true; }
        fs.fst_length = (off_t)(upto - (size_t)st.st_size);   // not 64 MB: at least what this block needs
        if (fcntl(fd, F_PREALLOCATE, &fs) != 0) return false;
        reservedTo = upto; return true;
    }
    void tidy() {
        const size_t page = (size_t)getpagesize();
        if (n - sinceAsked >= kAskEvery) { msync(base, kTakeHead + n * sizeof(float), MS_ASYNC); sinceAsked = n; }
        static const bool holdAll = getenv("FROST_SAMPLER_TAKE_HOLD_ALL") != nullptr;   // tools/disktest --control-memory
        if (!holdAll && n - sinceLetGo >= kLetGoEvery && n > kKeepRecent) {
            const size_t upto = ((kTakeHead + (n - kKeepRecent) * sizeof(float)) / page) * page;
            msync(base, upto, MS_SYNC);                   // on disk first, so letting go loses nothing
            madvise(base, upto, MADV_DONTNEED);
            msync(base, upto, MS_INVALIDATE);
            sinceLetGo = n;
        }
    }
    void close(bool keep) {
        if (!base) return;
        msync(base, kTakeHead + n * sizeof(float), MS_SYNC);
        munmap(base, mapped); base = nullptr;
        if (!keep) unlink(filePath.c_str());
        ::close(fd); fd = -1;   // the lock goes with it
    }

    std::vector<float> mem;
    size_t n = 0, mapped = 0, sinceAsked = 0, sinceLetGo = 0, reservedTo = 0;
    int fd = -1; char *base = nullptr; std::string filePath, folder;
    bool keepFile = false, writeFailed = false;
};

// ---------------------------------------------------------------- left-overs

struct Leftover {
    std::string path, instrument, sitting, list;
    double rate = 0; size_t frames = 0; int64_t began = 0;
    double seconds() const { return rate > 0 ? frames / rate : 0; }
};

// what a take file holds, read from its head and length. false: not a Frost Sampler take
inline bool readTakeHead(const std::string &path, Leftover &o) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false;
    TakeHead h{}; const bool got = fread(&h, sizeof h, 1, f) == 1;
    struct stat st{}; fstat(fileno(f), &st); fclose(f);
    if (!got || memcmp(h.magic, kTakeMagic, 16) || !(h.rate > 0) || st.st_size < (off_t)kTakeHead) return false;
    auto str = [](const char *s, size_t cap) { return std::string(s, strnlen(s, cap)); };
    o.path = path; o.rate = h.rate; o.began = h.began;
    o.instrument = str(h.instrument, sizeof h.instrument); o.sitting = str(h.sitting, sizeof h.sitting); o.list = str(h.list, sizeof h.list);
    o.frames = std::min((size_t)(st.st_size - (off_t)kTakeHead) / sizeof(float), (size_t)std::max<int64_t>(0, h.frames));
    return true;
}

// Every take file in `dir` that no living Mic holds (its lock is free), oldest first. A file a living Mic holds, here
// or in another FL, is never one of them. `ignoreLocks` is the test's control: it must then wrongly list the living one.
inline std::vector<Leftover> findLeftovers(const std::string &dir, bool ignoreLocks = false) {
    namespace fs = std::filesystem; std::error_code ec;
    std::vector<Leftover> out;
    for (auto &e : fs::directory_iterator(dir, ec)) {
        const std::string p = e.path().string();
        if (e.path().extension() != kTakeSuffix) continue;
        int f = open(p.c_str(), O_RDONLY); if (f < 0) continue;
        const bool free = ignoreLocks || flock(f, LOCK_EX | LOCK_NB) == 0;
        if (free && !ignoreLocks) flock(f, LOCK_UN);
        ::close(f);
        Leftover o;
        if (free && readTakeHead(p, o) && o.frames > 0) out.push_back(o);
    }
    std::sort(out.begin(), out.end(), [](const Leftover &a, const Leftover &b) { return a.began < b.began; });
    return out;
}

// A left-over written into `toDir` as a 24-bit WAV through the suite's writer, read back and compared, and only then
// the take file let go. Returns the WAV's path, or "" with `why` in words (the take file is then left as it was).
inline std::string keepLeftover(const Leftover &o, const std::string &toDir, std::string *why = nullptr) {
    namespace fs = std::filesystem; std::error_code ec;
    auto no = [&](const std::string &w) { if (why) *why = w; return std::string(); };
    int f = open(o.path.c_str(), O_RDONLY); if (f < 0) return no("the take's file is gone");
    if (flock(f, LOCK_EX | LOCK_NB) != 0) { ::close(f); return no("a Frost Sampler Mic is still recording into it"); }
    Leftover now; if (!readTakeHead(o.path, now) || now.frames < 2) { ::close(f); return no("the take's file holds no sound"); }
    fs::create_directories(toDir, ec);
    char when[64]; std::time_t t = (std::time_t)now.began; std::tm tm{}; localtime_r(&t, &tm); std::strftime(when, sizeof when, "%Y-%m-%d %H.%M", &tm);
    std::string name = (now.instrument.empty() ? std::string("Frost Sampler") : now.instrument) + " " + when + " (recovered)";
    for (char &c : name) if (c == '/' || c == ':') c = ' ';
    std::string path = toDir + "/" + name + ".wav";
    for (int k = 2; fs::exists(path, ec); k++) path = toDir + "/" + name + " " + std::to_string(k) + ".wav";
    // read the samples straight from the file, a piece at a time
    FILE *in = fopen(o.path.c_str(), "rb"); if (!in) { ::close(f); return no("could not read the take's file"); }
    fseek(in, (long)kTakeHead, SEEK_SET);
    frost::wav::Writer w; bool ok = w.open(path, 1, now.rate);
    std::vector<float> piece(1 << 16);
    for (size_t left = now.frames; ok && left > 0;) {
        const size_t k = fread(piece.data(), sizeof(float), std::min(left, piece.size()), in);
        if (!k) { ok = false; break; }
        ok = w.write(piece.data(), k); left -= k;
    }
    fclose(in);
    if (!(ok && w.finish())) { w.cancel(); ::close(f); return no("could not write " + path); }
    // every frame is in it: the writer said so, and the file is exactly its 44-byte head and 3 bytes a frame (and the pad
    // byte an odd count needs). Not read back whole here: an 8-hour take is 4 GB (tools/disktest reads every sample back).
    struct stat ws{}; const uint64_t want = 44 + 3ull * now.frames + ((3ull * now.frames) & 1);
    if (stat(path.c_str(), &ws) != 0 || (uint64_t)ws.st_size != want) { ::close(f); return no("the WAV came out the wrong size, so the take's file is kept: " + path); }
    unlink(o.path.c_str()); ::close(f);
    return path;
}

}  // namespace frostsampler
