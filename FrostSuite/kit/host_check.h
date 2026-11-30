// THE FROST SUITE'S HOST-CHECK HELPERS (SUITE.md rule 1), for the tools that open a BUILT plugin the way FL does and
// photograph, click, play or close its window. Before 2026-11-22 these were pasted between the tool files (au_check.mm,
// hosttest.mm, close_check.mm across the suite); new tools include this file, and the old ones move onto it in the
// backfix. Objective-C++ only (tools, never a plugin's audio path). Its self-test: FrostSuite/tests/host_check_test.mm.
//
//   window      openWindow, snapshot / cachedSnapshot / writePNG / shot, mouseEvent, click, clickDrag
//   loading     registerBundle
//   instrument  openInstrument + render (one sample clock for the whole tool, renderClock())
//   effect      floatFormat, openEffect (+ render), struct Src + feed (an input callback), pump
//   counting    check(ok, what, a, b) with oks() / fails()
//   closing     closeCycle / closeCheck / closeCheckMain: what a host does to the window when it closes a song
//   state       writeState / loadState / printParams / stateCheckMain: a saved plugin state (what an FL project keeps)
#pragma once
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioToolbox/AUCocoaUIView.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <vector>

namespace frost::hostcheck {

// ---------------------------------------------------------------- the window

// the view drawn into a bitmap at `scale` (2 = the size it is on his Retina screen); not written anywhere, so a tool
// can lay more over it (a SceneKit snapshot, an overlay) before writePNG
inline NSBitmapImageRep *snapshot(NSView *v, CGFloat scale = 2) {
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:v.bounds.size.width * scale
        pixelsHigh:v.bounds.size.height * scale bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    rep.size = v.bounds.size;
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    return rep;
}
// a bitmap as a PNG file; false if it could not be written
inline bool writePNG(NSBitmapImageRep *rep, NSString *path) {
    return [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES];
}
// a photograph of a view at 2x, as a PNG
inline void shot(NSView *v, NSString *path) {
    writePNG(snapshot(v, 2), path);
    printf("      wrote %s\n", path.UTF8String);
}
// `r` of the view drawn the way AppKit caches it for the screen: the view's own rep, in the window's colour space and
// backing scale (snapshot() is device RGB at a scale you pick). For comparing two moments of a view, or laying a
// sub-view over a snapshot() as it composites on screen (FrostWaterHarp's words over its 3D scene)
inline NSBitmapImageRep *cachedSnapshot(NSView *v, NSRect r) {
    NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:r];
    [v cacheDisplayInRect:r toBitmapImageRep:rep];
    return rep;
}
inline NSBitmapImageRep *cachedSnapshot(NSView *v) { return cachedSnapshot(v, v.bounds); }

// the plugin's own window as a host opens it: the view its CocoaUI property names, made by that class from the plugin's
// own bundle, as the content of a borderless window the size of the view (held for the rest of the tool's life). nil,
// with a line saying why, when the plugin names no window or its bundle has no such class.
inline NSView *openWindow(AudioUnit u) {
    static NSMutableArray *held = [NSMutableArray array];
    AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
    if (AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz)) { printf("no CocoaUI\n"); return nil; }
    NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
    Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
    if (!fc) { printf("window class not found\n"); return nil; }
    NSView *v = [[fc new] uiViewForAudioUnit:u withSize:NSZeroSize];
    NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    win.contentView = v;
    [held addObject:win];
    return v;
}

// one mouse event of type `t` at a point in the view's own coordinates, as the window would deliver it (send it to the
// view yourself: [v mouseDown:e], [v mouseDragged:e] ...). Stamped with the real clock and a rising number: stamped 0, a
// WKWebView let about one click or drag in five go by unseen (Frost Vocals' windowtest, 2026-11-25).
inline NSEvent *mouseEvent(NSView *v, NSEventType t, NSPoint p, NSInteger clicks = 1, NSEventModifierFlags mods = 0) {
    static NSInteger number = 0;
    return [NSEvent mouseEventWithType:t location:[v convertPoint:p toView:nil] modifierFlags:mods timestamp:NSProcessInfo.processInfo.systemUptime
                          windowNumber:v.window.windowNumber context:nil eventNumber:++number clickCount:clicks
                              pressure:t == NSEventTypeLeftMouseUp ? 0 : 1];
}

