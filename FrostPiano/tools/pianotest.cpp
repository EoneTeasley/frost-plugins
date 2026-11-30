// FROST PIANO's engine test: nothing is played aloud. Every number is measured from what the engine renders.
//   pianotest            runs every check; exit 1 if one fails
// Each check that could pass by accident carries its control (the same measurement with the thing turned off).
#include "../src/piano.hpp"
#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <time.h>
#include <pthread.h>
#include <sys/qos.h>
// what a run costs is read as THIS THREAD'S CPU time, not the wall clock: on a Mac at load 20-30 (other sessions' builds)
// a wall-clock stopwatch counts the time the thread waited for a core and read 7 to 17% for a sound that costs 3
// (2026-11-25, review round 3). The thread's own time still counts the work, and still goes up if the code gets slower.
// And the test asks for the performance cores, as a host's audio thread gets them (main sets user-interactive QoS): on
// a busy Mac a plain thread is put on an efficiency core, where the same work takes two to three times the CPU time.
static double cpuNow() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + 1e-9 * t.tv_nsec; }

static int gOk = 0, gFail = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
    printf("%s %s", ok ? "ok  " : "FAIL", what);
    if (!std::isnan(a)) printf("  [%.4g", a), printf(std::isnan(b) ? "]" : " | %.4g]", b);
    printf("\n"); (ok ? gOk : gFail)++;
}
using Buf = std::vector<float>;
static void run(piano::Engine &e, Buf &L, Buf &R, double seconds, double sr) {
    long n = std::lround(seconds * sr); size_t at = L.size(); L.resize(at + n); R.resize(at + n);
    for (long p = 0; p < n; p += 208) e.process(L.data() + at + p, R.data() + at + p, (int)std::min(208L, n - p));
}
// the level (linear) of `hz` in x[from, from + len), through a Hann window
static double levelAt(const Buf &x, long from, long len, double hz, double sr) {
    double re = 0, im = 0, w = 2 * piano::kPi * hz / sr;
    for (long i = 0; i < len; i++) { double h = 0.5 - 0.5 * std::cos(2 * piano::kPi * i / (len - 1)), v = x[from + i] * h; re += v * std::cos(w * i); im += v * std::sin(w * i); }
    return 2 * std::sqrt(re * re + im * im) / (0.5 * len);
}
// the loudest pitch within `span` cents of `hz`, in cents from it (searched in quarter cents)
static double centsOff(const Buf &x, long from, long len, double hz, double sr, double span = 40) {
    double best = -1, at = 0;
    for (double c = -span; c <= span; c += 0.25) { double l = levelAt(x, from, len, hz * std::pow(2.0, c / 1200), sr); if (l > best) { best = l; at = c; } }
    return at;
}
static Buf mid(const Buf &L, const Buf &R) { Buf m(L.size()); for (size_t i = 0; i < m.size(); i++) m[i] = 0.5f * (L[i] + R[i]); return m; }
static void dry(piano::Engine &e) { e.knobs = piano::Knobs{}; e.knobs.room = 0; }
static int pianoCalled(const char *id) { for (int i = 0; i < piano::kNumPianos; i++) if (!strcmp(piano::kPianos[i].id, id)) return i; return -1; }
static double rmsDb(const Buf &L, const Buf &R, double from, double to, double sr) {
    double s = 0; long a = (long)(from * sr), b = std::min((long)L.size(), (long)(to * sr));
    for (long i = a; i < b; i++) s += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
    return 10 * std::log10(s / std::max(1L, b - a) + 1e-30);
}

