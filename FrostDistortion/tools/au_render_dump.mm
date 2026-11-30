// au_render_dump: render a fixed input through a BUILT FrostDistortion.component (loaded in this process only, nothing
// installed, no audio device) and write every output sample as raw float32, so two builds can be compared sample for
// sample (cmp, or `au_render_dump --compare a.f32 b.f32`). Silent: it prints numbers only. Written 2026-11-22 for the
// Frost suite backfix (moving the plugin onto FrostSuite/kit must not change one sample).
// Build: clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 -x objective-c++ tools/au_render_dump.mm -framework Cocoa
//        -framework AudioToolbox -framework AudioUnit -o tools/au_render_dump
// Run:   tools/au_render_dump au/build/FrostDistortion.component out.f32
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../../FrostSuite/kit/host_check.h"   // registerBundle, Src + feed (the input), floatFormat
#include "../au/fd_params.h"
#include <cmath>
#include <cstdio>
#include <vector>

using frost::hostcheck::Src;
using frost::hostcheck::feed;

static int compare(const char *a, const char *b) {
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    if (!fa || !fb) { printf("cannot open\n"); return 2; }
    size_t n = 0, differ = 0; double worst = 0; float x, y;
    while (fread(&x, 4, 1, fa) == 1 && fread(&y, 4, 1, fb) == 1) {
        n++; double d = std::fabs((double)x - y);
        if (x != y && !(std::isnan(x) && std::isnan(y))) differ++;
        worst = std::max(worst, d);
    }
    bool sameLen = feof(fa) || fgetc(fa) == EOF; sameLen = sameLen && (fgetc(fb) == EOF);
    printf("samples %zu, differing %zu, worst abs diff %.3g, same length %s\n", n, differ, worst, sameLen ? "yes" : "no");
    return differ == 0 && sameLen ? 0 : 1;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc == 4 && !strcmp(argv[1], "--compare")) return compare(argv[2], argv[3]);
        if (argc < 3) { printf("usage: au_render_dump <bundle> <out.f32> | --compare a b\n"); return 2; }
        AudioComponentDescription d{kAudioUnitType_Effect, 'FDst', 'FrML', 0, 0};
        AudioComponent comp = frost::hostcheck::registerBundle(argv[1], CFSTR("DistortionAUFactory"), d, CFSTR("Frost: Frost Distortion (render dump)"));
        if (!comp) { printf("cannot load bundle\n"); return 1; }
        FILE *out = fopen(argv[2], "wb");
        if (!out) { printf("cannot write %s\n", argv[2]); return 1; }
        const double sr = 48000; const size_t N = 48000;   // one second a setting
        Src src;   // a 55 Hz note + a 3371 Hz tone + seeded noise, left and right different, swelling from -36 to 0 dBFS
        uint32_t seed = 12345;
        for (int c = 0; c < 2; c++) { src.x[c].resize(N);
            for (size_t i = 0; i < N; i++) { seed = seed * 1664525u + 1013904223u; double nz = ((seed >> 8) / 16777216.0 - 0.5);
                double env = std::pow(10.0, (-36 + 36.0 * i / N) / 20);
                src.x[c][i] = (float)(env * (0.5 * std::sin(2 * M_PI * (55 + 27.5 * c) * i / sr) + 0.3 * std::sin(2 * M_PI * 3371 * i / sr) + 0.2 * nz)); } }
        // the settings: every mode at drive 25/60/100 with the shape knobs off and on, then every STARTING POINT
        std::vector<std::vector<float>> settings;
        for (int m = 0; m < kFdModes; m++) for (float dr : {25.f, 60.f, 100.f}) for (int shape = 0; shape < 2; shape++) {
            std::vector<float> v(fdNumParams); for (int k = 0; k < fdNumParams; k++) v[k] = kFdParams[k].def;
            v[fdMode] = m; v[fdDrive] = dr; v[fdDry] = 30; v[fdTone] = 65;
            if (shape) { v[fdBias] = 40; v[fdLows] = 50; v[fdHighCut] = 45; v[fdAuto] = 0; v[fdOut] = -3; }
            settings.push_back(v); }
        for (int i = 0; i < kFdPresetCount; i++) settings.emplace_back(kFdPresets[i].v, kFdPresets[i].v + fdNumParams);
        size_t total = 0; double peak = 0, sumsq = 0; int bad = 0;
        const UInt32 blocks[] = {208, 2, 512, 97, 208};   // FL's 208-sample buffer, sliced
        for (auto &v : settings) {
            AudioUnit au = nullptr; AudioComponentInstanceNew(comp, &au);
            AudioStreamBasicDescription f = frost::hostcheck::floatFormat(sr, 2);
            AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
            AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
            src.pos = 0; AURenderCallbackStruct cb{feed, &src};
            AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
            if (AudioUnitInitialize(au)) { printf("initialize failed\n"); return 1; }
            for (int k = 0; k < fdNumParams; k++) AudioUnitSetParameter(au, k, kAudioUnitScope_Global, 0, v[k], 0);
            AudioUnitReset(au, kAudioUnitScope_Global, 0);
            std::vector<float> L(512), R(512);
            AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid;
            int bi = 0;
            for (size_t p = 0; p < N;) {
                UInt32 n = (UInt32)std::min<size_t>(blocks[bi++ % 5], N - p);
                AudioBufferList *abl = (AudioBufferList *)alloca(sizeof(AudioBufferList) + sizeof(AudioBuffer));
                abl->mNumberBuffers = 2; abl->mBuffers[0] = {1, n * 4, L.data()}; abl->mBuffers[1] = {1, n * 4, R.data()};
                AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = p;
                if (AudioUnitRender(au, &fl, &ts, 0, n, abl)) { printf("render error\n"); return 1; }
                for (UInt32 i = 0; i < n; i++) { float s[2] = {L[i], R[i]};
                    for (float x : s) { if (!std::isfinite(x)) bad++; peak = std::max(peak, (double)std::fabs(x)); sumsq += (double)x * x; } }
                fwrite(L.data(), 4, n, out); fwrite(R.data(), 4, n, out);
                p += n; total += n;
            }
            AudioUnitUninitialize(au); AudioComponentInstanceDispose(au);
        }
        fclose(out);
        printf("settings %zu, frames %zu, peak %.6f, rms %.3f dBFS, non-finite %d\n", settings.size(), total, peak,
               10 * std::log10(sumsq / (2.0 * total) + 1e-30), bad);
        return bad ? 1 : 0;
    }
}
