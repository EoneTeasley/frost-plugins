// The plugin's real-time path: the Rig (src/rig.hpp) run a host buffer at a time, its sections spread over several
// CPU cores. 2026-11-18: he heard it crackle at FL's 208-sample buffer and said "the pedal should work below that";
// one core had to solve every circuit in a row.
//
// The buffer is cut into chunks of 16 samples and each section is a UNIT that works through the chunks in order:
//   0 OCTAVES (the digital octaver + its footswitch; reads the guitar, free to run ahead)
//   1 FUZZ    (chunk c once unit 0 has finished chunk c)
//   2 PHASE 90 (chunk c once unit 1 has)
// so the three run side by side like a bucket brigade. Any thread can take any unit that is free and ready - the
// audio thread included - so if the helper threads are late (a loaded Mac), the audio thread simply does the work
// itself. Each unit is touched by one thread at a time (its busy
// flag), in chunk order, so every section sees exactly the samples, in exactly the order, the one-core Rig gives it:
// the output is bit-for-bit the same (tools/octtest.cpp threads checks that, with a control).
#pragma once
#include "rig.hpp"
#include <atomic>
#include <thread>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <os/workgroup.h>

namespace pedals {

struct BlockRig {
    static constexpr int kChunk = 16, kUnits = 3;
    Rig &r;
    std::vector<double> vin, ov, fz, outv;
    struct alignas(64) Unit { std::atomic<int> next{0}; std::atomic<bool> busy{false}; bool adv = false; };
    Unit u[kUnits];
    std::atomic<int> done{0}, active{0}, sleeping{0}; std::atomic<bool> audioWaiting{false}; std::atomic<bool> open{false}, quit{false};
    int n = 0, nChunks = 0;
    std::vector<std::thread> workers; dispatch_semaphore_t sem = nullptr, audioSem = nullptr;
    long helped[kUnits + 1] = {}; std::atomic<long> workgroupJoins{0};                       // chunks done by a helper thread (for the test), [kUnits] = total

    std::atomic<os_workgroup_t> *hostWg = nullptr;          // the host's audio workgroup, if it tells us (au/PedalAU.cpp)
    BlockRig(Rig &rig, int maxFrames, int nWorkers, std::atomic<os_workgroup_t> *wg = nullptr) : r(rig), hostWg(wg) {
        vin.assign(maxFrames, 0); ov.assign(maxFrames, 0); fz.assign(maxFrames, 0); outv.assign(maxFrames, 0);
        if (nWorkers > 0) { sem = dispatch_semaphore_create(0); audioSem = dispatch_semaphore_create(0); }
        for (int w = 0; w < nWorkers; w++) workers.emplace_back([this, w] { worker(w); });
    }
    ~BlockRig() {
        quit.store(true);
        for (size_t w = 0; w < workers.size(); w++) dispatch_semaphore_signal(sem);
        for (auto &t : workers) t.join();
    }

