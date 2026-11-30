// hosttest: loads the BUILT FrostBoothSheet.component the way a host does, opens its window, plays plucked strings
// into it while the window ticks, and checks the sheet moves the way he will see it: a line of nine takes fills and
// moves on, a wrong note is refused, LISTEN off counts nothing, the sound passes through untouched, and no word on the
// window needed shrinking under 13 pt. Photographs each state at 2x into renders/.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/hosttest
// Run:   tools/hosttest au/build/FrostBoothSheet.component renders
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include "bs_params.h"
#include "../../FrostSuite/kit/host_check.h"
#include <objc/message.h>
#include <random>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double SR = 48000;
static Src gSrc;
static AudioUnit gU;
static NSView *gV;
static std::vector<float> gOutL, gOutR;
static std::mt19937 rng(11);

static std::vector<float> pluck(int midi, float amp, double secs) {
    double f = 440 * std::exp2((midi - 69) / 12.0);
    int N = std::max(2, (int)std::lround(SR / f));
    std::vector<float> d(N); std::uniform_real_distribution<float> u(-1, 1);
    for (auto &x : d) x = u(rng);
    std::vector<float> out((size_t)(secs * SR)); int p = 0; float peak = 0;
    for (size_t i = 0; i < out.size(); i++) { int q = (p + 1) % N; float y = 0.4985f * (d[p] + d[q]); d[p] = y; out[i] = y; p = q; peak = std::max(peak, std::fabs(y)); }
    for (size_t i = 0; i < out.size(); i++) out[i] *= amp / peak * std::pow(10.f, -3.f * (float)i / (float)out.size());
    return out;
}
// play `x` into the plugin in 1/30 s pieces, letting the window tick between them, as FL would
static void play(const std::vector<float> &x) {
    gSrc.x[0] = x; gSrc.x[1] = x; gSrc.pos = 0;
    const UInt32 n = 800;   // under the 1024 frames a slice openEffect allows
    while (gSrc.pos < x.size()) {
        if (render(gU, n, gOutL, &gOutR)) { printf("FAIL  render\n"); fails()++; return; }
        gSrc.pos += n;
        if ((gSrc.pos / n) % 2 == 0) pump(1.0 / 30);   // a window tick every 1/30 s of sound
    }
    if (getenv("HEARD")) printf("      window: %s\n", [[gV valueForKey:@"heard"] UTF8String]);
}
static float param(int p) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(gU, p, kAudioUnitScope_Global, 0, &v); return v; }
static void setParam(int p, float v) { AudioUnitSetParameter(gU, p, kAudioUnitScope_Global, 0, v, 0); pump(0.1); }

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { printf("usage: hosttest <bundle> <outdir>\n"); return 2; }
    [NSApplication sharedApplication];
    NSString *out = @(argv[2]);
    [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
    AudioComponent c = registerBundle(argv[1], CFSTR("BoothSheetAUFactory"), {kAudioUnitType_Effect, 'FBSh', 'FrML', 0, 0},
                                      CFSTR("Frost: Frost Booth Sheet (host test)"));
    check(c != nullptr, "the built bundle loads and registers");
    if (!c) return 1;
    gU = openEffect(c, SR, 2, {feed, &gSrc});
    check(gU != nullptr, "opens as an effect, stereo at 48 kHz");
    if (!gU) return 1;
    NSView *v = openWindow(gU);
    check(v != nil && v.bounds.size.width == 1000, "its window opens, 1000 wide");
    if (!v) return 1;
    gV = v;
    pump(0.3);
    shot(v, [out stringByAppendingPathComponent:@"1-start.png"]);

    // line 1 (E2): nine takes, soft, medium, hard, each let ring
    for (int t = 0; t < 4; t++) { play(pluck(40, t < 3 ? 0.03f : 0.12f, 2.2)); }
    { BsReading r{}; UInt32 sz = sizeof r; AudioUnitGetProperty(gU, kBsReadingProperty, kAudioUnitScope_Global, 0, &r, &sz);
      printf("      plugin: %u hits, last peak %.1f dB, level %.1f dB; window timer %s, in window %s\n", r.hits, r.lastPeakDb, r.levelDb,
             [v valueForKey:@"timer"] ? "running" : "none", v.window ? "yes" : "no"); }
    check(param(bsLine) == 0 && param(bsTake) == 4, "four E2 plucks: line 1, take 4 done", param(bsTake));
    shot(v, [out stringByAppendingPathComponent:@"2-four-takes.png"]);
    {   // the sound passes through untouched
        size_t k = gOutL.size() - 1600; float err = gOutL.size() < 1600 ? 1 : 0;
        auto &x = gSrc.x[0]; size_t base = x.size() - 1600;
        for (size_t i = 0; i < 1600; i++) err = std::max(err, std::fabs(gOutL[k + i] - x[base + i]));
        check(err == 0, "the sound comes out exactly as it went in", err);
    }
    for (int t = 4; t < 9; t++) { play(pluck(40, t < 6 ? 0.12f : 0.45f, 2.2)); }
    check(param(bsLine) == 1 && param(bsTake) == 0, "nine E2 takes: the sheet moves on to line 2 (G2)", param(bsLine));

    // line 2 (G2): a C3 is refused, then a G2 counts
    play(pluck(48, 0.03f, 2.2));
    check(param(bsLine) == 1 && param(bsTake) == 0, "a C3 on the G2 line is not counted", param(bsTake));
    shot(v, [out stringByAppendingPathComponent:@"3-wrong-note.png"]);
    play(pluck(43, 0.03f, 2.2));
    check(param(bsTake) == 1, "then a G2 is counted", param(bsTake));

    // LISTEN off: nothing is counted
    setParam(bsListen, 0);
    play(pluck(43, 0.03f, 2.2));
    check(param(bsTake) == 1, "LISTEN off: a pluck is heard but not counted", param(bsTake));
    shot(v, [out stringByAppendingPathComponent:@"4-listen-off.png"]);
    setParam(bsListen, 1);

    // a body hit line (no pitch check): any hit counts
    setParam(bsLine, 18); setParam(bsTake, 0);
    { std::vector<float> knock((size_t)(0.6 * SR)); std::normal_distribution<float> g(0, 1);
      for (size_t i = 0; i < knock.size(); i++) knock[i] = 0.3f * g(rng) * std::exp(-(float)i / 900.f);
      play(knock); }
    check(param(bsLine) == 18 && param(bsTake) == 1, "KICK line: a knock on the body counts", param(bsTake));
    shot(v, [out stringByAppendingPathComponent:@"5-body-hit.png"]);

    // a long line: the script scrolled, and the last line, and the finished sheet
    setParam(bsLine, 29); setParam(bsTake, 2); pump(0.6);
    shot(v, [out stringByAppendingPathComponent:@"6-last-line.png"]);
    setParam(bsLine, boothsheet::kLineCount); setParam(bsTake, 0); pump(0.3);
    shot(v, [out stringByAppendingPathComponent:@"7-wrap.png"]);

    // every line drawn at least once: no word needed shrinking under 13 pt
    for (int l = 0; l < boothsheet::kLineCount; l++) { setParam(bsLine, l); [v display]; }
    float worst = ((float (*)(id, SEL))objc_msgSend)(v, @selector(worstFit));
    printf("      smallest word: \"%s\"\n", [[v valueForKey:@"worstText"] UTF8String]);
    check(worst >= 13, "every word fits at 13 pt or more (smallest needed)", worst > 900 ? 999 : worst);

    // the buttons: UNDO TAKE, +1 TAKE, NEXT, BACK
    setParam(bsLine, 3); setParam(bsTake, 2); pump(0.1);
    click(v, NSMakePoint(192, 550)); pump(0.1);
    check(param(bsTake) == 1, "UNDO TAKE takes one back", param(bsTake));
    click(v, NSMakePoint(314, 550)); pump(0.1);
    check(param(bsTake) == 2, "+1 TAKE counts one", param(bsTake));
    click(v, NSMakePoint(420, 550)); pump(0.1);
    check(param(bsLine) == 4 && param(bsTake) == 0, "NEXT skips to the next line", param(bsLine));
    click(v, NSMakePoint(72, 550)); pump(0.1);
    check(param(bsLine) == 3, "BACK goes to the line before", param(bsLine));
    click(v, NSMakePoint(94, 597)); pump(0.1);
    check(param(bsLine) == 3, "START OVER needs a double-click (one click does nothing)", param(bsLine));
    click(v, NSMakePoint(94, 597), 0, 2); pump(0.1);
    check(param(bsLine) == 0 && param(bsTake) == 0, "a double-click on START OVER goes back to line 1", param(bsLine));

    printf("\n%d ok, %d failed\n", oks(), fails());
    return fails() ? 1 : 0;
}