// a real mouse down and up at a point in the view's own coordinates
inline void click(NSView *v, NSPoint p, NSEventModifierFlags mods = 0, NSInteger count = 1) {
    [v mouseDown:mouseEvent(v, NSEventTypeLeftMouseDown, p, count, mods)];
    [v mouseUp:mouseEvent(v, NSEventTypeLeftMouseUp, p, count, mods)];
}

// a real press, drag and let-go in the view's own coordinates: down at `from`, `steps` drag events evenly along the
// way (the last exactly at `to`), up at `to`. clickDrag(v, p, p) is a press that also sends one drag where it pressed.
inline void clickDrag(NSView *v, NSPoint from, NSPoint to, int steps = 1, NSEventModifierFlags mods = 0) {
    auto send = [&](NSEventType t, NSPoint p) {
        NSEvent *e = mouseEvent(v, t, p, 1, mods);
        if (t == NSEventTypeLeftMouseDown) [v mouseDown:e]; else if (t == NSEventTypeLeftMouseDragged) [v mouseDragged:e]; else [v mouseUp:e];
    };
    send(NSEventTypeLeftMouseDown, from);
    for (int k = 1; k <= steps; k++)
        send(NSEventTypeLeftMouseDragged, k == steps ? to : NSMakePoint(from.x + (to.x - from.x) * k / steps, from.y + (to.y - from.y) * k / steps));
    send(NSEventTypeLeftMouseUp, to);
}

// ---------------------------------------------------------------- loading

// load a built .component and register its Audio Unit in THIS process only (nothing is installed, FL is not involved)
inline AudioComponent registerBundle(const char *bundlePath, CFStringRef factoryName, AudioComponentDescription d, CFStringRef label) {
    CFBundleRef b = CFBundleCreate(nullptr, (__bridge CFURLRef)[NSURL fileURLWithPath:@(bundlePath)]);
    if (!b || !CFBundleLoadExecutable(b)) return nullptr;
    auto factory = (AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(b, factoryName);
    if (!factory) return nullptr;
    return AudioComponentRegister(&d, label, 0x7fff0000, factory);
}

// ---------------------------------------------------------------- playing it (nothing is played aloud)

// 32-bit float, non-interleaved, `ch` channels: the format FL hands a plugin
inline AudioStreamBasicDescription floatFormat(double sr, UInt32 ch) {
    AudioStreamBasicDescription f{};
    f.mSampleRate = sr; f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
    f.mBytesPerPacket = f.mBytesPerFrame = 4; f.mFramesPerPacket = 1; f.mChannelsPerFrame = ch; f.mBitsPerChannel = 32;
    return f;
}

// an instrument opened and initialized: output format, frames per slice; nullptr if any step the host needs fails
inline AudioUnit openInstrument(AudioComponent c, double fs, int channels, UInt32 maxFrames = 1024) {
    AudioUnit u; if (AudioComponentInstanceNew(c, &u)) return nullptr;
    AudioStreamBasicDescription f = floatFormat(fs, (UInt32)channels);
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f)) return nullptr;
    UInt32 mf = maxFrames; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
    if (AudioUnitInitialize(u)) return nullptr;
    return u;
}

// an effect opened and initialized: the same format in and out, `in` feeding input bus 0 and (if given) `side` feeding
// bus 1, the side chain, as FL feeds it; frames per slice unless maxFrames is 0; nullptr if any step fails
inline AudioUnit openEffect(AudioComponent c, double fs, int channels, AURenderCallbackStruct in,
                            const AURenderCallbackStruct *side = nullptr, UInt32 maxFrames = 1024) {
    AudioUnit u; if (AudioComponentInstanceNew(c, &u)) return nullptr;
    AudioStreamBasicDescription f = floatFormat(fs, (UInt32)channels);
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f)) return nullptr;
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f)) return nullptr;
    if (maxFrames) { UInt32 mf = maxFrames; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf); }
    if (AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &in, sizeof in)) return nullptr;
    if (side) {
        if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &f, sizeof f)) return nullptr;
        if (AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 1, side, sizeof *side)) return nullptr;
    }
    if (AudioUnitInitialize(u)) return nullptr;
    return u;
}