    void process(const float *in, float *out, int frames) {     // the audio thread, once per host buffer
        if (frames <= 0) return;
        n = frames; nChunks = (n + kChunk - 1) / kChunk;
        for (int i = 0; i < n; i++) vin[i] = in[i] * r.inputVolts;
        for (int k = 0; k < kUnits; k++) { u[k].next.store(0, std::memory_order_relaxed); u[k].busy.store(false, std::memory_order_relaxed); }
        done.store(0);
        if (!workers.empty()) {
            open.store(true);
            for (size_t w = 0; w < workers.size(); w++) dispatch_semaphore_signal(sem);
        }
        work(0, false);
        open.store(false);
        while (active.load() != 0) std::this_thread::yield();   // a helper still leaving the loop
        for (int i = 0; i < n; i++) out[i] = (float)outv[i];
    }

private:
    bool ready(int k, int c) const { return k == 0 || u[k - 1].next.load(std::memory_order_acquire) > c; }
    void run(int k, int c) {
#ifdef BLOCKRIG_RACE_PLANT
        static long plant; plant++;                          // control for the thread-race check: TSan must flag this
#endif
        int i0 = c * kChunk, i1 = std::min(n, i0 + kChunk);
        if (k == 0) { for (int i = i0; i < i1; i++) ov[i] = r.oct.mix(vin[i], r.octave(vin[i]), r.step); return; }
        if (k == 1) { for (int i = i0; i < i1; i++) fz[i] = r.fuzz.process(ov[i], r.step); return; }
        for (int i = i0; i < i1; i++) outv[i] = r.phase.process(fz[i], r.step) / r.inputVolts;
    }
    // one 16-sample chunk per claim, so a unit is never held for long by a thread that might be paused: whoever is
    // free next carries on with it. Helpers never wait: with nothing ready they go back to sleep, and a thread that
    // finishes a chunk wakes one sleeping helper when that chunk made the next circuit's chunk ready.
    void work(int start, bool helper) {
        int pref = start;
        while (done.load(std::memory_order_acquire) < kUnits) {
            bool progressed = false;
            for (int q = 0; q < kUnits; q++) {
                int k = (pref + q) % kUnits; Unit &x = u[k];
                int c = x.next.load(std::memory_order_acquire);
                if (c >= nChunks || !ready(k, c)) continue;
                if (x.busy.exchange(true, std::memory_order_acquire)) continue;
                c = x.next.load(std::memory_order_relaxed);
                bool ran = c < nChunks && ready(k, c);
                if (ran) {
                    run(k, c); if (helper) helped[k]++;
                    x.next.store(c + 1, std::memory_order_release);
                    if (c + 1 == nChunks) done.fetch_add(1, std::memory_order_acq_rel);
                }
                x.busy.store(false, std::memory_order_release);
                if (ran) {
                    progressed = true; pref = k;
                    if (k < kUnits - 1 && sleeping.load(std::memory_order_acquire) > 0) dispatch_semaphore_signal(sem);
                    if (helper && audioWaiting.load(std::memory_order_acquire)) dispatch_semaphore_signal(audioSem);
                    break;                              // rescan from this unit: keep a circuit on one core while it flows
                }
            }
            if (!progressed) {
                if (helper) return;
                // the audio thread sleeps (not spins: macOS throttles a real-time thread that burns its time) until a
                // helper finishes a chunk, at most 1 ms, then looks again: it waits for that chunk or takes the unit over
                if (!audioSem) { std::this_thread::yield(); continue; }
                audioWaiting.store(true);
                dispatch_semaphore_wait(audioSem, dispatch_time(DISPATCH_TIME_NOW, 1000000));
                audioWaiting.store(false);
            }
        }
    }
    void worker(int w) {
        // real-time scheduling, like the audio thread, so a busy Mac does not park the helpers behind ordinary work
        mach_timebase_info_data_t tb; mach_timebase_info(&tb);
        double perMs = 1e6 * tb.denom / tb.numer;
        thread_time_constraint_policy_data_t pol;
        pol.period = (uint32_t)(5 * perMs); pol.computation = (uint32_t)(3 * perMs);
        pol.constraint = (uint32_t)(5 * perMs); pol.preemptible = 1;
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t)&pol,
                          THREAD_TIME_CONSTRAINT_POLICY_COUNT);
        int start = w % kUnits;                                    // octaves, fuzz, phase
        os_workgroup_t joined = nullptr; os_workgroup_join_token_s token;
        while (true) {
            sleeping.fetch_add(1);
            dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
            sleeping.fetch_sub(1);
            if (quit.load()) { if (joined) os_workgroup_leave(joined, &token); return; }
            os_workgroup_t wg = hostWg ? hostWg->load() : nullptr;
            if (wg != joined) {
                if (joined) os_workgroup_leave(joined, &token);
                joined = nullptr;
                if (wg && os_workgroup_join(wg, &token) == 0) joined = wg;
                workgroupJoins++;
            }
            active.fetch_add(1);
            if (open.load()) work(start, true);
            active.fetch_sub(1);
        }
    }
};

} // namespace pedals
