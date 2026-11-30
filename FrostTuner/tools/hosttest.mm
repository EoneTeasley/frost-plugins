// hosttest: loads the BUILT FrostTuner.component the way a host does, plays known tones through it, checks the sound
// passes through untouched (and is silent with MUTE), checks the window's reading, and photographs the window at 2x.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/hosttest
// Run:   tools/hosttest au/build/FrostTuner.component renders
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "ft_params.h"
#include "../../FrostSuite/kit/host_check.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0, passes = 0;
static void check(const std::string &what, bool ok, const std::string &more = "") {
    printf("%s  %s %s\n", ok ? "ok  " : "FAIL", what.c_str(), more.c_str()); ok ? passes++ : fails++;
}
using frost::hostcheck::pump;   // the suite's one (FrostSuite/kit/host_check.h)

static const double SR = 48000; static const UInt32 BLOCK = 512;
struct Src { double hz = 0, phase = 0, amp = 0.3; double t = 0; };
static Src gSrc;
static float gLastIn[2][BLOCK];
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 i = 0; i < n; i++) {
        double s = 0;
        if (gSrc.hz > 0) for (int h = 1; h <= 8; h++) s += std::sin(gSrc.phase * h + h) / h * std::exp(-0.3 * h);
        gSrc.phase += 2 * M_PI * gSrc.hz / SR; gSrc.t += 1 / SR;
        float v = (float)(gSrc.amp * s * 0.6);
        for (UInt32 c = 0; c < io->mNumberBuffers; c++) { ((float *)io->mBuffers[c].mData)[i] = v; if (c < 2 && i < BLOCK) gLastIn[c][i] = v; }
    }
    return noErr;
}

static AudioUnit gU; static Float64 gTime = 0;
static float outL[BLOCK], outR[BLOCK];
static void render(double secs) {
    int blocks = (int)(secs * SR / BLOCK);
    for (int b = 0; b < blocks; b++) {
        struct { AudioBufferList l; AudioBuffer extra; } bl{};
        bl.l.mNumberBuffers = 2;
        bl.l.mBuffers[0] = {1, BLOCK * 4, outL}; bl.l.mBuffers[1] = {1, BLOCK * 4, outR};
        AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid; ts.mSampleTime = gTime; gTime += BLOCK;
        AudioUnitRenderActionFlags f = 0;
        AudioUnitRender(gU, &f, &ts, 0, BLOCK, &bl.l);
    }
}
// play while the window runs: ~1/30 s of sound, then let the window tick, like a host would
static void playAndShow(double secs) { for (double t = 0; t < secs; t += 1.0 / 30) { render(1.0 / 30); pump(1.0 / 30); } }
static FtReading reading() { FtReading r{}; UInt32 sz = sizeof r; AudioUnitGetProperty(gU, kFtReadingProperty, kAudioUnitScope_Global, 0, &r, &sz); return r; }
static double hzOf(int midi, double cents = 0, double ref = 440) { return ref * std::exp2((midi - 69 + cents / 100) / 12); }