// the tool's one sample clock: every render() call, on any unit, stamps this time and moves it on by n
inline double &renderClock() { static double t = 0; return t; }

// render n frames (mono, or stereo when R is given) and append them to L (and R); returns AudioUnitRender's status and
// appends nothing when it fails, so each tool keeps its own way of saying so
inline OSStatus render(AudioUnit u, UInt32 n, std::vector<float> &L, std::vector<float> *R = nullptr) {
    static std::vector<float> a(1024), b(1024);
    if (a.size() < n) { a.resize(n); b.resize(n); }
    struct { AudioBufferList l; AudioBuffer b2; } bl; bl.l.mNumberBuffers = R ? 2 : 1;
    bl.l.mBuffers[0] = {1, n * 4, a.data()}; bl.b2 = {1, n * 4, b.data()};
    AudioTimeStamp ts{}; ts.mSampleTime = renderClock(); ts.mFlags = kAudioTimeStampSampleTimeValid; renderClock() += n;
    AudioUnitRenderActionFlags fl = 0;
    if (OSStatus e = AudioUnitRender(u, &fl, &ts, 0, n, &bl.l)) return e;
    L.insert(L.end(), a.begin(), a.begin() + n); if (R) R->insert(R->end(), b.begin(), b.begin() + n);
    return noErr;
}

// what goes into an effect: two channels of samples (a third channel and on reads the second) and where it has got to;
// past the end it is silence. The caller moves pos on after each render.
struct Src { std::vector<float> x[2]; size_t pos = 0; };
inline OSStatus feed(void *ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    Src *s = (Src *)ref;
    for (UInt32 c = 0; c < io->mNumberBuffers; c++) {
        float *d = (float *)io->mBuffers[c].mData; auto &x = s->x[std::min<UInt32>(c, 1)];
        for (UInt32 i = 0; i < n; i++) d[i] = s->pos + i < x.size() ? x[s->pos + i] : 0;
    }
    return noErr;
}

// let the main run loop turn for s seconds (the window's timers, queued main-thread work)
inline void pump(double s) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:s]]; }

// ---------------------------------------------------------------- counting

inline int &oks() { static int n = 0; return n; }
inline int &fails() { static int n = 0; return n; }
// one result line: "ok  " or "FAIL", what, then the measured value a and its control b when given
inline void check(bool ok, const char *what, double a = NAN, double b = NAN) {
    if (std::isnan(a)) printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    else if (std::isnan(b)) printf("%s  %s: %g\n", ok ? "ok  " : "FAIL", what, a);
    else printf("%s  %s: %g (control %g)\n", ok ? "ok  " : "FAIL", what, a, b);
    ok ? oks()++ : fails()++;
}

// ---------------------------------------------------------------- closing a song with the window open
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with Frost Trap's window open: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// A window passes when its timer stops however the host lets go. The view must answer valueForKey:timerKey with its
// NSTimer (an ivar _timer answers @"timer").
#if __has_feature(objc_arc)

