// Plays every factory sound (its own key, held its own time, then 1.2 s of release) and writes the raw output, left
// then right for each sample, as floats. Built against an older copy of the engine it is the control that proves new
// controls left at rest change nothing.  render_all <out.f32>
#include "../src/chip.hpp"
#include <cstdio>
template <class E> static auto right(E &e, int) -> decltype(e.lastR) { return e.lastR; }
template <class E> static double right(E &, long) { return NAN; }
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "wb"); if (!f) return 1;
    const double FS = 48000; chip::Engine e; e.prepare(FS);
    for (int n = 0; n < kNumChipPresets; n++) {
        chipPresetValues(n, e.p.v); e.clear();
        const ChipPreset &ps = kChipPresets[n];
        e.noteOn(ps.note, 100);
        int hold = (int)(ps.holdMs / 1000.0 * FS), tail = (int)(1.2 * FS);
        for (int i = 0; i < hold + tail; i++) {
            if (i == hold) e.noteOff(ps.note);
            float L = (float)e.process(); double r = right(e, 0); float R = std::isnan(r) ? L : (float)r;
            fwrite(&L, 4, 1, f); fwrite(&R, 4, 1, f);
        }
    }
    fclose(f); return 0;
}
