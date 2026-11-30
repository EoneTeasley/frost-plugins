// Reads the reverb out of a take of the measurement signal (tools/bbmeasure.hpp). The click-and-silence part cannot be
// used alone: the loud 220 Hz burst 1.8 s before it is still ringing in the reverb, 25 dB louder than the click
// (take 13: the "tail" after the click sat flat at -18 dB for 3 s). So this reads THAT ring: from the moment the burst
// stops, through the quiet probe tone, the click and the silence, 4.8 s in all, in four bands that leave out the
// probe's 2 kHz. For each band: the level 0.1 s steps fall through (dB re the burst while it sounded), a straight line
// through them down to 6 dB above the floor, and from the line the decay time (RT60) and where the ring starts under
// the dry sound. With --engine it reads the plugin's own engine the same way (REVERB as given, line out with CABINET
// EMULATION, as his amp was). Silent: files and offline renders only.
//   clang++ -std=c++17 -O2 -I../FrostSuite/kit tools/bb15-reverb-read.cpp -o build/bb15-reverb-read
//   build/bb15-reverb-read <take.wav>        build/bb15-reverb-read --engine <reverb knob 0..10>
#include "bb15_reverb.hpp"
#include <cstdio>
#include <cstring>
using namespace bbmeasure;
static void print(const char *name, const bb15reverb::Ring &r) {
    printf("%s\n", name);
    for (int b = 0; b < bb15reverb::kBandCount; b++) {
        printf("  %4.0f-%4.0f Hz: starts %+.1f dB under the dry sound, RT60 %.2f s (floor %+.0f dB) |", bb15reverb::kLo[b], bb15reverb::kHi[b], r.startDb[b], r.rt[b], r.floorDb[b]);
        for (size_t k = 0; k < r.steps[b].size(); k += 4) printf(" %.1fs:%+.0f", 0.1 * k + 0.05, r.steps[b][k]);
        printf("\n");
    }
}
static void printEnd(const bb15reverb::EndRing &r) {
    printf("  after the last chug stops (dB re the chug, each 0.1 s; then the hiss):\n");
    for (int b = 0; b < bb15reverb::kEndBands; b++) { printf("  %4.0f-%4.0f Hz:", bb15reverb::kEndLo[b], bb15reverb::kEndHi[b]); for (double v : r.steps[b]) printf(" %+.0f", v); printf("   | hiss %+.0f\n", r.floorDb[b]); }
}
int main(int argc, char **argv) {
    const Signal s = make();
    if (argc >= 3 && !strcmp(argv[1], "--engine")) { print("the engine", bb15reverb::engineRing(s, bassbreaker15::Circuit(), atof(argv[2]) / 10)); printEnd(bb15reverb::engineEndRing(s, bassbreaker15::Circuit(), atof(argv[2]) / 10)); return 0; }
    for (int k = 1; k < argc; k++) { audio::Wav w = audio::readWav(argv[k]); const char *b = strrchr(argv[k], '/'); print(b ? b + 1 : argv[k], bb15reverb::ring(w.mono, s, -1)); printEnd(bb15reverb::endRing(w.mono, s, -1)); }
    return 0;
}