enum CloseMode { kTakeViewOut = 0, kDropWindow = 1, kKeepWindow = 2 };
struct CloseRun {
    bool runningWhileShown = false;   // the control: the timer was running while the window was shown
    bool stoppedAtOnce = false;       // the timer was already stopped right after dispose, before any run-loop turn (atOnce only)
    bool timerAlive = false;          // the timer still runs 0.3 s after the plugin was disposed (the defect)
    bool viewFreed = false;           // the view itself has gone
};
// one host's way of showing the window and letting go: open, initialize, show the view in a window, let it run 0.2 s,
// let go by `mode`, uninitialize, dispose, let the run loop turn 0.3 s (ticks after the plugin is gone would run there)
inline CloseRun closeCycle(AudioComponent c, int mode, NSString *timerKey = @"timer", bool atOnce = false) {
    static NSMutableArray *kept = [NSMutableArray array];   // kKeepWindow: the host holds the window for good
    CloseRun r;
    AudioUnit u = nullptr; AudioComponentInstanceNew(c, &u); AudioUnitInitialize(u);
    AudioUnitCocoaViewInfo vi{}; UInt32 sz = sizeof vi;
    AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
    NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)vi.mCocoaAUViewBundleLocation];
    Class fc = [vb classNamed:(__bridge NSString *)vi.mCocoaAUViewClass[0]];
    __weak NSView *weakView = nil; __weak NSTimer *weakTimer = nil;
    @autoreleasepool {
        id<AUCocoaUIBase> fac = [[fc alloc] init];
        NSView *v = [fac uiViewForAudioUnit:u withSize:NSZeroSize];
        NSWindow *w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        w.releasedWhenClosed = NO;
        [w.contentView addSubview:v];
        pump(0.2);
        weakView = v; weakTimer = [v valueForKey:timerKey]; r.runningWhileShown = weakTimer && weakTimer.isValid;
        if (mode == kTakeViewOut) [v removeFromSuperview];
        else if (mode == kDropWindow) [w orderOut:nil];
        else { [w orderOut:nil]; [kept addObject:w]; }
        w = nil; v = nil; fac = nil;
    }
    AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    if (atOnce) r.stoppedAtOnce = !(weakTimer && weakTimer.isValid);
    pump(0.3);
    r.timerAlive = weakTimer && weakTimer.isValid;
    r.viewFreed = weakView == nil;
    return r;
}

// the close test: the control and the three host modes, one ok/FAIL line each; returns how many failed (and, through
// passed, how many passed). atOnce adds a fifth line that also catches a window whose plugin never tells it it has
// gone (no frost::live::onGone), which the four cannot see when the timer's own tick notices the plugin has gone.
inline int closeCheck(AudioComponent c, NSString *timerKey = @"timer", bool atOnce = false, int *passed = nullptr) {
    int good = 0, bad = 0;
    auto line = [&](const char *what, bool ok) { printf("%s  %s \n", ok ? "ok  " : "FAIL", what); ok ? good++ : bad++; };
    CloseRun r = closeCycle(c, kTakeViewOut, timerKey);
    line("control: the timer runs while the window is shown", r.runningWhileShown);
    line("a host that takes the view out first: the timer stops", !r.timerAlive);
    r = closeCycle(c, kDropWindow, timerKey);
    line("a host that drops the window, then disposes the plugin: the timer stops", !r.timerAlive);
    r = closeCycle(c, kKeepWindow, timerKey, atOnce);
    line("a host that keeps the window but disposes the plugin: the timer stops", !r.timerAlive);
    if (atOnce) line("a host that keeps the window: the timer stopped the moment the plugin was disposed", r.stoppedAtOnce);
    if (passed) *passed = good;
    return bad;
}

// a plugin's whole tools/close_check.mm main:
//   int main(int argc, char **argv) {
//       return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("<Factory>"), {kAudioUnitType_Effect, '<sub>', 'FrML', 0, 0},
//                                               CFSTR("Frost: <name> (close test)"));
//   }
// Run: close_check <bundle> [--at-once]
inline int closeCheckMain(int argc, char **argv, CFStringRef factory, AudioComponentDescription d, CFStringRef label,
                          NSString *timerKey = @"timer") {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) { printf("usage: close_check <bundle>\n"); return 2; }
    [NSApplication sharedApplication];
    AudioComponent c = registerBundle(argv[1], factory, d, label);
    if (!c) { printf("cannot load bundle\n"); return 1; }
    bool atOnce = argc > 2 && !strcmp(argv[2], "--at-once");
    int passed = 0, failed = closeCheck(c, timerKey, atOnce, &passed);
    printf("\n%d ok, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}


// ---------------------------------------------------------------- saved state (2026-11-29: Frost Piano's and Frost Synth
// Bass's tools/statecheck.mm had pasted these between them; suite-check COPY)

// the plugin's whole state (kAudioUnitProperty_ClassInfo, the property list a host keeps in its project) written to `path`
// as a binary .plist; prints "<path>: <n> bytes" (" NOT WRITTEN" when the write failed). false: no state, or not written
inline bool writeState(AudioUnit u, const char *path) {
    CFPropertyListRef state = nullptr; UInt32 size = sizeof state;
    if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &size) || !state) { puts("the plugin gave no state"); return false; }
    NSData *file = [NSPropertyListSerialization dataWithPropertyList:(__bridge id)state format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    CFRelease(state);
    const bool wrote = [file writeToFile:@(path) atomically:YES];
    printf("%s: %lu bytes%s\n", path, (unsigned long)file.length, wrote ? "" : " NOT WRITTEN");
    return wrote;
}

