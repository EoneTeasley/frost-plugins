// Prints what recorded takes of the measurement signal show, by numbers (the reading itself: tools/bbmeasure_read.hpp).
// Silent: it only reads files.
//   clang++ -std=c++17 -O2 -I../FrostSuite/kit tools/bbmeasure-read.cpp -o build/bbmeasure-read
//   build/bbmeasure-read <take.wav> [more takes ...]
#include "bbmeasure_read.hpp"
#include "../../PedalCircuits/src/audio.hpp"
#include <cstdio>
#include <cstring>
using namespace bbmeasure;
int main(int argc, char **argv) {
    const Signal s = make();
    for (int k = 1; k < argc; k++) {
        audio::Wav w = audio::readWav(argv[k]); const Reading r = read(w.mono, s);
        const char *base = strrchr(argv[k], '/'); printf("== %s\n", base ? base + 1 : argv[k]);
        printf("sync %+ld samples; peak %.1f dBFS; %ld clipped samples; before the file starts: %.1f dBFS rms (hum 60/120/180 Hz: %.0f / %.0f / %.0f dB)\n", r.delay, r.peakDb, r.clipped, r.floorDb, r.hum60, r.hum120, r.hum180);
        for (int which = 0; which < 2; which++) {
            printf("%-10s (%.0f dBFS in), dB re the file:", which ? "sweep high" : "sweep low", which ? kSweepHighDb : kSweepLowDb);
            const auto &v = which ? r.sweepHigh : r.sweepLow; for (size_t i = 0; i < v.size(); i++) printf(" %.0f:%+.1f", sweepFreqs()[i], v[i]);
            printf("\n");
        }
        for (const auto *st : {&r.s440, &r.s110, &r.s1760}) {
            printf("step %-5.0f in dBFS -> out dBFS (2nd, 3rd, all harmonics in %%):\n  ", st->front().hz);
            for (auto &q : *st) printf(" %+.0f->%.1f (%.1f, %.1f, %.1f)", q.inDb, q.outDb, 100 * q.h2, 100 * q.h3, 100 * q.all);
            printf("\n");
        }
        printf("recovery   probe re its settled level, ms after the burst:");
        for (size_t i = 0; i < r.recoveryDb.size(); i++) printf(" %.0f:%+.1f", recoveryMs()[i], r.recoveryDb[i]);
        printf("  (settled %.1f dBFS; under the burst %+.1f)\n", r.probeDb, r.probeUnderBurstDb);
        printf("tail       dB re the click, each 0.1 s:");
        for (int i = 0; i < 24; i += (i < 7 ? 1 : 4)) printf(" %.1f:%+.0f", 0.1 * (i + 1), r.tailDb[i]);
        printf("  (click %.1f dBFS)\n", r.clickDb);
    }
    return 0;
}
