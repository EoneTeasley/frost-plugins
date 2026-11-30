// A pedal's health log: ~/Library/Logs/FrostPedals/<name>.log, rewritten every 5 s while the plugin runs. It says
// how big the host's buffers are and how many took longer to work out than they last (a late buffer is a crackle).
// 2026-11-19: he reported "choppy or laggy" in FL and nothing in the plugins could say what FL was doing then.
// The audio thread only bumps counters (no locks, no files); a timer on a utility queue writes the file.
#pragma once
#include <atomic>
#include <string>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <functional>
#include <dispatch/dispatch.h>
#include <mach/mach_time.h>
#include <sys/stat.h>

struct HealthLog {
    std::function<std::string()> extra;   // more lines from the plugin, called on the timer queue (reads atomics only)
    explicit HealthLog(const char *pedal, const char *file) : pedalName(pedal), fileName(file) { mach_timebase_info(&tb); }
    ~HealthLog() { stop(); }
    HealthLog(const HealthLog &) = delete;

    void start(double sampleRate, unsigned maxFrames) {      // from Initialize
        stop(); rate = sampleRate; maxN_ = maxFrames;
        q = dispatch_queue_create("com.frostmilano.pedal.health", DISPATCH_QUEUE_SERIAL);
        timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), 5 * NSEC_PER_SEC, NSEC_PER_SEC);
        dispatch_source_set_event_handler(timer, ^{ write(); });
        dispatch_resume(timer);
    }
    void stop() {                                            // from Cleanup: the last numbers, and no timer block left running
        if (!timer) return;
        dispatch_source_cancel(timer);
        dispatch_sync(q, ^{ write(); });
        dispatch_release(timer); dispatch_release(q); timer = nullptr; q = nullptr;
    }
    uint64_t begin() const { return mach_absolute_time(); }  // audio thread, at the top of a buffer
    void end(uint64_t t0, unsigned n) {                      // audio thread, when the buffer is done
        uint64_t ns = (mach_absolute_time() - t0) * tb.numer / tb.denom;
        calls.fetch_add(1, std::memory_order_relaxed); frames.fetch_add(n, std::memory_order_relaxed); busyNs.fetch_add(ns, std::memory_order_relaxed);
        if (n < minN.load(std::memory_order_relaxed)) minN.store(n, std::memory_order_relaxed);
        if (n > maxN.load(std::memory_order_relaxed)) maxN.store(n, std::memory_order_relaxed);
        if ((double)ns > 1e9 * n / rate) late.fetch_add(1, std::memory_order_relaxed);
        uint32_t us = (uint32_t)(ns / 1000);
        if (us > worstUs.load(std::memory_order_relaxed)) { worstUs.store(us, std::memory_order_relaxed); worstN.store(n, std::memory_order_relaxed); }
    }

private:
    void write() {
        const char *home = getenv("HOME"); if (!home) return;
        std::string dir = std::string(home) + "/Library/Logs/FrostPedals"; mkdir(dir.c_str(), 0755);
        FILE *f = fopen((dir + "/" + fileName + ".log").c_str(), "w"); if (!f) return;
        uint64_t c = calls.load(), fr = frames.load(); double r = std::max(1.0, rate);
        time_t now = time(nullptr); char when[64]; strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime(&now));
        fprintf(f, "%s, written %s\n", pedalName.c_str(), when);
        fprintf(f, "sample rate %.0f Hz, largest buffer the host may ask for %u\n", rate, maxN_);
        fprintf(f, "buffers worked out: %llu (%.1f s of sound), sizes %u to %u samples\n", (unsigned long long)c, fr / r, c ? minN.load() : 0, maxN.load());
        fprintf(f, "late buffers (took longer than they last): %llu\n", (unsigned long long)late.load());
        fprintf(f, "slowest buffer: %.2f ms for %u samples (it lasts %.2f ms)\n", worstUs.load() / 1000.0, worstN.load(), 1000.0 * worstN.load() / r);
        fprintf(f, "share of one processor core used on the audio thread: %.1f%%\n", fr ? 100.0 * (busyNs.load() / 1e9) / (fr / r) : 0.0);
        if (extra) fputs(extra().c_str(), f);
        fclose(f);
    }
    std::string pedalName, fileName;
    std::atomic<uint64_t> calls{0}, frames{0}, late{0}, busyNs{0};
    std::atomic<uint32_t> minN{0xffffffff}, maxN{0}, worstUs{0}, worstN{0};
    mach_timebase_info_data_t tb{}; double rate = 48000; unsigned maxN_ = 0;
    dispatch_queue_t q = nullptr; dispatch_source_t timer = nullptr;
};