static void shoot(NSView *v, NSString *path) {
    NSRect b = v.bounds;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:(NSInteger)b.size.width * 2 pixelsHigh:(NSInteger)b.size.height * 2
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:32];
    rep.size = b.size;
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [v displayRectIgnoringOpacity:b inContext:ctx];
    frost::hostcheck::writePNG(rep, path);
    printf("      wrote %s\n", path.UTF8String);
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { printf("usage: hosttest <bundle> <render dir>\n"); return 2; }
    NSString *outDir = @(argv[2]);
    [[NSFileManager defaultManager] createDirectoryAtPath:outDir withIntermediateDirectories:YES attributes:nil error:nil];   // the PNGs need it
    [NSApplication sharedApplication];
    AudioComponentDescription d{kAudioUnitType_Effect, 'FTun', 'FrML', 0, 0};
    AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("TunerAUFactory"), d, CFSTR("Frost: Frost Tuner (test)"));
    if (!c) { printf("cannot load bundle\n"); return 1; }
    AudioComponentInstanceNew(c, &gU);
    AudioStreamBasicDescription f{SR, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
    AudioUnitSetProperty(gU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
    AudioUnitSetProperty(gU, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
    AURenderCallbackStruct cb{feed, nullptr};
    AudioUnitSetProperty(gU, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
    check("initialises at 48 kHz stereo", AudioUnitInitialize(gU) == noErr);

    // sound passes through untouched; MUTE silences it
    gSrc.hz = 110; render(0.2);
    float worst = 0, loud = 0; for (UInt32 i = 0; i < BLOCK; i++) { worst = std::max(worst, fabsf(outL[i] - gLastIn[0][i])); loud = std::max(loud, fabsf(outL[i])); }
    check("the sound comes out exactly as it went in", worst == 0 && loud > 0.05f, "peak " + std::to_string(loud));
    AudioUnitSetParameter(gU, ftMute, kAudioUnitScope_Global, 0, 1, 0); render(0.05);
    loud = 0; for (UInt32 i = 0; i < BLOCK; i++) loud = std::max(loud, std::max(fabsf(outL[i]), fabsf(outR[i])));
    check("MUTE: silence comes out", loud == 0);
    FtReading r = reading();
    check("MUTE: it still hears the note", r.state == 1 && fabs(1200 * log2(r.hz / 110)) < 1, "read " + std::to_string(r.hz));
    AudioUnitSetParameter(gU, ftMute, kAudioUnitScope_Global, 0, 0, 0);

    // the window
    AudioUnitCocoaViewInfo vi{}; UInt32 sz = sizeof vi;
    AudioUnitGetProperty(gU, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
    NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)vi.mCocoaAUViewBundleLocation];
    Class fc = [vb classNamed:(__bridge NSString *)vi.mCocoaAUViewClass[0]];
    id<AUCocoaUIBase> fac = [[fc alloc] init];
    NSView *v = [fac uiViewForAudioUnit:gU withSize:NSZeroSize];
    check("the window opens", v != nil);
    NSWindow *w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed = NO; [w.contentView addSubview:v];

    struct Shot { const char *file; int inst; double hz; double secs; int wantState; };
    // the default instrument is BAJO SEXTO
    float inst = -1; AudioUnitGetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, &inst);
    check("it opens on BAJO SEXTO", inst == 1);
    gSrc.hz = 0; playAndShow(2.0);
    check("silence: no note", reading().state == 0);
    shoot(v, [outDir stringByAppendingPathComponent:@"1-silent.png"]);
    gSrc.hz = hzOf(40, -27); playAndShow(1.0);   // the low E course, 27 cents flat
    r = reading(); check("bajo E 27 cents flat: reads it", r.state == 1 && fabs(1200 * log2(r.hz / hzOf(40, -27))) < 1);
    shoot(v, [outDir stringByAppendingPathComponent:@"2-bajo-E-flat.png"]);
    gSrc.hz = hzOf(50, 0.4); playAndShow(1.0);   // D course in tune
    shoot(v, [outDir stringByAppendingPathComponent:@"3-bajo-D-in-tune.png"]);
    gSrc.hz = hzOf(55, 18); playAndShow(1.0);    // G course 18 sharp
    shoot(v, [outDir stringByAppendingPathComponent:@"4-bajo-G-sharp.png"]);
    AudioUnitSetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, 0, 0);   // CHROMATIC
    gSrc.hz = hzOf(61, -9); playAndShow(1.0);    // C#4 9 flat
    shoot(v, [outDir stringByAppendingPathComponent:@"5-chromatic-Csharp.png"]);
    AudioUnitSetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, 5, 0);   // BASS 5
    AudioUnitSetParameter(gU, ftMute, kAudioUnitScope_Global, 0, 1, 0);
    gSrc.hz = hzOf(23, 0); playAndShow(1.2);     // low B, in tune, muted
    r = reading(); check("5-string low B0: reads it", r.state == 1 && fabs(1200 * log2(r.hz / hzOf(23))) < 1.5, "read " + std::to_string(r.hz));
    shoot(v, [outDir stringByAppendingPathComponent:@"6-bass5-lowB-muted.png"]);
    AudioUnitSetParameter(gU, ftMute, kAudioUnitScope_Global, 0, 0, 0);
    AudioUnitSetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, 6, 0);   // BANJO
    gSrc.hz = hzOf(67, 6); playAndShow(1.0);
    shoot(v, [outDir stringByAppendingPathComponent:@"7-banjo-g.png"]);
    AudioUnitSetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, 8, 0);   // BANJO LOW A
    gSrc.hz = hzOf(52, -14); playAndShow(1.0);   // the 3rd string, E3, 14 cents flat
    shoot(v, [outDir stringByAppendingPathComponent:@"9-banjo-low-A-3rd-string.png"]);
    AudioUnitSetParameter(gU, ftInstrument, kAudioUnitScope_Global, 0, 6, 0);
    gSrc.hz = 0; playAndShow(0.5);
    shoot(v, [outDir stringByAppendingPathComponent:@"8-held-after-stop.png"]);

    [v removeFromSuperview]; v = nil; fac = nil; w = nil;
    AudioUnitUninitialize(gU); AudioComponentInstanceDispose(gU);
    pump(0.2);
    printf("\n%d ok, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