int main() {
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);   // the cores a host's audio thread runs on (see cpuNow)
    const double sr = 48000;
    // ---- the list itself
    {
        std::set<std::string> ids; bool sane = true;
        for (int i = 0; i < piano::kNumPianos; i++) {
            const piano::Piano &p = piano::kPianos[i];
            ids.insert(p.id);
            const bool rings = p.recorded ? p.ringLow >= 0 && p.ringMid >= 0 && p.ringHigh >= 0 : p.ringLow > 0 && p.ringMid > 0 && p.ringHigh > 0;   // a recorded piano may keep its own ring (0)
            sane = sane && p.name[0] && p.about[0] && rings && (!p.recorded || p.map) && p.lowCut > 10 && p.highCut > p.lowCut && p.strike > 0.02f && p.strike < 0.5f;
            for (auto &b : p.band) sane = sane && b.hz > 20 && b.q > 0.1f && std::fabs(b.db) <= 24;
        }
        check((int)ids.size() == piano::kNumPianos, "every piano has its own id", (double)ids.size(), piano::kNumPianos);
        check(sane, "every piano's row is a piano (names, ring times, cuts, bands in range)");
        for (double rate : {44100.0, 48000.0, 96000.0}) for (int i = 0; i < piano::kNumPianos; i++) {
            piano::Engine e; e.prepare(rate, i); int good = 0;
            for (int k = piano::kLowKey; k <= piano::kHighKey; k++) good += e.keyPlan(k).ok;
            char what[96]; snprintf(what, sizeof what, "%s: all 88 keys can sound at %.0f Hz", piano::kPianos[i].id, rate);
            check(good == 88, what, good, 88);
        }
    }
    // ---- the RECORDED pianos: real notes from his sample library
    {
        const int plain = pianoCalled("living-room-upright"), ghost = pianoCalled("ghost-town-upright");
        check(plain >= 0 && ghost >= 0, "the list has the recorded upright as it was and as Ghost Town");
        piano::Engine r; r.prepare(sr, plain);
        const piano::Recorded *lib = r.recordings();
        check(lib && lib->why.empty() && r.state() == 0, "its recordings are on this Mac and were read (files, seconds)", lib ? lib->files : 0, lib ? lib->seconds : 0);
        if (lib && lib->why.empty()) {
            int covered = 0; for (int k = piano::kLowKey; k <= piano::kHighKey; k++) covered += lib->find(k, 40) && lib->find(k, 120);
            check(covered == 88, "all 88 keys have a soft and a hard recording to play", covered, 88);
            printf("     in its map but not used by this reader:"); for (auto &o : lib->skipped) printf(" %s", o.c_str()); printf("\n");
            // a real piano is only roughly in tune: within 12 cents is a tuned piano, and the control is a key played a semitone up
            dry(r); r.reset(); Buf L, R; r.noteOn(57, 100); run(r, L, R, 1.5, sr);
            double c = centsOff(mid(L, R), (long)(0.2 * sr), (long)(1.2 * sr), piano::keyHz(57), sr);
            r.reset(); Buf l2, r2; r.noteOn(58, 100); run(r, l2, r2, 1.5, sr);
            double semi = centsOff(mid(l2, r2), (long)(0.2 * sr), (long)(1.2 * sr), piano::keyHz(57), sr, 130);
            check(std::fabs(c) < 12 && std::fabs(semi - 100) < 12, "A3 plays at A3, and the key above it a semitone up (cents off A3, the next key's cents)", c, semi);
            // a soft blow and a hard one
            auto loud = [&](int vel) { dry(r); r.reset(); Buf a, b; r.noteOn(60, vel); run(r, a, b, 0.5, sr); return rmsDb(a, b, 0, 0.5, sr); };
            check(loud(120) - loud(40) > 8, "a hard blow is louder than a soft one (dB apart)", loud(120) - loud(40));
            // the damper, the pedal, the top keys
            auto fallen = [&](int key, bool pedal, bool letGo) { dry(r); r.reset(); Buf a, b; r.pedal(pedal); r.noteOn(key, 100); run(r, a, b, 0.3, sr); if (letGo) r.noteOff(key); run(r, a, b, 0.6, sr);
                return rmsDb(a, b, 0.2, 0.3, sr) - rmsDb(a, b, 0.8, 0.9, sr); };
            double let = fallen(60, false, true), held = fallen(60, true, true), top = fallen(96, false, true), topHeld = fallen(96, false, false);
            check(let > 45 && held < 25, "middle C let go is damped, and rings on with the pedal down (dB fallen, with the pedal)", let, held);
            check(std::fabs(top - topHeld) < 1, "C7 let go rings on as if held (dB fallen let go, held)", top, topHeld);
            // Ghost Town on the same upright: a bass key sits at its drift, and a note dies sooner than the recorded piano's
            piano::Engine g; g.prepare(sr, ghost); dry(g);
            // (its recorded half alone for this one: with its strings ringing under it the strings' own stiff overtone is read)
            piano::Piano half = piano::kPianos[ghost]; half.strings = 0; g.tryPiano(half);
            g.reset(); Buf gl, gr; g.noteOn(24, 100); run(g, gl, gr, 3.3, sr);
            g.setPiano(ghost);
            dry(r); r.reset(); Buf pl, pr; r.noteOn(24, 100); run(r, pl, pr, 3.3, sr);
            double want = (piano::wander(piano::kPianos[ghost].seed, 24, 0) * 2 - 1) * piano::kPianos[ghost].driftCents;
            // read on the note's 4th overtone (131 Hz): a real upright's lowest notes have next to no fundamental to read
            double got = centsOff(mid(gl, gr), (long)(0.2 * sr), (long)(3.0 * sr), 4 * piano::keyHz(24), sr) - centsOff(mid(pl, pr), (long)(0.2 * sr), (long)(3.0 * sr), 4 * piano::keyHz(24), sr);
            check(std::fabs(got - want) < 1.5 && std::fabs(want) > 0.5, "Ghost Town Upright: C1 is moved from the recorded piano's by its own drift (measured, the row's cents)", got, want);
            // its ring and its dampers are read BEFORE its squeeze: a squeezed note is turned up as it dies (that is the
            // squeeze), so through it middle C reads 6 s where the row's strings ring 3.2
            piano::Piano unsqueezed = piano::kPianos[ghost]; unsqueezed.squeeze = 0; g.tryPiano(unsqueezed);
            auto t60 = [&](piano::Engine &e2) { dry(e2); e2.knobs.outOfTune = 0; e2.reset(); Buf a, b; e2.noteOn(60, 100); run(e2, a, b, 1.6, sr); return 60 * 1.0 / (rmsDb(a, b, 0.3, 0.5, sr) - rmsDb(a, b, 1.3, 1.5, sr)); };
            double gt = t60(g), pt = t60(r);
            double ghostLet = [&] { dry(g); g.reset(); Buf a, b; g.noteOn(60, 100); run(g, a, b, 0.3, sr); g.noteOff(60); run(g, a, b, 0.6, sr); return rmsDb(a, b, 0.2, 0.3, sr) - rmsDb(a, b, 0.8, 0.9, sr); }();
            check(ghostLet < 20 && ghostLet > 4, "Ghost Town Upright: a let-go middle C rings on, its dampers barely work (dB fallen 0.5 s later, the sound upright's)", ghostLet, let);
            check(gt < pt && gt > 0.6 * piano::kPianos[ghost].ringMid && gt < 1.4 * piano::kPianos[ghost].ringMid, "Ghost Town Upright: middle C dies in about the row's time, sooner than the recorded piano (seconds, the recorded piano's)", gt, pt);
            { g.setPiano(ghost); dry(g); g.reset(); Buf a, b; g.noteOn(60, 100); run(g, a, b, 1.6, sr);
              double squeezed = 60 * 1.0 / (rmsDb(a, b, 0.3, 0.5, sr) - rmsDb(a, b, 1.3, 1.5, sr));
              check(squeezed > 1.3 * gt, "control: as it is, squeezed, the same note holds longer (seconds, unsqueezed)", squeezed, gt); }
            // the same every time
            auto song = [&](Buf &a, Buf &b) { g.knobs = piano::Knobs{}; g.reset(); for (int k : {36, 48, 55, 60, 63, 67, 72, 84}) { g.noteOn(k, 90); run(g, a, b, 0.1, sr); if (k % 2) g.noteOff(k); } run(g, a, b, 0.6, sr); };
            Buf a, ar, b, br; song(a, ar); song(b, br);
            check(a.size() == b.size() && !memcmp(a.data(), b.data(), a.size() * sizeof(float)) && !memcmp(ar.data(), br.data(), ar.size() * sizeof(float)), "reset(): the same notes render the same samples twice");
            // what it costs: 30 keys ringing, three copies each
            // (the least of three runs, as the Clavinet's: a stopwatch on a busy Mac reads high; one run read 6.7 to 13.8%)
            double share = 1e9;
            for (int go = 0; go < 3; go++) {
                g.knobs = piano::Knobs{}; g.reset(); g.pedal(true);
                Buf cl(208), cr(208); long blocks = (long)(10 * sr / 208);
                const double t0 = cpuNow();
                for (long blk = 0; blk < blocks; blk++) { if (blk % 300 == 0) for (int i = 0; i < 30; i++) g.noteOn(40 + i * 2, 100); g.process(cl.data(), cr.data(), 208); }
                share = std::min(share, 100 * (cpuNow() - t0) / (blocks * 208 / sr));
            }
            check(share < 6, "Ghost Town (recordings and strings together), 30 keys ringing: percent of one core (the least of three)", share);
        }
        // the control: a Mac without the recordings says so and stays silent
        setenv("FROST_PIANO_SAMPLES", "/nowhere-at-all", 1);
        piano::Engine none; none.prepare(sr, plain); Buf L, R; none.noteOn(60, 100); run(none, L, R, 0.2, sr);
        double peak = 0; for (float v : L) peak = std::max(peak, (double)std::fabs(v));
        check(none.state() == 2 && peak == 0, "control: without its recordings a recorded piano says they are not on this Mac and is silent (state, peak)", none.state(), peak);
        // asked again (a second plugin, a second piano on the same pack), a missing folder answers with the SAME library:
        // an engine holds a plain pointer to the first, so it must never be freed (it was, until 2026-11-25)
        { const piano::Recorded *one = piano::recordedIn(piano::kPianos[plain].recorded, piano::kPianos[plain].map);
          const piano::Recorded *two = piano::recordedIn(piano::kPianos[ghost].recorded, piano::kPianos[ghost].map);
          check(one && one == two && one == none.recordings() && !one->why.empty(), "a missing pack asked for again is the same library the engine already holds, with its reason in words"); }
        // THE SHOP COPY: the same Mac, but the plugin carries the pack (bundledRoot). Here the "bundle" is his sample
        // library standing in for Contents/Resources/samples; the control is the check above, the same Mac with no bundle.
        unsetenv("FROST_PIANO_SAMPLES"); const std::string library = piano::sampleRoot();
        setenv("FROST_PIANO_SAMPLES", "/nowhere-at-all", 1);
        piano::bundledRoot() = library;
        piano::Engine own; own.prepare(sr, plain); Buf ol, orr; own.noteOn(60, 100); run(own, ol, orr, 0.2, sr);
        double ownPeak = 0; for (float v : ol) ownPeak = std::max(ownPeak, (double)std::fabs(v));
        check(own.state() == 0 && ownPeak > 0.01 && own.recordings() && own.recordings()->folder.rfind(library, 0) == 0,
              "a Mac without the sample library plays the copy the plugin carries (state, peak)", own.state(), ownPeak);
        piano::bundledRoot().clear();
        unsetenv("FROST_PIANO_SAMPLES");
        // a map names .wav and the shop copy carries .m4a: the .m4a is asked for only after the .wav is not there
        {
            static std::vector<std::string> asked; asked.clear();
            const piano::FileReader before = piano::fileReader();
            piano::fileReader() = [](const std::string &p, std::vector<std::vector<float>> &c, double &rate) {
                asked.push_back(p); if (p.size() < 4 || p.compare(p.size() - 4, 4, ".m4a")) return false;
                c.assign(2, std::vector<float>(8, 0.25f)); rate = 44100; return true; };
            std::vector<std::vector<float>> sides; double rate = 0;
            const bool got = piano::readTake("/pack/samples/C4vH.wav", sides, rate);
            const bool order = asked.size() == 2 && asked[0] == "/pack/samples/C4vH.wav" && asked[1] == "/pack/samples/C4vH.m4a";
            asked.clear(); sides.clear();
            const bool other = piano::readTake("/pack/samples/C4vH.flac", sides, rate);   // the control: no .m4a stands in for anything but a .wav
            check(got && order && sides.empty() && !other && asked.size() == 1, "a recording the map calls .wav is read from its .m4a when the .wav is not there, and only then (files asked for a missing .flac: 1)", (double)got, (double)asked.size());
            piano::fileReader() = before;
        }
    }
    // ---- the ORGANS (src/organ.hpp): tone wheels that always turn, drawbars, percussion, a Leslie
    {
        const int onions = pianoCalled("green-onions-organ"), soul = pianoCalled("soul-organ");
        check(onions >= 0 && soul >= 0 && piano::kPianos[onions].organ && piano::kPianos[soul].organ, "the list has the Green Onions organ and the B-3 with its Leslie");
        if (onions >= 0 && soul >= 0) {
            piano::Engine o; o.prepare(sr, onions);
            // a plain organ to measure on: its case flat, no drive, no room
            static piano::Registration reg = {};
            piano::Piano flat = piano::kPianos[onions]; flat.drive = 0; flat.lowCut = 15; flat.highCut = 20000; flat.organ = &reg;
            for (auto &b : flat.band) b.db = 0;
            auto with = [&](std::initializer_list<int> bars, int perc = 0) { int i = 0; for (int b : bars) reg.bars[i++] = (unsigned char)b; while (i < 9) reg.bars[i++] = 0; reg.perc = perc; reg.percSoft = false; reg.percFast = true; reg.click = 0; reg.leslie = 0; o.tryPiano(flat); dry(o); o.reset(); };
            auto hold = [&](std::initializer_list<int> keys, double secs, Buf &L, Buf &R) { for (int k : keys) o.noteOn(k, 100); run(o, L, R, secs, sr); };
            // in tune by its gears: A3 is exactly 220 Hz (A's gears are 88:64), middle C sits at the C gears' 261.54 Hz
            with({0, 0, 8});
            Buf L, R; hold({57}, 1.2, L, R);
            double a3 = centsOff(mid(L, R), (long)(0.1 * sr), (long)sr, organ::wheelHz(34), sr);
            with({0, 0, 8}); Buf l2, r2; hold({60}, 1.2, l2, r2);
            double c4 = centsOff(mid(l2, r2), (long)(0.1 * sr), (long)sr, organ::wheelHz(37), sr), c4eq = 1200 * std::log2(organ::wheelHz(37) / piano::keyHz(60));
            with({0, 0, 8}); Buf l3, r3; hold({61}, 1.2, l3, r3);
            double up = centsOff(mid(l3, r3), (long)(0.1 * sr), (long)sr, organ::wheelHz(37), sr, 130);
            check(std::fabs(organ::wheelHz(34) - 220) < 1e-9 && std::fabs(a3) <= 0.5 && std::fabs(c4) <= 0.5, "8' alone: A3 is its wheel, exactly 220 Hz, and middle C its own wheel (cents off each wheel)", a3, c4);
            check(std::fabs(c4eq) > 0.3 && std::fabs(c4eq) < 2, "middle C's wheel is off equal temperament as a real Hammond's is (cents)", c4eq);
            check(std::fabs(up - 100) < 3, "control: the key above sounds a semitone up (cents from middle C's wheel)", up);
            // the drawbars: 6 8 8 8 on middle C, each footage's wheel at its own level (every step 3 dB)
            with({6, 8, 8, 8}); Buf dl, dr; hold({60}, 1.0, dl, dr); Buf dm = mid(dl, dr);
            auto lev = [&](const Buf &m, int wheel) { return 20 * std::log10(levelAt(m, (long)(0.2 * sr), (long)(0.7 * sr), organ::wheelHz(wheel), sr) + 1e-12); };
            const double l16 = lev(dm, 25), l513 = lev(dm, 44), l8 = lev(dm, 37), l4 = lev(dm, 49), l223 = lev(dm, 56);
            check(std::fabs(l16 - l8 + 6) < 1 && std::fabs(l513 - l8) < 1 && std::fabs(l4 - l8) < 1, "6 8 8 8: the 16' 6 dB under the 8', the 5 1/3' and the 4' level with it (16', 5 1/3', 4' dB from the 8')", l16 - l8, l4 - l8);
            // (pushed in, the 2 2/3' wheel's pitch is not silent: it is G5, and the 16' and 8' wheels' own small 2nd and 3rd
            // harmonics land within a cent of it)
            with({6, 8, 8, 8, 8}); Buf el, er; hold({60}, 1.0, el, er); const double out223 = lev(mid(el, er), 56) - lev(mid(el, er), 37);
            check(std::fabs(out223) < 1 && out223 - (l223 - l8) > 25, "control: the 2 2/3' drawbar pulled out to 8 is level with the 8', and 25 dB over where it is pushed in (dB from the 8', out and in)", out223, l223 - l8);
            // the wheels always turn: two keys an octave apart share a wheel, and its level ADDS (two separate notes would
            // add as power, +3 dB, and wander)
            with({0, 0, 8, 8}); Buf al, ar; hold({60}, 0.8, al, ar); const double one = levelAt(mid(al, ar), (long)(0.2 * sr), (long)(0.5 * sr), organ::wheelHz(49), sr);
            with({0, 0, 8, 8}); Buf bl2, br2; hold({72}, 0.8, bl2, br2); const double other = levelAt(mid(bl2, br2), (long)(0.2 * sr), (long)(0.5 * sr), organ::wheelHz(49), sr);
            with({0, 0, 8, 8}); Buf cl2, cr2; hold({60, 72}, 0.8, cl2, cr2); const double both = levelAt(mid(cl2, cr2), (long)(0.2 * sr), (long)(0.5 * sr), organ::wheelHz(49), sr);
            check(std::fabs(20 * std::log10(both / (one + other))) < 0.3, "C4's 4' and C5's 8' are ONE wheel: together they add in phase (dB from in-phase sum, from a power sum)", 20 * std::log10(both / (one + other)), 20 * std::log10(both / std::sqrt(one * one + other * other)));
            // it holds while the key is down, and stops when it comes up (no room)
            with({6, 8, 8, 8}); Buf hl, hr; hold({60}, 3.0, hl, hr); o.noteOff(60); run(o, hl, hr, 0.5, sr);
            const double early = rmsDb(hl, hr, 0.4, 0.6, sr), late = rmsDb(hl, hr, 2.7, 2.9, sr), after = rmsDb(hl, hr, 3.1, 3.3, sr);
            check(std::fabs(early - late) < 0.5, "a held key does not die: its level at 2.8 s against 0.5 s (dB)", late - early);
            check(late - after > 80 && o.voicesPlaying() == 0, "let go, it stops within 0.1 s and frees its key (dB fallen, keys sounding)", late - after, o.voicesPlaying());
            { with({6, 8, 8, 8}); Buf pl, pr; o.pedal(true); hold({60}, 0.5, pl, pr); o.noteOff(60); run(o, pl, pr, 0.5, sr);
              const double kept = rmsDb(pl, pr, 0.8, 1.0, sr) - rmsDb(pl, pr, 0.3, 0.5, sr); o.pedal(false); run(o, pl, pr, 0.3, sr);
              check(std::fabs(kept) < 0.5 && rmsDb(pl, pr, 1.2, 1.3, sr) < -120, "with the pedal down a let-go key holds; the pedal up stops it (dB held, level after, dBFS)", kept, rmsDb(pl, pr, 1.2, 1.3, sr)); }
            // no velocity on a Hammond
            auto rms = [&](int vel) { with({6, 8, 8, 8}); Buf a, b; o.noteOn(60, vel); run(o, a, b, 0.5, sr); return rmsDb(a, b, 0, 0.5, sr); };
            check(std::fabs(rms(127) - rms(20)) < 0.01, "velocity changes nothing (dB between 127 and 20)", rms(127) - rms(20));
            // percussion: the third harmonic struck and dying, and only when no other key is held
            // (read against the same keys with percussion off: the 5 1/3' and 8' wheels' own harmonics sit on its pitch)
            auto at784 = [&](const Buf &m, double from) { return 20 * std::log10(levelAt(m, (long)(from * sr), (long)(0.1 * sr), organ::wheelHz(56), sr) + 1e-12); };
            with({8, 8, 8}, 3); Buf ql, qr; hold({60}, 1.2, ql, qr); Buf qm = mid(ql, qr);
            with({8, 8, 8}, 0); Buf nl, nr; hold({60}, 1.2, nl, nr); Buf nm = mid(nl, nr);
            const double struck = at784(qm, 0) - at784(nm, 0), gone = at784(qm, 1.0) - at784(nm, 1.0);
            check(struck > 25 && std::fabs(gone) < 3, "percussion (third, fast): middle C's 2 2/3' wheel struck, and back to the drawbars' own level a second later (dB over percussion off, then and at 1 s)", struck, gone);
            with({8, 8, 8}, 3); Buf gl, gr; hold({60}, 0.6, gl, gr); o.noteOn(64, 100); run(o, gl, gr, 0.2, sr); Buf gm = mid(gl, gr);
            const double legato = 20 * std::log10(levelAt(gm, (long)(0.6 * sr), (long)(0.1 * sr), organ::wheelHz(64 - 23 + 19), sr) + 1e-12);
            with({8, 8, 8}, 3); Buf fl, fr; hold({64}, 0.2, fl, fr); Buf fm = mid(fl, fr);
            const double alone = 20 * std::log10(levelAt(fm, 0, (long)(0.1 * sr), organ::wheelHz(64 - 23 + 19), sr) + 1e-12);
            check(alone - legato > 30, "single trigger: E4 played over a held C4 is not struck; E4 alone is (dB more alone)", alone - legato);
            // the click: Hammer at -1 takes the noise burst away (the contacts' own start stays)
            auto hiss = [&](float hammer) { reg.click = 1; o.tryPiano(flat); dry(o); o.knobs.hammer = hammer; o.reset(); o.noteOn(60, 100); Buf a, b; run(o, a, b, 0.02, sr);
                Buf m = mid(a, b); frost::Biquad h1, h2; h1.highpass(6000, 0.54, sr); h2.highpass(6000, 1.31, sr); double s = 0; for (float v : m) { double y = h2.run(h1.run(v)); s += y * y; } return 10 * std::log10(s + 1e-30); };
            check(hiss(1) - hiss(-1) > 10, "key click: above 6 kHz in the first 20 ms, Hammer +1 over Hammer -1 (dB)", hiss(1) - hiss(-1));
            // the Leslie: the B-3 row on slow, then the mod wheel up; the swirl's rate read off the level's wobble
            auto swirl = [&](int index, int wheel, double &depth) {
                piano::Engine s2; s2.prepare(sr, index); dry(s2); s2.reset(); if (wheel >= 0) s2.modWheel(wheel);
                Buf a, b; s2.noteOn(72, 100); run(s2, a, b, 6.0, sr);
                const long hop = (long)(0.02 * sr); Buf env; for (long i = (long)(3.0 * sr); i + hop < (long)a.size(); i += hop) { double e2 = 0; for (long j = 0; j < hop; j++) e2 += (double)a[i + j] * a[i + j]; env.push_back((float)std::sqrt(e2 / hop)); }
                double mean = 0; for (float v : env) mean += v; mean /= env.size(); double var = 0; for (float &v : env) { v -= (float)mean; var += (double)v * v; }
                depth = 20 * std::log10((std::sqrt(var / env.size()) + 1e-12) / (mean + 1e-12));
                double best = 0, at = 0; for (double hz = 0.3; hz <= 10; hz += 0.05) { double l = levelAt(env, 0, (long)env.size(), hz, 50); if (l > best) { best = l; at = hz; } } return at; };
            double dSlow, dFast, dNone;
            const double slow = swirl(soul, -1, dSlow), fast = swirl(soul, 127, dFast); swirl(onions, -1, dNone);
            check(slow < 1.6 && fast > 4.5 && fast < 8, "B-3 and Leslie: its swirl on slow, and on fast with the mod wheel up (Hz)", slow, fast);
            check(dSlow > -20 && dNone < dSlow - 15, "control: the Green Onions organ has no Leslie: no swirl (wobble dB of its level, the Leslie's)", dNone, dSlow);
            // every key sounds, A0 to C8 (wheels past the generator's ends fold back an octave)
            int sound = 0; for (int k = piano::kLowKey; k <= piano::kHighKey; k++) { piano::Engine k2; k2.prepare(sr, onions); dry(k2); k2.reset(); k2.noteOn(k, 100); Buf a, b; run(k2, a, b, 0.1, sr); sound += rmsDb(a, b, 0.05, 0.1, sr) > -60; }
            check(sound == 88, "Green Onions organ: all 88 keys sound (keys)", sound, 88);
            // the same every time
            for (int index : {onions, soul}) {
                piano::Engine s3; s3.prepare(sr, index);
                auto song = [&](Buf &a, Buf &b) { s3.knobs = piano::Knobs{}; s3.reset(); for (int k : {41, 53, 56, 60, 65, 68, 72}) { s3.noteOn(k, 90); run(s3, a, b, 0.13, sr); if (k % 2) s3.noteOff(k); } s3.modWheel(100); run(s3, a, b, 0.8, sr); };
                Buf a, ar, b, br; song(a, ar); song(b, br);
                char what[120]; snprintf(what, sizeof what, "%s: reset(), the same notes render the same samples twice (Leslie and room on)", piano::kPianos[index].id);
                check(a.size() == b.size() && !memcmp(a.data(), b.data(), a.size() * sizeof(float)) && !memcmp(ar.data(), br.data(), ar.size() * sizeof(float)), what);
            }
            // what it costs: ten keys held on the B-3 through its Leslie
            { piano::Engine c; c.prepare(sr, soul); double share = 1e9;
              for (int go = 0; go < 3; go++) {   // the least of three runs
                  c.knobs = piano::Knobs{}; c.reset(); for (int i = 0; i < 10; i++) c.noteOn(48 + i * 3, 100);
                  Buf cl(208), cr(208); long blocks = (long)(10 * sr / 208);
                  const double t0 = cpuNow(); for (long blk = 0; blk < blocks; blk++) c.process(cl.data(), cr.data(), 208);
                  share = std::min(share, 100 * (cpuNow() - t0) / (blocks * 208 / sr));
              }
              check(share < 3, "B-3 and Leslie, ten keys held: percent of one core (the least of three)", share); }
        }
    }
    // ---- the CLAVINET (src/clav.hpp): one string a key struck and fretted by its tangent, two pickups, yarn, a second take
    // Every check here has a build that puts its defect back and must fail it: -DCLAV_TUNE_CONTROL, -DCLAV_STALE_RESET_CONTROL,
    // -DCLAV_NO_YARN_CONTROL, -DCLAV_FLAT_TOUCH_CONTROL, -DCLAV_ONE_TAP_CONTROL, -DCLAV_SNAP_CONTROL (README "Build and check").
    {
        const int mine = pianoCalled("maybe-your-baby-clav");
        check(mine >= 0 && piano::kPianos[mine].clav, "the list has the Maybe Your Baby Clavinet");
        if (mine >= 0 && piano::kPianos[mine].clav) {
            piano::Engine c; c.prepare(sr, mine);
            // a plain Clavinet to measure on: one pickup a quarter of the way along, every rocker down, one take, in the
            // middle, its case flat, no drive, no room
            static piano::Clavinet cl;
            piano::Piano flat = piano::kPianos[mine]; flat.drive = 0; flat.lowCut = 15; flat.highCut = 20000; flat.roomMix = 0; flat.squeeze = 0; flat.trimDb = 0; flat.clav = &cl;
            for (auto &b : flat.band) b.db = 0;
            auto plain = [&]() { cl = piano::Clavinet{0.25f, 0.4f, 1, 0, 1, 1, 1, 1, 0.6f, 0, 6, 1.5f, 0.5f, 0, 70, 0, 12, 0, -99, 0, 0, 0}; c.tryPiano(flat); dry(c); c.reset(); };
            auto hold = [&](int key, int vel, double secs, Buf &L, Buf &R) { c.noteOn(key, vel); run(c, L, R, secs, sr); };
            // in tune: every one of its sixty keys, F1 to E6, and the keys a MIDI keyboard has beyond them
            { double worst = 0; int worstKey = 0, sound = 0;
              for (int key = clav::kLowest; key <= clav::kHighest; key++) {
                  // (the note itself, over a second for the bass keys: the loop is cut to the note's own pitch, and its
                  // low-pass lets the overtones of the top keys run a few cents sharp, as a short stiff string's do)
                  const double secs = key < 48 ? 1.3 : 0.7;
                  plain(); cl.ringLow = cl.ringHigh = 8; Buf L, R; hold(key, 100, secs, L, R); sound += rmsDb(L, R, 0.05, 0.3, sr) > -70;
                  const double off = centsOff(mid(L, R), (long)(0.1 * sr), (long)((secs - 0.15) * sr), piano::keyHz(key), sr, 30);
                  if (std::fabs(off) > std::fabs(worst)) { worst = off; worstKey = key; }
              }
              check(std::fabs(worst) <= 1.5, "Clavinet: all 88 keys within 1.5 cents of true (worst, its key)", worst, worstKey);
              check(sound == 88, "Clavinet: all 88 keys sound (keys)", sound, 88);
              plain(); Buf L, R; hold(58, 100, 0.7, L, R);
              const double up = centsOff(mid(L, R), (long)(0.1 * sr), (long)(0.55 * sr), piano::keyHz(57), sr, 130);
              check(std::fabs(up - 100) < 2, "control: the key above A3 sounds a semitone up (cents from A3)", up); }
            // the pickup: a quarter of the way along it cannot hear the 4th harmonic; moved to a third, it hears the 4th and not the 3rd
            { auto harm = [&](float place, int n) { plain(); cl.placeA = place; Buf L, R; hold(45, 100, 0.6, L, R); return 20 * std::log10(levelAt(mid(L, R), (long)(0.1 * sr), (long)(0.4 * sr), n * piano::keyHz(45), sr) + 1e-12); };
              const double q3 = harm(0.25f, 3), q4 = harm(0.25f, 4), t3 = harm(1 / 3.0f, 3), t4 = harm(1 / 3.0f, 4);
              check(q3 - q4 > 25 && t4 - t3 > 25, "a pickup a quarter along the string is deaf to its 4th harmonic, a third along to its 3rd (dB under the harmonic beside it)", q3 - q4, t4 - t3);
              // two pickups: in phase and out of phase are different sounds (the 2nd harmonic's level against the 5th's)
              auto pair = [&](float levelB) { plain(); cl.placeA = 0.12f; cl.placeB = 0.31f; cl.levelB = levelB; Buf L, R; hold(45, 100, 0.6, L, R); Buf m = mid(L, R);
                                              return 20 * std::log10(levelAt(m, (long)(0.1 * sr), (long)(0.4 * sr), 2 * piano::keyHz(45), sr) / (levelAt(m, (long)(0.1 * sr), (long)(0.4 * sr), 5 * piano::keyHz(45), sr) + 1e-12) + 1e-12); };
              const double in = pair(1), out = pair(-1);
              check(std::fabs(in - out) > 6, "both pickups in phase and out of phase are different sounds (2nd harmonic over 5th, dB: in phase, out of phase)", in, out); }
            // held, a note rings for the row's time; let go, the yarn stops it; the pedal holds it
            { plain(); cl.ringLow = 6; cl.ringHigh = 1.5f; Buf L, R; hold(29, 100, 3.0, L, R); const double lowT = 60 * 2.0 / std::max(1e-6, rmsDb(L, R, 0.4, 0.6, sr) - rmsDb(L, R, 2.4, 2.6, sr));
              plain(); Buf hl, hr; hold(88, 100, 1.0, hl, hr); const double highT = 60 * 0.5 / std::max(1e-6, rmsDb(hl, hr, 0.1, 0.2, sr) - rmsDb(hl, hr, 0.6, 0.7, sr));
              check(lowT > 0.7 * 6 && lowT < 1.3 * 6 && highT > 0.7 * 1.5 && highT < 1.3 * 1.5, "held, F1 falls 60 dB in about the row's 6 s and E6 in about its 1.5 s (seconds)", lowT, highT);
              plain(); Buf a, ar; hold(48, 100, 0.8, a, ar); c.noteOff(48); run(c, a, ar, 0.3, sr);
              const double let = rmsDb(a, ar, 0.7, 0.8, sr) - rmsDb(a, ar, 0.95, 1.0, sr);
              plain(); Buf b, br; hold(48, 100, 1.1, b, br); const double held = rmsDb(b, br, 0.7, 0.8, sr) - rmsDb(b, br, 0.95, 1.0, sr);
              check(let > 40 && held < 6, "C3 let go: the yarn stops it (dB fallen 0.15 to 0.2 s later; the same key still held)", let, held);
              plain(); Buf p1, p2; c.pedal(true); hold(48, 100, 0.8, p1, p2); c.noteOff(48); run(c, p1, p2, 0.3, sr); const double kept = rmsDb(p1, p2, 0.7, 0.8, sr) - rmsDb(p1, p2, 0.95, 1.0, sr);
              c.pedal(false); run(c, p1, p2, 0.6, sr);
              check(kept < 6 && rmsDb(p1, p2, 1.5, 1.7, sr) < -100 && c.voicesPlaying() == 0, "with the pedal down a let-go key rings on; the pedal up stops it and frees the key (dB fallen held, level after, keys sounding)", kept, rmsDb(p1, p2, 1.5, 1.7, sr));
              plain(); cl.mute = 1; Buf m1, m2; hold(48, 100, 0.5, m1, m2); plain(); Buf o1, o2; hold(48, 100, 0.5, o1, o2);
              check(rmsDb(o1, o2, 0.3, 0.4, sr) - rmsDb(m1, m2, 0.3, 0.4, sr) > 20, "the mute slider full on: a held C3 is a short pluck (dB under the unmuted note 0.3 s in)", rmsDb(o1, o2, 0.3, 0.4, sr) - rmsDb(m1, m2, 0.3, 0.4, sr)); }
            // letting go makes no click: a dull held note (soft tip, a top that has died) let go at sixteen moments spread
            // over one turn of its wave (a Clavinet's wave is a pulse a turn and near nothing between: let go between two
            // pulses, even a string emptied in one sample shows no corner, and the first form of this check passed its own
            // control). At each: the sharpest corner in the 4 ms after the key goes up (the largest second difference, a
            // single sample out of line) against the sharpest in the 20 ms before. The worst of the sixteen is the reading.
            { double worst = -1e9;
              for (int k = 0; k < 16; k++) {
                  plain(); cl.tip = 0; cl.topRing = 0.1f; Buf L, R; const long at = (long)(0.9 * sr) + k * 23; hold(48, 60, at / sr, L, R); c.noteOff(48); run(c, L, R, 0.1, sr); Buf m = mid(L, R);
                  auto corner = [&](long from, long to) { double most = 0; for (long i = from; i < to; i++) most = std::max(most, (double)std::fabs(m[i] - 2 * m[i - 1] + m[i - 2])); return most; };
                  worst = std::max(worst, 20 * std::log10((corner(at, at + (long)(0.004 * sr)) + 1e-12) / (corner(at - (long)(0.02 * sr), at) + 1e-12)));
              }
              check(worst < 12, "letting go makes no click, at any of 16 moments in the wave (the sharpest corner in the 4 ms after, dB over the sharpest in the 20 ms before)", worst); }
            // velocity: a harder key is louder and brighter (a shorter strike)
            { auto read = [&](int vel, double &level, double &bright) { plain(); Buf L, R; hold(45, vel, 0.4, L, R); Buf m = mid(L, R); level = rmsDb(L, R, 0.02, 0.3, sr);
                                                                          bright = 20 * std::log10(levelAt(m, (long)(0.02 * sr), (long)(0.25 * sr), 38 * piano::keyHz(45), sr) / (levelAt(m, (long)(0.02 * sr), (long)(0.25 * sr), 2 * piano::keyHz(45), sr) + 1e-12) + 1e-12); };
              double lh, bh, ls, bs; read(127, lh, bh); read(40, ls, bs);
              check(lh - ls > 8 && bh - bs > 3, "a hard key is louder and brighter than a soft one (dB louder; dB more of its 38th harmonic against its 2nd)", lh - ls, bh - bs); }
            // the second take: two strings a few cents apart beat; one take does not, nor does Out of tune at 0
            { auto swing = [&](float db, float knob) { plain(); cl.ringLow = cl.ringHigh = 30; cl.secondDb = db; cl.secondCents = 12; c.knobs.outOfTune = knob; Buf L, R; hold(57, 100, 1.6, L, R); Buf m = mid(L, R); double lo = 1e9, hi = -1e9;
                                                       // (a ring of 30 s: the note barely falls in the second and a half that is read)
                                                       for (double t = 0.1; t < 1.4; t += 0.05) { const double v = 20 * std::log10(levelAt(m, (long)(t * sr), (long)(0.1 * sr), 2 * piano::keyHz(57), sr) + 1e-12); lo = std::min(lo, v); hi = std::max(hi, v); }
                                                       return hi - lo; };
              const double two = swing(-3, 1), one = swing(-99, 1), unison = swing(-3, 0);
              check(two > 6 && one < 4 && unison < 4, "the second take beats against the first; one take, or Out of tune at 0, does not (dB of swing: two takes, one take)", two, one);
              printf("     in unison (Out of tune at 0): %.2f dB of swing\n", unison); }
            // the two sides: the body right and the bite left when the row parts them, the middle when it does not
            { auto side = [&](float depth, int n) { plain(); cl.splitHz = 1200; cl.splitUs = 83; cl.splitDepth = depth; Buf L, R; hold(45, 100, 0.5, L, R);
                                                     return 20 * std::log10(levelAt(L, (long)(0.05 * sr), (long)(0.4 * sr), n * piano::keyHz(45), sr) / (levelAt(R, (long)(0.05 * sr), (long)(0.4 * sr), n * piano::keyHz(45), sr) + 1e-12) + 1e-12); };
              const double body = side(1, 2), bite = side(1, 38), none = side(0, 2);
              check(body < -10 && bite > 6 && std::fabs(none) < 0.01, "parted, the 2nd harmonic of A2 sits right and its 38th left; unparted both sides are the same (left over right, dB)", body, bite); (void)none; }
            // the same every time (the second take's dice included), as the row itself with its room
            { piano::Engine s3; s3.prepare(sr, mine);
              auto song = [&](Buf &a, Buf &b) { s3.knobs = piano::Knobs{}; s3.reset(); for (int k : {41, 53, 56, 60, 65, 68, 72}) { s3.noteOn(k, 90); run(s3, a, b, 0.13, sr); if (k % 2) s3.noteOff(k); } run(s3, a, b, 0.8, sr); };
              Buf a, ar, b, br; song(a, ar); song(b, br);
              check(a.size() == b.size() && !memcmp(a.data(), b.data(), a.size() * sizeof(float)) && !memcmp(ar.data(), br.data(), ar.size() * sizeof(float)), "maybe-your-baby-clav: reset(), the same notes render the same samples twice (second take and room on)");
              bool finite = true; for (float v : a) finite = finite && std::isfinite(v);
              check(finite, "maybe-your-baby-clav: every sample is a number"); }
            // ---- THE TABS AND THE MUTE SLIDER (his pick 2026-11-25, "Make them work"; src/pianos.hpp withTabs). Their failing
            // control: -DCLAV_TABS_DEAD_CONTROL (the tabs and the slider do nothing)
            { const float none[piano::kTabs] = {0, 0, 0, 0, 0, 0};
              const piano::Clavinet same = piano::withTabs(*piano::kPianos[mine].clav, none, 0);
              check(!memcmp(&same, piano::kPianos[mine].clav, sizeof same), "every tab where the sound has it and the slider at 0: the Clavinet is exactly its row (the fitted sound; an older project opens the same)");
              // energy in a stretch of harmonics of A2 (110 Hz): many, so a pickup's deaf ones do not decide it
              auto band = [&](const Buf &m, double from, double to, int n0, int n1) { double e = 0; for (int n = n0; n <= n1; n++) { const double v = levelAt(m, (long)(from * sr), (long)((to - from) * sr), n * piano::keyHz(45), sr); e += v * v; } return 10 * std::log10(e + 1e-24); };
              // a tone tab, flipped WHILE the note is held (the tabs are read every block, not only at a new key): the band it
              // speaks for falls in the second half against the same note left alone; the far band stays
              auto flipMid = [&](int tab, int n0, int n1, int f0, int f1, double &near, double &far) {
                  Buf a, ar, b, br;
                  plain(); hold(45, 100, 0.4, a, ar); run(c, a, ar, 0.4, sr);
                  plain(); hold(45, 100, 0.4, b, br); c.knobs.clavFlip[tab] = 1; run(c, b, br, 0.4, sr);
                  near = band(mid(a, ar), 0.5, 0.75, n0, n1) - band(mid(b, br), 0.5, 0.75, n0, n1);
                  far = std::fabs(band(mid(a, ar), 0.5, 0.75, f0, f1) - band(mid(b, br), 0.5, 0.75, f0, f1)); };
              double bn, bf, sn, sf2;
              flipMid(piano::kTabBrilliant, 70, 100, 2, 4, bn, bf);   // 7.7-11 kHz against 220-440 Hz
              flipMid(piano::kTabSoft, 1, 3, 30, 40, sn, sf2);         // 110-330 Hz against 3.3-4.4 kHz
              check(bn > 2 && bf < 1, "the Brilliant tab flipped up while a key is held takes away the top (gently: the bands part at first order) (dB less at 7.7-11 kHz; dB change at 220-440 Hz)", bn, bf);
              check(sn > 4 && sf2 < 1.5, "the Soft tab flipped up takes away the bottom (dB less at 110-330 Hz; dB change at 3.3-4.4 kHz)", sn, sf2);
              // the test row has every tone tab down: Treble flipped up takes 1.9-5 kHz away, Medium flipped up 0.44-1.8 kHz
              double tn, tf, mn, mf;
              flipMid(piano::kTabTreble, 17, 45, 1, 2, tn, tf);    // 1.9-5 kHz against 110-220 Hz
              flipMid(piano::kTabMedium, 4, 16, 70, 100, mn, mf);  // 0.44-1.8 kHz against 7.7-11 kHz
              check(tn > 2 && tf < 1.5, "the Treble tab flipped up while a key is held takes away the upper middle (dB less at 1.9-5 kHz; dB change at 110-220 Hz)", tn, tf);
              check(mn > 6 && mf < 3, "the Medium tab flipped up while a key is held takes the middle away (dB less at 0.44-1.8 kHz; dB change at 7.7-11 kHz)", mn, mf);
              // the pickup tabs: both pickups, A a quarter along and B 0.31 along, in phase. C/D flipped (C): pickup A alone,
              // which is deaf to the 4th harmonic; A/B flipped (B, with D): out of phase, a different 2nd-against-5th
              auto pick = [&](int tab, int n, int m) { plain(); cl.placeA = 0.25f; cl.placeB = 0.31f; cl.levelB = 1; if (tab >= 0) c.knobs.clavFlip[tab] = 1;
                                                        Buf L, R; hold(45, 100, 0.6, L, R); Buf x = mid(L, R);
                                                        return 20 * std::log10(levelAt(x, (long)(0.1 * sr), (long)(0.4 * sr), n * piano::keyHz(45), sr) / (levelAt(x, (long)(0.1 * sr), (long)(0.4 * sr), m * piano::keyHz(45), sr) + 1e-12) + 1e-12); };
              const double both43 = pick(-1, 3, 4), alone43 = pick(piano::kTabCD, 3, 4), in25 = pick(-1, 2, 5), out25 = pick(piano::kTabAB, 2, 5);
              check(alone43 - both43 > 15, "the C/D tab flipped to C: pickup A alone, deaf to the 4th harmonic (3rd over 4th, dB: alone, both)", alone43, both43);
              check(std::fabs(out25 - in25) > 6, "the A/B tab flipped to B: the pickups out of phase, a different sound (2nd over 5th, dB: out of phase, in phase)", out25, in25);
              // the slider: all the way along, a held C3 is a short pluck
              { plain(); c.knobs.clavMute = 1; Buf m1, m2; hold(48, 100, 0.5, m1, m2); plain(); Buf o1, o2; hold(48, 100, 0.5, o1, o2);
                check(rmsDb(o1, o2, 0.3, 0.4, sr) - rmsDb(m1, m2, 0.3, 0.4, sr) > 20, "the mute slider (the knob) all the way on: a held C3 is a short pluck (dB under it at 0, 0.3 s in)", rmsDb(o1, o2, 0.3, 0.4, sr) - rmsDb(m1, m2, 0.3, 0.4, sr)); }
              // what each tab does to the REAL sound (the row, its case and room): a phrase's level in four stretches, the
              // tab flipped minus as it is, dB (printed, for the README; not a pass or fail)
              { auto phrase = [&](int tab, Buf &L, Buf &R) { piano::Engine t; t.prepare(sr, mine); t.knobs = piano::Knobs{}; if (tab >= 0 && tab < piano::kTabs) t.knobs.clavFlip[tab] = 1; if (tab == piano::kTabs) t.knobs.clavMute = 1;
                                                              for (int k : {41, 48, 53, 56, 60}) { t.noteOn(k, 100); run(t, L, R, 0.25, sr); t.noteOff(k); } run(t, L, R, 0.3, sr); };
                auto spread = [&](const Buf &L, const Buf &R, double f0, double f1) { Buf m = mid(L, R); double e = 0; for (double f = f0; f < f1; f *= 1.03) { const double v = levelAt(m, (long)(0.05 * sr), (long)(1.2 * sr), f, sr); e += v * v; } return 10 * std::log10(e + 1e-24); };
                Buf a, ar; phrase(-1, a, ar); const double s[4][2] = {{60, 400}, {400, 1800}, {1800, 5000}, {5000, 12000}};
                printf("     the real sound, each tab flipped (dB against as it is): under 400 Hz | 0.4-1.8 kHz | 1.8-5 kHz | 5-12 kHz | whole phrase\n");
                const char *nm[piano::kTabs + 1] = {"Brilliant", "Treble", "Medium", "Soft", "A/B", "C/D", "Mute (all on)"};
                for (int tab = 0; tab <= piano::kTabs; tab++) { Buf b, br; phrase(tab, b, br); printf("       %-14s", nm[tab]);
                    for (auto &r : s) printf(" %+6.1f", spread(b, br, r[0], r[1]) - spread(a, ar, r[0], r[1]));
                    printf("   %+6.1f\n", rmsDb(b, br, 0.05, 1.3, sr) - rmsDb(a, ar, 0.05, 1.3, sr)); } }
              // every one of the 64 ways the six tabs can stand, ten keys at full force: none clips (Soft down adds 10 dB of
              // low end, so this is the reading that could go over)
              { double worst = 0; Buf L, R;
                for (int mask = 0; mask < 64; mask++) {
                    piano::Engine t; t.prepare(sr, mine); t.knobs = piano::Knobs{}; for (int b = 0; b < piano::kTabs; b++) t.knobs.clavFlip[b] = (float)((mask >> b) & 1);
                    for (int k : {33, 45, 52, 57, 60, 64, 67, 72, 76, 84}) t.noteOn(k, 127);
                    L.clear(); R.clear(); run(t, L, R, 1.5, sr); for (size_t j = 0; j < L.size(); j++) worst = std::max({worst, (double)std::fabs(L[j]), (double)std::fabs(R[j])});
                }
                check(worst < 0.89, "maybe-your-baby-clav, all 64 ways the tabs can stand, ten keys at full force: the loudest stays under -1 dBFS (dBFS)", 20 * std::log10(worst + 1e-12)); }
              // the real row: every tab flipped and the slider halfway still plays numbers, under full scale
              { piano::Engine t; t.prepare(sr, mine); t.knobs = piano::Knobs{}; for (float &f : t.knobs.clavFlip) f = 1; t.knobs.clavMute = 0.5f;
                Buf L, R; for (int k : {41, 53, 60, 65, 72}) t.noteOn(k, 127); run(t, L, R, 0.8, sr);
                double peak = 0; bool fin = true; for (size_t j = 0; j < L.size(); j++) { fin = fin && std::isfinite(L[j]) && std::isfinite(R[j]); peak = std::max({peak, (double)std::fabs(L[j]), (double)std::fabs(R[j])}); }
                check(fin && peak < 0.89 && peak > 0.01, "maybe-your-baby-clav with every tab flipped and the slider halfway: numbers, sounding, under -1 dBFS (peak dBFS)", 20 * std::log10(peak + 1e-12)); } }
            // what it costs: ten keys held, each two strings (the least of three runs: a stopwatch on a busy Mac reads high)
            { piano::Engine k; k.prepare(sr, mine); double least = 1e9;
              for (int go = 0; go < 3; go++) {
                  k.knobs = piano::Knobs{}; k.reset(); for (int i = 0; i < 10; i++) k.noteOn(36 + i * 4, 100);
                  Buf kl(208), kr(208); long blocks = (long)(6 * sr / 208);
                  const double t0 = cpuNow(); for (long blk = 0; blk < blocks; blk++) { if (blk % 300 == 0) for (int i = 0; i < 10; i++) k.noteOn(36 + i * 4, 100); k.process(kl.data(), kr.data(), 208); }
                  least = std::min(least, 100 * (cpuNow() - t0) / (blocks * 208 / sr));
              }
              check(least < 3, "Clavinet, ten keys held (twenty strings): percent of one core (the least of three)", least); }
        }
    }
    // ---- EVERY piano, ten keys at full force with Volume at 0: loud, and under full scale (a piano that clips FL's
    // master is a defect; this was first checked on the first piano only, and two of three were over)
    for (int i = 0; i < piano::kNumPianos; i++) {
        piano::Engine f; f.prepare(sr, i); Buf L, R;
        for (int k : {33, 45, 52, 57, 60, 64, 67, 72, 76, 84}) f.noteOn(k, 127);
        run(f, L, R, 1.5, sr); double peak = 0; for (size_t j = 0; j < L.size(); j++) peak = std::max({peak, (double)std::fabs(L[j]), (double)std::fabs(R[j])});
        char what[140]; snprintf(what, sizeof what, "%s: ten keys at full force, Volume 0, peak between -12 and -3 dBFS (dBFS)", piano::kPianos[i].id);
        check(peak < 0.708 && peak > 0.25, what, 20 * std::log10(peak));
    }
    // ---- THE BOOMER (2026-11-29): the three things measured off the game's piano hold in the engine, each with a control.
    // README "The Boomer" has the game's own readings: one channel, a held E1 that falls 24.4 dB from its strike to 3.5 s
    // after it, and harmonics stretched as a stiff string's, B = 7.5e-5 (read on the 2nd and 12th harmonics: 6.7e-5).
    {
        const int boomer = pianoCalled("boomer"), plainUp = pianoCalled("living-room-upright"), ghost = pianoCalled("ghost-town-upright");
        check(boomer >= 0 && piano::kPianos[boomer].recorded, "the list has the Boomer (recordings with strings under them)");
        if (boomer >= 0) {
            auto chord = [&](int index, piano::Piano *over, Buf &L, Buf &R) {
                piano::Engine b; b.prepare(sr, index); if (over) b.tryPiano(*over);
                for (int k : {28, 40, 47, 52}) b.noteOn(k, 100);
                run(b, L, R, 1.0, sr);
            };
            auto alike = [](const Buf &L, const Buf &R) { double ll = 0, rr = 0, lr = 0; for (size_t i = 0; i < L.size(); i++) { ll += (double)L[i] * L[i]; rr += (double)R[i] * R[i]; lr += (double)L[i] * R[i]; } return lr / std::sqrt(ll * rr + 1e-30); };
            Buf bl, br, gl, gr; chord(boomer, nullptr, bl, br); chord(ghost, nullptr, gl, gr);
            const double a = alike(bl, br), ga = alike(gl, gr);
            check(a > 0.98 && ga < 0.95, "Boomer: one channel as the game's, left and right alike (1 = the same; control Ghost Town, two-sided)", a, ga);
            // a held E1 (key 28), as the sting's last note: from its strike to 3.5 s later, 20 ms levels
            auto fall = [&](int index, float ring) {
                piano::Engine b; b.prepare(sr, index); b.knobs.ring = ring;
                Buf L, R; b.noteOn(28, 100); run(b, L, R, 3.8, sr);
                double top = -300; for (double t = 0; t < 0.3; t += 0.02) top = std::max(top, rmsDb(L, R, t, t + 0.02, sr));
                return top - rmsDb(L, R, 3.3, 3.6, sr);
            };
            // (control: the same row with the Ring knob at half must fall far further, so the reading can tell. Two controls
            // tried first were too weak to: the upright as recorded falls only about 19 dB at E1, and the row without its
            // strings 34, as its squeeze holds the recordings up)
            const double f = fall(boomer, 1), fp = fall(boomer, 0.5);
            (void)plainUp;
            check(f > 18 && f < 31 && fp > f + 8, "Boomer: a held E1 falls about the game's 24.4 dB in 3.5 s (dB; control the same with the Ring knob at half)", f, fp);
            // stretched harmonics: the 12th against six times the 2nd (the game's own E1 reads 7.9e-5 this way: 82.21 and
            // 495.99 Hz). The whole sound is read, and, for the control, its strings alone with the row's stretch and with
            // none: the recorded upright's own strings carry most of the 12th, so only the strings can show the stretch knob
            auto stretchB = [&](float stretch, bool stringsAlone) {
                piano::Piano p = piano::kPianos[boomer]; p.stretch = stretch; p.squeeze = 0; p.roomMix = 0;
                if (stringsAlone) { p.recorded = nullptr; p.map = nullptr; }
                piano::Engine b; b.prepare(sr, boomer); b.tryPiano(p); b.knobs.room = 0;
                Buf L, R; b.noteOn(28, 100); run(b, L, R, 2.5, sr); Buf m = mid(L, R);
                const double h2 = 2 * piano::keyHz(28), h12 = 12 * piano::keyHz(28);
                const double c2 = centsOff(m, (long)(0.4 * sr), (long)(2.0 * sr), h2, sr, 30), c12 = centsOff(m, (long)(0.4 * sr), (long)(2.0 * sr), h12 * 1.004, sr, 40);
                const double r = h12 * 1.004 * std::pow(2.0, c12 / 1200) / (6 * h2 * std::pow(2.0, c2 / 1200));
                return (r * r - 1) / (144 - 4 * r * r);
            };
            const double B = stretchB(piano::kPianos[boomer].stretch, false);
            check(B > 4e-5 && B < 1.2e-4, "Boomer: its E1's harmonics stretched like the game's stiff bass (B from the 2nd and 12th; the game reads 7.9e-5)", B);
            const double Bs = stretchB(piano::kPianos[boomer].stretch, true), B0 = stretchB(0, true);
            check(Bs > 2e-5 && B0 < 0.3 * Bs, "Boomer: its strings under the recordings are stiff too (B, strings alone; control the same strings unstiffened)", Bs, B0);
            // the dampers: the game's keys come up about 4.0 s into the sting and it then falls 27.6 dB a second (a line
            // fitted to 20 ms levels from 4.1 to 4.85 s). The sting's own five keys (C1 C#1 D#1 F1 E1, a quarter second
            // apart, all let go at 4.0 s), read the same way; one E1 alone falls slower (17.6), as its partner strings and
            // the low keys' beating hold it up. Control: the Release knob at 4 (four times the damper time), under half as fast
            auto keyUp = [&](float release) {
                piano::Engine b; b.prepare(sr, boomer); b.knobs.release = release;
                Buf L, R; const int keys[5] = {24, 25, 27, 29, 28};
                for (int i = 0; i < 5; i++) { b.noteOn(keys[i], 100); run(b, L, R, 0.25, sr); }
                run(b, L, R, 2.75, sr); for (int k : keys) b.noteOff(k); run(b, L, R, 0.9, sr);
                double st = 0, se = 0, stt = 0, ste = 0; int n = 0;
                for (double t = 4.1; t < 4.849; t += 0.02) { const double e = rmsDb(L, R, t, t + 0.02, sr); st += t; se += e; stt += t * t; ste += t * e; n++; }
                return -(n * ste - st * se) / (n * stt - st * st);
            };
            const double up = keyUp(1), upSlow = keyUp(4);
            check(up > 22 && up < 33 && upSlow < 0.5 * up, "Boomer: the sting let go falls about the game's 27.6 dB a second (dB/s; control the Release knob at 4)", up, upSlow);
        }
    }
    piano::Engine e; e.prepare(sr, 0);
    // ---- in tune: with Out of tune at 0, every key is its true pitch. Measured on the piano with its drive off: pushed
    // into the drive, a bass note's stiff overtones make difference tones a few cents FLAT of the note (2 x the 2nd minus
    // the 3rd), and under the case's low cut those can outweigh the note itself and be read as its pitch.
    piano::Piano plain = piano::kPianos[0]; plain.drive = 0;
    {
        e.tryPiano(plain); dry(e); e.knobs.outOfTune = 0; double worst = 0; int worstKey = 0;
        for (int key : {21, 28, 33, 40, 45, 52, 57, 60, 64, 69, 76, 81, 88, 93, 100, 108}) {
            // a low note needs a longer look: 3 s for the bass (a 1.2 s window is 100 cents wide at A0)
            double secs = key < 45 ? 3.0 : 1.2;
            e.reset(); Buf L, R; e.noteOn(key, 100); run(e, L, R, secs + 0.3, sr);
            double c = centsOff(mid(L, R), (long)(0.2 * sr), (long)(secs * sr), piano::keyHz(key), sr);
            if (std::fabs(c) > std::fabs(worst)) { worst = c; worstKey = key; }
        }
        check(std::fabs(worst) <= 1.5, "Out of tune at 0: 16 keys from A0 to C8 are within 1.5 cents of true (worst, its key)", worst, worstKey);
        // control: the saloon piano as it is, a one-string bass key sits where its drift says, not at true pitch
        dry(e); e.reset(); Buf L, R; int key = 24; e.noteOn(key, 100); run(e, L, R, 3.3, sr);
        double want = 1200 * std::log2(e.keyPlan(key).hz / piano::keyHz(key));
        double got = centsOff(mid(L, R), (long)(0.2 * sr), (long)(3.0 * sr), piano::keyHz(key), sr);
        check(std::fabs(got - want) <= 1.5 && std::fabs(want) > 0.5, "control: as the piano is, C1 sits at its own drift (measured, planned cents)", got, want);
    }
    // ---- stiff strings: an overtone runs sharp by about what a real string's would
    {
        for (int key : {36, 48, 60}) {
            dry(e); e.knobs.outOfTune = 0; e.reset(); Buf L, R; e.noteOn(key, 110); run(e, L, R, 1.2, sr);
            Buf m = mid(L, R); double f1 = piano::keyHz(key) * std::pow(2.0, centsOff(m, (long)(0.1 * sr), (long)sr, piano::keyHz(key), sr) / 1200);
            int nth = 8; double B = piano::stiffness(key) * e.row().stretch;
            double want = 1200 * std::log2(std::sqrt(1 + B * nth * nth) / std::sqrt(1 + B));
            double got = centsOff(m, (long)(0.1 * sr), (long)sr, f1 * nth, sr, 60);
            char what[120]; snprintf(what, sizeof what, "key %d: its 8th overtone is sharp like a stiff string's (measured, real string cents)", key);
            check(std::fabs(got - want) <= std::max(4.0, 0.6 * want), what, got, want);   // within 4 cents: the all-passes are few on purpose
        }
        piano::Piano flat = plain; flat.stretch = 0;
        dry(e); e.knobs.outOfTune = 0; e.tryPiano(flat); e.reset(); Buf L, R; e.noteOn(48, 110); run(e, L, R, 1.2, sr);
        Buf m = mid(L, R); double f1 = piano::keyHz(48) * std::pow(2.0, centsOff(m, (long)(0.1 * sr), (long)sr, piano::keyHz(48), sr) / 1200);
        double got = centsOff(m, (long)(0.1 * sr), (long)sr, f1 * 8, sr, 60);
        check(std::fabs(got) < 2.5, "control: with stretch 0 the 8th overtone is exact (cents)", got);
        e.tryPiano(plain);
    }
    // ---- how long a held note rings, against the row
    {
        const piano::Piano &p = e.row();
        struct { int key; double want; } rows[] = {{21, p.ringLow}, {60, p.ringMid}, {108, p.ringHigh}};
        for (auto &r : rows) {
            dry(e); e.knobs.outOfTune = 0; e.reset(); Buf L, R; e.noteOn(r.key, 100); run(e, L, R, 1.4, sr);
            Buf m = mid(L, R); long win = (long)(0.3 * sr);
            double a = levelAt(m, (long)(0.2 * sr), win, piano::keyHz(r.key), sr), b = levelAt(m, (long)(1.0 * sr), win, piano::keyHz(r.key), sr);
            double t60 = 60 * 0.8 / (20 * std::log10(a / b));
            char what[120]; snprintf(what, sizeof what, "key %d held: seconds to fall 60 dB (measured, the row)", r.key);
            check(t60 > 0.75 * r.want && t60 < 1.25 * r.want, what, t60, r.want);
        }
        e.setPiano(0);   // the piano as it is, for everything below
    }
    // ---- the damper and the pedal
    {
        // on a piano with dampers in good order (Ghost Town's own barely work: checked after)
        piano::Piano sound = piano::kPianos[0]; sound.release = 0.25f; e.tryPiano(sound);
        auto fallDb = [&](int key, bool pedal, bool letGo = true) {
            dry(e); e.reset(); Buf L, R; e.pedal(pedal); e.noteOn(key, 100); run(e, L, R, 0.3, sr); if (letGo) e.noteOff(key); run(e, L, R, 0.6, sr);
            Buf m = mid(L, R); long win = (long)(0.1 * sr);
            double a = 0, b = 0; for (long i = 0; i < win; i++) { a += m[(long)(0.2 * sr) + i] * m[(long)(0.2 * sr) + i]; b += m[(long)(0.8 * sr) + i] * m[(long)(0.8 * sr) + i]; }
            return 10 * std::log10((a + 1e-30) / (b + 1e-30));
        };
        double let = fallDb(60, false), held = fallDb(60, true), top = fallDb(96, false), topHeld = fallDb(96, false, false);
        check(let > 45, "middle C let go: the damper drops it (dB fallen 0.5 s later)", let);
        check(held < 20, "control: with the pedal down it rings on (dB fallen)", held);
        check(std::fabs(top - topHeld) < 1, "C7 let go rings on as if held: no dampers up there (dB fallen let go, held)", top, topHeld);
        dry(e); e.reset(); Buf L, R; e.pedal(true); e.noteOn(60, 100); run(e, L, R, 0.2, sr); e.noteOff(60); run(e, L, R, 0.2, sr);
        int ringing = e.voicesPlaying(); e.pedal(false); run(e, L, R, 1.5, sr);
        check(ringing == 1 && e.voicesPlaying() == 0, "the pedal let up drops the dampers and the key falls silent (ringing before, after)", ringing, e.voicesPlaying());
        e.setPiano(0);
        double own = fallDb(60, false);
        check(own < 20 && own > 4, "Ghost Town Strings as it is: a let-go middle C rings on, its dampers barely work (dB fallen 0.5 s later, a sound piano's)", own, let);
    }
    // ---- a key struck again is the same strings struck again
    {
        dry(e); e.reset(); Buf L, R;
        for (int i = 0; i < 12; i++) { e.noteOn(55, 90); run(e, L, R, 0.08, sr); e.noteOff(55); }
        check(e.voicesPlaying() == 1, "one key struck 12 times fast is still one key ringing", e.voicesPlaying());
        e.knobs.release = 0.2f; e.reset(); Buf l2, r2; e.noteOn(55, 90); run(e, l2, r2, 3.0, sr); e.noteOff(55); run(e, l2, r2, 2.0, sr);
        check(e.voicesPlaying() == 0, "a note let go (Release at its shortest) is silent and free 2 s later", e.voicesPlaying());
    }
    // ---- the same every time (SUITE.md rule 3), and a clean signal
    {
        auto song = [&](Buf &L, Buf &R) {
            e.knobs = piano::Knobs{}; e.knobs.wobble = 0.5f; e.reset();
            int keys[] = {36, 48, 55, 60, 63, 67, 72, 79, 84, 96};
            for (int i = 0; i < 10; i++) { e.noteOn(keys[i], 60 + 6 * i); run(e, L, R, 0.11, sr); if (i % 3 == 0) e.noteOff(keys[i]); }
            run(e, L, R, 1.0, sr);
        };
        Buf a, ar, b, br; song(a, ar); song(b, br);
        bool same = a.size() == b.size() && !memcmp(a.data(), b.data(), a.size() * sizeof(float)) && !memcmp(ar.data(), br.data(), ar.size() * sizeof(float));
        check(same, "reset(): the same notes render the same samples twice (room and wobble on)");
        bool finite = true; double peak = 0; for (size_t i = 0; i < a.size(); i++) { finite = finite && std::isfinite(a[i]) && std::isfinite(ar[i]); peak = std::max({peak, (double)std::fabs(a[i]), (double)std::fabs(ar[i])}); }
        check(finite, "every sample is a number");
        // ten keys at full force, Volume at 0, must not clip
        e.knobs = piano::Knobs{}; e.reset(); Buf L, R;
        for (int k : {33, 45, 52, 57, 60, 64, 67, 72, 76, 84}) e.noteOn(k, 127);
        run(e, L, R, 1.0, sr); peak = 0; for (size_t i = 0; i < L.size(); i++) peak = std::max({peak, (double)std::fabs(L[i]), (double)std::fabs(R[i])});
        check(peak < 1.0 && peak > 0.05, "ten keys at full force, Volume 0: loud but under full scale (peak)", peak);
        // mono out is the two sides added
        e.knobs = piano::Knobs{}; e.reset(); Buf sl, sr2; e.noteOn(62, 100); run(e, sl, sr2, 0.3, sr);
        e.reset(); Buf mo((size_t)(0.3 * sr)); e.noteOn(62, 100);
        for (long p = 0; p < (long)mo.size(); p += 208) e.process(mo.data() + p, nullptr, (int)std::min(208L, (long)mo.size() - p));
        double diff = 0; for (size_t i = 0; i < mo.size(); i++) diff = std::max(diff, (double)std::fabs(mo[i] - 0.5f * (sl[i] + sr2[i])));
        check(diff < 1e-6, "mono out is the two sides added (largest difference)", diff);
    }
    // ---- the knobs do what they say
    {
        auto bright = [&](float tone, float hammer) {   // share of the sound above 2 kHz, dB
            e.knobs = piano::Knobs{}; e.knobs.room = 0; e.knobs.tone = tone; e.knobs.hammer = hammer; e.reset(); Buf L, R; e.noteOn(48, 100); run(e, L, R, 0.6, sr);
            Buf m = mid(L, R); double all = 0, hi = 0; frost::Biquad h1, h2; h1.highpass(2000, 0.54, sr); h2.highpass(2000, 1.31, sr);
            for (float v : m) { double y = h2.run(h1.run(v)); all += (double)v * v; hi += y * y; }
            return 10 * std::log10(hi / all);
        };
        double d = bright(-1, 0), n = bright(0, 0), b = bright(1, 0), soft = bright(0, -1), hard = bright(0, 1);
        check(d < n - 3 && b > n + 3, "Tone: darker at -1, brighter at +1 (highs dB at -1, at +1)", d, b);
        check(soft < n - 1 && hard > n + 1, "Hammer: softer at -1, harder at +1 (highs dB at -1, at +1)", soft, hard);
        auto loud = [&](int vel, float sens) { e.knobs = piano::Knobs{}; e.knobs.room = 0; e.knobs.velocity = sens; e.reset(); Buf L, R; e.noteOn(60, vel); run(e, L, R, 0.4, sr);
            double s = 0; for (size_t i = 0; i < L.size(); i++) s += L[i] * L[i] + R[i] * R[i]; return 10 * std::log10(s); };
        check(loud(127, 0.6f) - loud(40, 0.6f) > 8, "a hard blow is louder than a soft one (dB apart)", loud(127, 0.6f) - loud(40, 0.6f));
        e.knobs = piano::Knobs{}; e.knobs.release = 0.2f; e.reset(); Buf L, R; e.noteOn(60, 100); run(e, L, R, 0.2, sr); e.noteOff(60); run(e, L, R, 1.0, sr);
        double wet = 0; for (long i = (long)(0.9 * sr); i < (long)(1.2 * sr); i++) wet += L[i] * L[i];
        e.knobs.room = 0; e.knobs.release = 0.03f; e.reset(); Buf dl, dr; e.noteOn(60, 100); run(e, dl, dr, 0.2, sr); e.noteOff(60); run(e, dl, dr, 1.0, sr);
        double none = 0; for (long i = (long)(0.9 * sr); i < (long)(1.2 * sr); i++) none += dl[i] * dl[i];
        check(10 * std::log10((wet + 1e-30) / (none + 1e-30)) > 10, "Room: the room rings on after the damper falls (dB over Room at 0)", 10 * std::log10((wet + 1e-30) / (none + 1e-30)));
    }
    // ---- every key about as loud as the next (one note, dry, the first half second)
    {
        double lo = 1e9, hi = -1e9; int loKey = 0, hiKey = 0;
        for (int key = piano::kLowKey; key <= piano::kHighKey; key += 3) {
            dry(e); e.reset(); Buf L, R; e.noteOn(key, 100); run(e, L, R, 0.5, sr);
            double s = 0; for (size_t i = 0; i < L.size(); i++) s += 0.5 * ((double)L[i] * L[i] + (double)R[i] * R[i]);
            double db = 10 * std::log10(s / L.size() + 1e-30);
            printf("     key %3d  %.1f dB\n", key, db);
            if (db < lo) { lo = db; loKey = key; } if (db > hi) { hi = db; hiKey = key; }
        }
        printf("     quietest key %d, loudest key %d\n", loKey, hiKey);
        check(hi - lo < 14, "one note on each key, A0 to C8: loudest to quietest (dB apart)", hi - lo);
    }
    // ---- what it costs: share of one core at 48 kHz, FL's 208-sample buffer
    {
        auto once = [&](int count) {
            e.knobs = piano::Knobs{}; e.reset(); e.pedal(true);
            for (int i = 0; i < count; i++) e.noteOn(piano::kLowKey + 12 + (i * 53) % 64, 100);
            Buf L(208), R(208); long blocks = (long)(10 * sr / 208);
            const double t0 = cpuNow();
            for (long b = 0; b < blocks; b++) { if (b % 400 == 0) for (int i = 0; i < count; i++) e.noteOn(piano::kLowKey + 12 + (i * 53) % 64, 100); e.process(L.data(), R.data(), 208); }
            double s = (cpuNow() - t0);
            return 100 * s / (blocks * 208 / sr);
        };
        auto share = [&](int count) { return std::min({once(count), once(count), once(count)}); };   // the least of three runs
        double none = share(0), ten = share(10), all = share(piano::Engine::kVoices);
        check(none < 3, "silent, room on: percent of one core", none);
        check(ten < 3, "10 keys ringing: percent of one core (the suite's aim for an amp head is 3)", ten);
        check(all < 8, "all 40 voices ringing: percent of one core", all);
    }
    printf("\n%d ok, %d failed\n", gOk, gFail);
    return gFail ? 1 : 0;
}
