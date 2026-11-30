// Play his guitar take through the INSTALLED plugin the way FL does (its Audio Unit, real-time path, 208-sample
// buffers) with one octave voice up at a time and the fuzz and phase off, then measure whether that voice follows the
// notes: in each 40 ms window where the guitar plays a clear note, the voice's pitch must be the guitar's times 1/2
// (-1), 1/4 (-2), 2 (+1) or 4 (+2). Dry is the control (times 1). Nothing is played aloud; the renders are written to
// files. 2026-11-18, his report: "the octave part is just messed up really bad and does not work".
//
//   au_octcheck take.wav outdir [inputGain] [mono]   inputGain scales the take (1 = as recorded); mono = the MONO switch on
#include <AudioToolbox/AudioToolbox.h>
#include "../src/audio.hpp"
#include "lighttest.hpp"
#include "../au/params.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
#include <algorithm>

static std::vector<float> gIn; static size_t gPos = 0;
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) {
        float *d = (float *)io->mBuffers[b].mData;
        for (UInt32 i = 0; i < n; i++) d[i] = gPos + i < gIn.size() ? gIn[gPos + i] : 0.f;
    }
    return noErr;
}

static double rms(const std::vector<float> &x, size_t i0, int W) { double s = 0; for (int j = 0; j < W && i0 + j < x.size(); j++) s += x[i0 + j] * x[i0 + j]; return std::sqrt(s / W); }

static std::vector<float> render(const std::vector<float> &x, int rate, const float *params) {
    AudioComponentDescription d{kAudioUnitType_Effect, 'BBP9', 'FrML', 0, 0};
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("plugin not installed\n"); exit(1); }
    AudioUnit u; AudioComponentInstanceNew(c, &u);
    AudioStreamBasicDescription f{(double)rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
    AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
    AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
    UInt32 mf = 1024; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
    AURenderCallbackStruct cb{feed, nullptr};
    AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
    for (int p = 0; p < kNumParams; p++) AudioUnitSetParameter(u, p, kAudioUnitScope_Global, 0, params[p], 0);
    if (AudioUnitInitialize(u) != noErr) { printf("initialize failed\n"); exit(1); }
    Float64 lat = 0; UInt32 sz = sizeof lat; AudioUnitGetProperty(u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &sz);
    int L = (int)std::lround(lat * rate);
    gIn = x; gIn.resize(x.size() + L, 0.f); gPos = 0;
    std::vector<float> y; std::vector<float> Lb(1024), Rb(1024);
    struct { AudioBufferList l; AudioBuffer b2; } bl;
    while (gPos < gIn.size()) {
        UInt32 n = (UInt32)std::min<size_t>(208, gIn.size() - gPos);
        bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, n * 4, Lb.data()}; bl.b2 = {1, n * 4, Rb.data()};
        AudioTimeStamp ts{}; ts.mSampleTime = (double)gPos; ts.mFlags = kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags fl = 0;
        if (AudioUnitRender(u, &fl, &ts, 0, n, &bl.l) != noErr) { printf("render failed\n"); exit(1); }
        y.insert(y.end(), Lb.begin(), Lb.begin() + n); gPos += n;
    }
    AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    return std::vector<float>(y.begin() + L, y.end());           // line it up with the input
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: au_octcheck take.wav outdir [inputGain]\n"); return 2; }
    auto w = audio::readWav(argv[1]); int rate = w.rate; std::string out = argv[2]; double gain = argc > 3 ? atof(argv[3]) : 1;
    std::vector<float> x(w.mono.begin(), w.mono.begin() + std::min(w.mono.size(), (size_t)(20 * rate)));
    for (auto &v : x) v = (float)(v * gain);
    double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
    printf("take: %s, %d Hz, first %.0f s, peak %.1f dBFS (input gain %g)\n", argv[1], rate, x.size() / (double)rate, 20 * std::log10(pk), gain);
    struct V { const char *name; int param; double ratio; } voices[] = {
        {"dry (control)", kDry, 1}, {"-1 octave", kSub1, 0.5}, {"-2 octaves", kSub2, 0.25}, {"+1 octave", kUp1, 2}, {"+2 octaves", kUp2, 4}};
    const int W = (int)(0.040 * rate), hop = W / 2;
    // the guitar's own clear notes (YIN on the input), 70-700 Hz
    std::vector<double> f0in; double inRmsMax = 0;
    for (size_t i = 0; i + 2 * W < x.size(); i += hop) inRmsMax = std::max(inRmsMax, rms(x, i, W));
    for (size_t i = 0; i + 2 * W < x.size(); i += hop) f0in.push_back(rms(x, i, W) > 0.05 * inRmsMax ? yin(x, i, W, rate, 70, 700) : 0);
    int notes = 0; for (double f : f0in) notes += f > 0;
    printf("windows with a clear guitar note: %d of %zu\n\n", notes, f0in.size());
    int fails = 0;
    for (auto &v : voices) {
        float p[kNumParams]; for (int i = 0; i < kNumParams; i++) p[i] = kParams[i].def;
        p[kOctOn] = 1; p[kFuzzOn] = 0; p[kPhaseOn] = 0; p[kMono] = argc > 4 && std::string(argv[4]) == "mono";
        p[kDry] = p[kSub1] = p[kSub2] = p[kUp1] = p[kUp2] = 0; p[v.param] = 100;
        auto y = render(x, rate, p);
        audio::writeWav(out + "/" + std::string(v.name).substr(0, std::string(v.name).find(' ')) + ".wav", y, rate);
        // the voice's own pitch over the WHOLE range (YIN takes the shortest period that repeats, so a voice that sits
        // on the guitar's pitch reads x1, never a lucky x1/2), then which ratio to the guitar it is
        const double rs[] = {0.25, 0.5, 1, 2, 4}; int hist[6] = {0, 0, 0, 0, 0, 0};
        int hit = 0, silent = 0, wrong = 0, k = 0;
        double yRmsMax = 0; for (size_t i = 0; i + 2 * W < y.size(); i += hop) yRmsMax = std::max(yRmsMax, rms(y, i, W));
        for (size_t i = 0; i + 2 * W < x.size() && k < (int)f0in.size(); i += hop, k++) {
            if (f0in[k] <= 0) continue;
            double want = f0in[k] * v.ratio;
            double fo = rms(y, i, W) > 0.02 * yRmsMax ? yin(y, i, W, rate, 15, 4000) : 0;
            if (fo <= 0) { silent++; continue; }
            double cents = 1200 * std::log2(fo / want);
            if (std::fabs(cents) < 60) hit++; else wrong++;
            int b = 5; for (int q = 0; q < 5; q++) if (std::fabs(1200 * std::log2(fo / (f0in[k] * rs[q]))) < 60) b = q; hist[b]++;
        }
        double pct = notes ? 100.0 * hit / notes : 0;
        printf("%-14s on its note %5.1f%% of the guitar's notes, no clear pitch %5.1f%%, another pitch %5.1f%%  (loudest %.1f dBFS)\n",
               v.name, pct, notes ? 100.0 * silent / notes : 0, notes ? 100.0 * wrong / notes : 0, 20 * std::log10(std::max(1e-9, yRmsMax)));
        printf("               its pitch vs the guitar: x1/4 %d, x1/2 %d, x1 %d, x2 %d, x4 %d, other %d windows\n", hist[0], hist[1], hist[2], hist[3], hist[4], hist[5]);
    }
    return 0;
}
