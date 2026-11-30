// biquad_existing_render: does kit/biquad.hpp still do EXACTLY what it did before round 2 (2026-11-22)? FrostCab uses
// frost::Biquad as it is, so every design that existed before must stay bit-identical. This renders noise through every
// one of them (identity, lowpass, highpass, peak, lowshelf, highshelf, onepoleLow, onepoleHigh), with the coefficients
// moving every 32 samples across 0.3 Hz .. 40 kHz (both clamp edges), at 44.1 / 48 / 96 kHz, plus magnitude() on a
// grid, and writes every coefficient and every output sample to one raw file and its FNV-1a hash. Build it once against
// the kit and once against tests/attic/biquad-before-round2.hpp (tests/README.md) and cmp the two files.
// Silent: numbers only, nothing is played.
#ifndef KIT_HEADER
#define KIT_HEADER "../kit/biquad.hpp"
#endif
#include KIT_HEADER
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static std::vector<unsigned char> out;
template <class V> static void put(V v) { unsigned char b[sizeof v]; std::memcpy(b, &v, sizeof v); out.insert(out.end(), b, b + sizeof v); }
static void putQ(const frost::Biquad &q) { put(q.b0); put(q.b1); put(q.b2); put(q.a1); put(q.a2); put(q.z1); put(q.z2); }

int main(int argc, char **argv) {
    const double rates[3] = {44100, 48000, 96000};
    for (double sr : rates) {
        for (int design = 0; design < 8; design++) {
            for (double q : {0.3, 0.5412, 0.7071067811865476, 1.3066, 4.0}) {
                frost::Biquad b; uint64_t s = 0x9E3779B97F4A7C15ull ^ (uint64_t)(design * 7 + q * 1000);
                for (int i = 0; i < 9600; i++) {
                    if (i % 32 == 0) {   // the cutoff glides 0.3 Hz .. 40 kHz (past both clamp edges), the gain -18 .. +18 dB
                        double t = i / 9600.0, f = 0.3 * std::pow(40000.0 / 0.3, t), db = -18 + 36 * t;
                        switch (design) {
                        case 0: b.identity(); break;
                        case 1: b.lowpass(f, q, sr); break;
                        case 2: b.highpass(f, q, sr); break;
                        case 3: b.peak(f, q, db, sr); break;
                        case 4: b.lowshelf(f, q, db, sr); break;
                        case 5: b.highshelf(f, q, db, sr); break;
                        case 6: b.onepoleLow(f, sr); break;
                        case 7: b.onepoleHigh(f, sr); break;
                        }
                        putQ(b);
                        for (double hz : {20.0, 1000.0, 15000.0}) put(b.magnitude(hz, sr));
                    }
                    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
                    double x = ((s >> 11) * (1.0 / 9007199254740992.0)) * 2 - 1;
                    put(b.run(x));
                }
                b.reset(); putQ(b);
            }
        }
    }
    uint64_t h = 1469598103934665603ull; for (unsigned char c : out) { h ^= c; h *= 1099511628211ull; }
    std::printf("existing designs rendered: %zu bytes, fnv1a %016llx\n", out.size(), (unsigned long long)h);
    if (argc > 1) { FILE *f = std::fopen(argv[1], "wb"); if (!f) return 2; std::fwrite(out.data(), 1, out.size(), f); std::fclose(f); }
    return 0;
}