// a saved state file handed to the plugin the way a host does when it opens a project. *readable is false when the file
// is not a property list (then nothing is handed over and the answer is kAudioUnitErr_InvalidPropertyValue)
inline OSStatus loadState(AudioUnit u, const char *path, bool *readable = nullptr) {
    id state = [NSPropertyListSerialization propertyListWithData:[NSData dataWithContentsOfFile:@(path)] options:0 format:nil error:nil];
    if (readable) *readable = state != nil;
    if (!state) return kAudioUnitErr_InvalidPropertyValue;
    CFPropertyListRef ref = (__bridge CFPropertyListRef)state;
    return AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &ref, sizeof ref);
}

// every parameter the way a statecheck line ends: ", <name> <value>" each, in the plugin's own order
template <typename Param> inline void printParams(AudioUnit u, const Param *params, int n) {
    for (int p = 0; p < n; p++) { AudioUnitParameterValue v = NAN; AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); printf(", %s %g", params[p].name, v); }
}

// an instrument's whole tools/statecheck.mm main: proves a project file's state means what its writer says, without FL.
//   statecheck <bundle> <state.plist> [more.plist ...]   one line each: "<file>: loaded|REFUSED" + describe(unit)
//   statecheck <bundle> --fresh <out.plist> [extra...]   fresh(unit, argc, argv) sets what the extras ask (argv[4] on;
//                                                        a non-zero answer is the exit code), then the state is written
// beforeLoad(unit) runs before each file is handed over (e.g. reset a choice a state may leave out). Nothing is played.
struct StateCheck {
    const char *usage;
    CFStringRef factory; AudioComponentDescription desc; CFStringRef label;
    std::function<void(AudioUnit)> describe;
    std::function<int(AudioUnit, int, char **)> fresh = nullptr;
    std::function<void(AudioUnit)> beforeLoad = nullptr;
};
inline int stateCheckMain(int argc, char **argv, const StateCheck &c) {
    @autoreleasepool {
        if (argc < 3) { puts(c.usage); return 2; }
        [NSApplication sharedApplication];
        AudioComponent bundle = registerBundle(argv[1], c.factory, c.desc, c.label);
        AudioUnit unit = bundle ? openInstrument(bundle, 48000, 2, 1024) : nullptr;
        if (!unit) { puts("the bundle did not open"); return 1; }
        if (!strcmp(argv[2], "--fresh")) {
            if (argc < 4) { puts("--fresh needs a file to write"); return 2; }
            if (c.fresh) if (int r = c.fresh(unit, argc, argv)) return r;
            return writeState(unit, argv[3]) ? 0 : 1;
        }
        int wrong = 0;
        for (int i = 2; i < argc; i++) {
            if (c.beforeLoad) c.beforeLoad(unit);
            bool readable = true; const OSStatus took = loadState(unit, argv[i], &readable);
            if (!readable) { printf("%s: not a property list\n", argv[i]); wrong++; continue; }
            printf("%s: %s", argv[i], took == noErr ? "loaded" : "REFUSED");
            c.describe(unit);
            printf("\n"); wrong += took != noErr;
        }
        return wrong ? 1 : 0;
    }
}

#endif  // objc_arc

}  // namespace frost::hostcheck
