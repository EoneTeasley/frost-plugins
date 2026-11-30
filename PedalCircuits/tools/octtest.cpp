// Timing and threading checks for the whole plugin path (src/rig.hpp, src/blockrig.hpp): octaves -> fuzz -> phase.
// (The octaves themselves are checked by tools/polytest.cpp. The modes that tuned the old analog octave circuits went
// with those circuits, 2026-11-18.)
//   octtest threads take.wav [sec] [block] [default]   the multi-core path against one core: must be bit-identical
//                            (control: fuzz output 0.69 must differ), and how many buffers miss their deadline
//   octtest cost take.wav [sec]                         CPU each section takes, and the whole rig on one core
//   clang++ -std=c++17 -O3 -ffp-contract=off -Isrc tools/octtest.cpp -o octtest
#include "blockrig.hpp"
#include "audio.hpp"
#include <mach/mach_time.h>
#include <ctime>
#include <cstdio>
#include <string>
// CPU time this thread actually ran (the Mac is loaded by other work; wall time measured the neighbours)
static double cpuNow() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

using namespace pedals;

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "threads" && argc >= 3) {
        auto w = audio::readWav(argv[2]); int rate = w.rate;
        double secs = argc > 3 ? atof(argv[3]) : 8; int blk = argc > 4 ? atoi(argv[4]) : 208;
        std::vector<float> x(w.mono.begin(), w.mono.begin() + std::min(w.mono.size(), (size_t)(secs * rate)));
        double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v)); for (auto &v : x) v = (float)(v * 0.5 / pk);
        double lv[kVoices] = {0.7, 0.5, 0.7, 0.5, 0.3};
        if (argc > 5 && std::string(argv[5]) == "default") { lv[kSub1V] = lv[kUp1V] = lv[kUp2V] = 0; printf("(his default sliders: dry 70, -2 70, the rest 0)\n"); }
        mach_timebase_info_data_t tb; mach_timebase_info(&tb);
        auto now = [&] { return mach_absolute_time() * (double)tb.numer / tb.denom * 1e-9; };
        {   // this thread gets the real-time scheduling FL's audio thread has, so the Mac's other work cannot starve it
            double perMs = 1e6 * tb.denom / tb.numer; thread_time_constraint_policy_data_t pol;
            pol.period = (uint32_t)(blk * 1000.0 / rate * perMs); pol.computation = (uint32_t)(0.8 * pol.period);
            pol.constraint = pol.period; pol.preemptible = 1;
            printf("real-time scheduling for the test thread: %s\n", thread_policy_set(pthread_mach_thread_np(pthread_self()),
                   THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t)&pol, THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS ? "on" : "REFUSED");
        }
        struct Out { std::vector<float> y; std::vector<double> t; std::string help; };
        // workers < 0: the one-core Rig, sample by sample; else BlockRig with that many helpers. mono: the octaves' MONO
        auto go = [&](int workers, double fuzzOut, bool mono) {
            Rig r; r.inputVolts = 5.5; r.prepare(rate, lv, fuzzOut, 0.4, mono);
            std::unique_ptr<BlockRig> br; if (workers >= 0) br = std::make_unique<BlockRig>(r, blk, workers);
            Out o; o.y.resize(x.size());
            for (size_t i0 = 0; i0 < x.size(); i0 += blk) {
                int m = (int)std::min((size_t)blk, x.size() - i0); double t0 = now();
                if (br) br->process(&x[i0], &o.y[i0], m); else for (int i = 0; i < m; i++) o.y[i0 + i] = r.process(x[i0 + i]);
                o.t.push_back((now() - t0) / (m / (double)rate));
            }
            if (br) o.help = std::to_string(br->helped[0]) + "/" + std::to_string(br->helped[1]) + "/" + std::to_string(br->helped[2]);
            return o;
        };
        auto report = [&](const char *name, Out &o) {
            auto t = o.t; std::sort(t.begin(), t.end());
            long over = 0; for (double v : t) over += v > 1.0;
            printf("  %-32s median %.2fx real time, %ld of %zu buffers over 1.0x (a dropout in FL), slowest %.1fx%s%s\n", name, t[t.size() / 2], over,
                   t.size(), t.back(), o.help.empty() ? "" : "; chunks by helpers octaves/fuzz/phase ", o.help.c_str());
        };
        auto diff = [&](Out &a, Out &b) { double m = 0; for (size_t i = 0; i < a.y.size(); i++) m = std::max(m, (double)std::fabs(a.y[i] - b.y[i])); return m; };
        printf("== %d-sample buffers, %.0f s of his take (wall clock, this Mac as loaded now) ==\n", blk, secs);
        bool ok = true;
        for (int mono = 0; mono < 2; mono++) {
            printf("octaves %s:\n", mono ? "MONO" : "POLY");
            auto one = go(-1, 0.7, mono); report("one core, sample by sample", one);
            auto zero = go(0, 0.7, mono); report("block path, no helpers", zero);
            auto mt = go(2, 0.7, mono); report("block path, 2 helper threads", mt);
            auto ctl = go(2, 0.69, mono);
            double d0 = diff(one, zero), d2 = diff(one, mt), dc = diff(one, ctl);
            printf("  largest difference from one core: no helpers %.3g, 2 helpers %.3g; control (fuzz output 0.69 not 0.70) %.3g\n", d0, d2, dc);
            ok = ok && d0 == 0 && d2 == 0 && dc > 0;
        }
        printf("%s\n", ok ? "0 failed" : "FAILED"); return ok ? 0 : 1;
    }
    if (mode == "cost" && argc >= 3) {
        auto w = audio::readWav(argv[2]); int rate = w.rate;
        double secs = argc > 3 ? atof(argv[3]) : 8;
        std::vector<float> x(w.mono.begin(), w.mono.begin() + std::min(w.mono.size(), (size_t)(secs * rate)));
        double lv[kVoices] = {0.7, 0.5, 0.7, 0.5, 0.3};
        for (int mono = 0; mono < 2; mono++) {
            Octaver o; o.prepare(rate); o.mono = mono; double s2, s1, u1, u2, acc = 0;
            double t0 = cpuNow(); for (float v : x) { o.process(v * 5.5, &s2, &s1, &u1, &u2); acc += s2 + u2; }
            printf("octaver %s alone: %.3f cores (%zu bands)  [%g]\n", mono ? "MONO" : "POLY", (cpuNow() - t0) / secs, (size_t)o.n(), acc * 0);
        }
        const char *nm[] = {"fuzz", "phase"}; Kind ks[] = {Kind::Fuzz, Kind::Phase90};
        for (int q = 0; q < 2; q++) {
            Engine e(ks[q]); e.prepare(rate, q == 0 ? 0.7 : 0.4, 0); e.voltsPerFS = 5.5;
            long it0 = e.p->c.iters, st0 = e.p->c.steps;
            double t0 = cpuNow(); double s = 0; for (float v : x) s += e.process(v);
            double t = cpuNow() - t0; long st = e.p->c.steps - st0;
            printf("%-5s alone: %.3f cores, x%d oversampling, %zu nodes, %.2f Newton iterations a step [%g]\n", nm[q], t / secs, e.R,
                   e.p->c.x.size(), st ? double(e.p->c.iters - it0) / st : -1.0, s * 0);
        }
        Rig rig; rig.inputVolts = 5.5; rig.prepare(rate, lv, 0.7, 0.4);
        double t0 = cpuNow(), s = 0; for (float v : x) s += rig.process(v);
        double t = cpuNow() - t0;
        printf("octaves + fuzz + phase, all on, one core: %.2f cores (%.1f s of take in %.2f s)  [%g]\n", t / secs, secs, t, s * 0);
        return 0;
    }
    fprintf(stderr, "usage: octtest threads take.wav [sec] [block] [default] | cost take.wav [sec]\n"); return 2;
}
