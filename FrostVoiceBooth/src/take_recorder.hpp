// FROST VOICE BOOTH: the take recorder. Header-only C++17, no Audio Unit or Apple UI code, so tools/rectest.cpp runs it bare.
//
// The audio thread hands every block to process(); while a take is armed the block goes into a lock-free ring. A writer
// thread drains the ring to a raw float file on disk, so a take can run long without holding it in memory. stop() disarms;
// the writer waits for the audio thread to finish the block it may be in, drains the rest, and writes the take as a 24-bit
// WAV at the plugin's own rate: MONO when the input was mono or both channels held the same samples all the way through
// (a mic on one FL input arrives as two identical channels), stereo otherwise. The plugin's window reads status() and,
// when the WAV is done, sends it to the booth's server; clear() then deletes it.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
#include "../../FrostSuite/kit/wav.hpp"

namespace voicebooth {

enum class State : int32_t { Idle = 0, Recording = 1, Finishing = 2, Done = 3, Failed = 4 };

class TakeRecorder {
public:
    static constexpr uint32_t kRingFrames = 1u << 19;   // ~11 s at 48 kHz: the writer drains it every 10 ms
    static constexpr double kCapSeconds = 15 * 60;       // a forgotten STOP ends here (the booth's own cap is the same)

    explicit TakeRecorder(std::string folder = "/tmp") : dir(std::move(folder)), ring(kRingFrames * 2) {
        writer = std::thread([this] { loop(); });
    }
    ~TakeRecorder() {
        { std::lock_guard<std::mutex> g(m); quit = true; }
        cv.notify_all(); writer.join();
        if (raw) fclose(raw);
        if (!rawPath.empty()) unlink(rawPath.c_str());
    }
    void prepare(double sampleRate) { rate.store(sampleRate); }

    // ---- the audio thread: never locks, never allocates
    // l, r: the block's channels (r null for a mono input)
    void process(const float *l, const float *r, int n) {
        lastBlock.store(nowSeconds(), std::memory_order_relaxed);
        float pk = 0;
        for (int i = 0; i < n; i++) { pk = std::max(pk, std::fabs(l[i])); if (r) pk = std::max(pk, std::fabs(r[i])); }
        if (pk > level.load(std::memory_order_relaxed)) level.store(pk, std::memory_order_relaxed);
        if (armed.load(std::memory_order_acquire)) {
            if (r == nullptr) monoInput.store(true, std::memory_order_relaxed);
            uint32_t w = head.load(std::memory_order_relaxed), rd = tail.load(std::memory_order_acquire);
            uint32_t room = kRingFrames - (w - rd);
            int take = (int)std::min<uint32_t>(room, (uint32_t)n);
            for (int i = 0; i < take; i++) {
                uint32_t k = ((w + i) & (kRingFrames - 1)) * 2;
                ring[k] = l[i]; ring[k + 1] = r ? r[i] : l[i];
            }
            head.store(w + take, std::memory_order_release);
            if (take < n) dropped.fetch_add(n - take, std::memory_order_relaxed);
        }
        blocks.fetch_add(1, std::memory_order_release);
    }

    // ---- the window (main thread)
    // arm a new take; false (and why) if one is still being written or the file cannot be made
    bool start(std::string &why) {
        std::lock_guard<std::mutex> g(m);
        if (state == State::Recording || state == State::Finishing) { why = "a take is still being saved"; return false; }
        removeFiles();
        static std::atomic<int> serial{0};
        std::string base = dir + "/frost-voice-booth-" + std::to_string(getpid()) + "-" + std::to_string(++serial);
        rawPath = base + ".raw"; wavPath = base + ".wav";
        raw = fopen(rawPath.c_str(), "wb");
        if (!raw) { why = "could not make a file to record into (" + rawPath + ")"; rawPath.clear(); state = State::Failed; return false; }
        frames = 0; peak = 0; allSame = true; monoInput.store(false); dropped.store(0); reason.clear();
        tail.store(head.load(std::memory_order_acquire), std::memory_order_release);   // nothing old in the ring
        state = State::Recording;
        armed.store(true, std::memory_order_release);
        return true;
    }
    // disarm; the writer finishes the WAV (status() goes Finishing, then Done or Failed)
    void stop(const char *why = "") {
        std::lock_guard<std::mutex> g(m);
        if (state != State::Recording) return;
        armed.store(false, std::memory_order_release);
        if (why && *why) reason = why;
        stopBlocks = blocks.load(std::memory_order_acquire); stopAt = nowSeconds();
        state = State::Finishing; cv.notify_all();
    }
    // the take has been read: delete its file and go idle
    void clear() { std::lock_guard<std::mutex> g(m); if (state == State::Done || state == State::Failed) { removeFiles(); state = State::Idle; } }

