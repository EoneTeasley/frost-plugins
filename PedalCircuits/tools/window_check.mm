// Check one BUILT window pedal (FROST_PEDAL_AU_WINDOW) the way a host meets it, in this process only, without
// installing it or opening FL: the "On" footswitch is the parameter after the pedal's own; the window FL is handed
// opens and draws, and the footswitch drawn in it, clicked, turns the pedal off and on; off passes the dry signal
// (to 1e-5) while on changes it (the control); switching does not click. Pictures: <out>-on.png, <out>-off.png.
// Nothing is played aloud.
//   clang++ -std=c++17 -O1 -arch arm64 -x objective-c++ -fobjc-arc tools/window_check.mm -framework AppKit \
//     -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o build-design/window_check
//   build-design/window_check au/build-ds1/FrostDS1.component ds1_PedalAUFactory DS1c <out-prefix>
#include "window_host.h"
#include <objc/message.h>
#include <algorithm>
#include <string>

using namespace pedalwin;

static int paramCount(AudioUnit au) {
    UInt32 sz = 0; Boolean w;
    AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, &w);
    return (int)(sz / sizeof(AudioUnitParameterID));
}
static std::string paramName(AudioUnit au, int id) {
    AudioUnitParameterInfo info{}; UInt32 sz = sizeof info;
    if (AudioUnitGetProperty(au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &sz)) return "";
    if (info.cfNameString) return [(__bridge NSString *)info.cfNameString UTF8String];
    return info.name;
}
// how many pixels of two snapshots of the same view differ
static long pixelsApart(NSBitmapImageRep *a, NSBitmapImageRep *b) {
    if (a.pixelsWide != b.pixelsWide || a.pixelsHigh != b.pixelsHigh) return -1;
    long n = 0;
    for (NSInteger y = 0; y < a.pixelsHigh; y++)
        for (NSInteger x = 0; x < a.pixelsWide; x++) {
            NSUInteger p[4], q[4]; [a getPixel:p atX:x y:y]; [b getPixel:q atX:x y:y];
            if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2]) n++;
        }
    return n;
}

// play 1 s of a test signal through a fresh instance; `offAt` < 0: the footswitch stays as `on`; otherwise it is
// switched off after that many samples. Returns the input and output, both channels.
struct Run { std::vector<float> inL, inR, L, R; };
static Run play(AudioComponent c, int onId, bool on, long offAt = -1) {
    Run r; Src s; const double fs = 48000; const int n = 48000;
    for (int i = 0; i < n; i++) {
        double t = i / fs, env = 0.3 + 0.2 * std::sin(2 * M_PI * 3 * t);
        s.x[0].push_back((float)(env * std::sin(2 * M_PI * 220 * t) + 0.05 * std::sin(2 * M_PI * 1870 * t)));
        s.x[1].push_back((float)(env * std::sin(2 * M_PI * 220 * t) + 0.05 * std::sin(2 * M_PI * 1870 * t)));
    }
    AudioUnit u = openEffect(c, fs, 2, AURenderCallbackStruct{feed, &s});
    if (!u) { printf("cannot open the effect\n"); return r; }
    set(u, onId, on ? 1 : 0);
    for (int done = 0; done < n; done += 256) {
        if (offAt >= 0 && done <= offAt && offAt < done + 256) set(u, onId, 0);
        if (render(u, 256, r.L, &r.R)) { printf("render failed\n"); break; }
        s.pos += 256;
    }
    r.inL = s.x[0]; r.inR = s.x[1];
    AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    return r;
}
static double maxApart(const Run &r, size_t from) {
    double m = 0;
    for (size_t i = from; i < std::min(r.L.size(), r.inL.size()); i++) m = std::max({m, (double)std::fabs(r.L[i] - r.inL[i]), (double)std::fabs(r.R[i] - r.inR[i])});
    return m;
}
static double maxStep(const std::vector<float> &x, size_t from, size_t to) {
    double m = 0;
    for (size_t i = std::max<size_t>(from, 1); i < std::min(to, x.size()); i++) m = std::max(m, (double)std::fabs(x[i] - x[i - 1]));
    return m;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 5) { printf("usage: window_check <bundle> <factory> <subtype> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        const char *sub = argv[3];
        OSType subtype = ((OSType)sub[0] << 24) | ((OSType)sub[1] << 16) | ((OSType)sub[2] << 8) | (OSType)sub[3];
        Opened o = open(argv[1], (__bridge CFStringRef)@(argv[2]), subtype, CFSTR("Frost pedal (window check)"));
        check(o.v != nil, "FL is handed a window and it opens");
        if (!o.v) return 1;
        AudioUnit au = o.au; NSView *v = o.v;
        int count = paramCount(au), onId = count - 1;
        check(paramName(au, onId) == "On", "the last parameter is the footswitch, \"On\"");
        check(get(au, onId) == 1, "a new pedal is on (and an old project, which has no On, opens on)", get(au, onId));

        // the window: on and off draw differently; the footswitch drawn in it works with a click
        NSString *pre = @(argv[4]);
        NSBitmapImageRep *onShot = snapshot(v); writePNG(onShot, [pre stringByAppendingString:@"-on.png"]);
        set(au, onId, 0); pump(0.05); [v display];
        NSBitmapImageRep *offShot = snapshot(v); writePNG(offShot, [pre stringByAppendingString:@"-off.png"]);
        long apart = pixelsApart(onShot, offShot);
        check(apart > 50, "the window shows the footswitch off (pixels that change)", apart);
        set(au, onId, 1); pump(0.05);
        seat(o);
        NSPoint hit = NSMakePoint(-1, -1);                               // find the footswitch the way the window does
        if ([v respondsToSelector:@selector(switchAt:)])
            for (CGFloat y = 2; y < v.bounds.size.height && hit.x < 0; y += 3)
                for (CGFloat x = 2; x < v.bounds.size.width; x += 3) {
                    NSPoint p = NSMakePoint(x, y);
                    if (((int (*)(id, SEL, NSPoint))objc_msgSend)(v, @selector(switchAt:), p) == onId) { hit = p; break; }
                }
        check(hit.x >= 0, "the window has a footswitch to click");
        if (hit.x >= 0) {
            click(v, hit); pump(0.05);
            check(get(au, onId) == 0, "clicking it turns the pedal off", get(au, onId));
            click(v, hit); pump(0.05);
            check(get(au, onId) == 1, "clicking again turns it on", get(au, onId));
        }

        // the sound: off is the dry signal, on is not (the control), switching off does not click
        AudioComponentDescription d{kAudioUnitType_Effect, subtype, 'FrML', 0, 0};
        AudioComponent c = AudioComponentFindNext(nullptr, &d);
        Run off = play(c, onId, false), on = play(c, onId, true), sw = play(c, onId, true, 24000);
        double offApart = maxApart(off, 9600), onApart = maxApart(on, 9600);
        check(off.L.size() >= 48000 && offApart < 1e-5, "off: the output is the input (largest difference, after 0.2 s)", offApart, onApart);
        check(onApart > 1e-3, "on: the pedal changes the sound (the control)", onApart);
        double jump = std::max(maxStep(sw.L, 23990, 24500), maxStep(sw.R, 23990, 24500));
        double usual = std::max({maxStep(on.L, 1000, 23990), maxStep(off.L, 1000, 23990)});
        check(jump <= 1.5 * usual, "switching off does not click (largest step at the switch, against the largest step either side)", jump, usual);
        printf("%d ok, %d failed\n", oks(), fails());
        return fails() ? 1 : 0;
    }
}
