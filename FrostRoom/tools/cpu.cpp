// How much of one CPU core Frost Room takes, per room, at 48 kHz stereo in 512-sample blocks.
// Build: clang++ -std=c++17 -O3 -I src tools/cpu.cpp -o tools/cpu
#include "frost_room.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cmath>
int main() {
    const double sr = 48000; const int B = 512, secs = 10;
    std::vector<float> a(B), b(B), oa(B), ob(B);
    double worst = 0; const char *wn = "";
    for (int tv = -1; tv < froom::kTVs; tv++) for (int con = -1; con < froom::kConsoles; con++) {
        froom::Engine e; e.prepare(sr, 2); e.setInputChannels(2);
        e.p.tvOn = tv >= 0; e.p.tv = tv < 0 ? 0 : tv; e.p.consoleOn = con >= 0; e.p.console = con < 0 ? 0 : con; e.p.playerOn = true; e.p.player = (tv + con + 2) % 3;
        e.snap();
        const float *ip[2] = {a.data(), b.data()}; float *op[2] = {oa.data(), ob.data()};
        size_t n = 0; auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < secs * sr / B; k++) {
            for (int i = 0; i < B; i++, n++) { a[i] = 0.3f * sinf(n * 0.03f) + 0.1f * sinf(n * 0.31f); b[i] = a[i] * 0.9f; }
            e.process(ip, op, B);
        }
        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), pct = s / secs * 100;
        if (pct > worst) { worst = pct; wn = tv < 0 ? "no TV" : froom::kTVNames[tv]; }
        if (tv == 3 && con == 5) printf("CRT + GameCube + %s: %.2f %% of a core\n", froom::kPlayerNames[e.p.player], pct);
    }
    printf("worst room: %.2f %% of a core (%s)\n", worst, wn);
}