    struct Status { State state; double seconds; float peak; uint64_t dropped; int channels; std::string path, why; };
    Status status() {
        std::lock_guard<std::mutex> g(m);
        double r = rate.load();
        return {state, r > 0 ? frames / r : 0, peak, dropped.load(), channels, state == State::Done ? wavPath : std::string(), reason};
    }
    // the input's peak since the last call (the window's meter)
    float takeLevel() { return level.exchange(0.f, std::memory_order_relaxed); }
    // seconds since the host last sent a block (FL stops sending when its audio is off)
    double sinceAudio() const { double t = lastBlock.load(std::memory_order_relaxed); return t > 0 ? nowSeconds() - t : 1e9; }

    static double nowSeconds() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

private:
    void loop() {
        std::unique_lock<std::mutex> lk(m);
        while (!quit) {
            cv.wait_for(lk, std::chrono::milliseconds(10));
            if (state == State::Recording) {
                drain();
                if (rate.load() > 0 && frames / rate.load() >= kCapSeconds) {
                    armed.store(false, std::memory_order_release);
                    reason = "15 minutes up, so it stopped";
                    stopBlocks = blocks.load(); stopAt = nowSeconds(); state = State::Finishing;
                }
            }
            if (state == State::Finishing) {
                // the audio thread may be inside a block it began while armed: wait for two more blocks (or 0.3 s with none)
                if (blocks.load(std::memory_order_acquire) < stopBlocks + 2 && nowSeconds() - stopAt < 0.3) continue;
                drain();
                finish();
            }
        }
    }
    // ring -> raw file (writer thread, under m)
    void drain() {
        uint32_t rd = tail.load(std::memory_order_relaxed), w = head.load(std::memory_order_acquire);
        if (w == rd || !raw) return;
        std::vector<float> chunk; chunk.reserve((size_t)(w - rd) * 2);
        for (uint32_t k = rd; k != w; k++) {
            uint32_t j = (k & (kRingFrames - 1)) * 2;
            float a = ring[j], b = ring[j + 1];
            if (a != b) allSame = false;
            peak = std::max(peak, std::max(std::fabs(a), std::fabs(b)));
            chunk.push_back(a); chunk.push_back(b);
        }
        tail.store(w, std::memory_order_release);
        if (fwrite(chunk.data(), sizeof(float), chunk.size(), raw) != chunk.size()) reason = "the disk would not take the recording";
        frames += (chunk.size() / 2);
    }
    // raw floats -> 24-bit WAV (writer thread, under m), through the suite's one writer (FrostSuite/kit/wav.hpp, 2026-11-24:
    // it also writes a NaN sample as 0 rather than full scale, pads an odd-sized mono take, and renames the file into
    // place only when it is whole)
    void finish() {
        fclose(raw); raw = nullptr;
        channels = (monoInput.load() || allSame) ? 1 : 2;
        FILE *in = fopen(rawPath.c_str(), "rb");
        frost::wav::Writer out;
        bool ok = in && frames > 0 && out.open(wavPath, channels, rate.load());
        if (ok) {
            std::vector<float> buf(8192 * 2);
            size_t got;
            while (ok && (got = fread(buf.data(), sizeof(float) * 2, 8192, in)) > 0) ok = out.write(buf.data(), got, 2);
            ok = ok && out.finish();
        }
        if (in) fclose(in);
        out.cancel();
        unlink(rawPath.c_str()); rawPath.clear();
        if (!ok) { if (reason.empty()) reason = frames == 1 ? "the take was too short to save" : frames ? "the take could not be written" : "nothing came in: FL sent no sound while recording"; unlink(wavPath.c_str()); }
        state = ok ? State::Done : State::Failed;
    }
    void removeFiles() {
        if (raw) { fclose(raw); raw = nullptr; }
        if (!rawPath.empty()) unlink(rawPath.c_str());
        if (!wavPath.empty()) unlink(wavPath.c_str());
        rawPath.clear(); wavPath.clear();
    }

    std::string dir;
    std::vector<float> ring;
    std::atomic<uint32_t> head{0}, tail{0};
    std::atomic<bool> armed{false}, monoInput{false};
    std::atomic<uint64_t> blocks{0}, dropped{0};
    std::atomic<float> level{0};
    std::atomic<double> lastBlock{0}, rate{48000};

    std::mutex m; std::condition_variable cv; std::thread writer; bool quit = false;
    State state = State::Idle;
    FILE *raw = nullptr; std::string rawPath, wavPath, reason;
    uint64_t frames = 0, stopBlocks = 0; double stopAt = 0; float peak = 0; bool allSame = true; int channels = 1;
};

}  // namespace voicebooth
