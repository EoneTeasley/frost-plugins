// FROST DISTORTION's own window: the clay Frost picture (au/DistScene.h), the waveform strip with the CLIP light, and
// the panel under it.
// SPLIT, his pick 2026-11-20: the calm Frost on the left fades with CLEAN, the wrecked Frost on the right with
// DISTORTED; DRIVE takes the right one from a calm meadow to hell, the MODE treats the picture the way it treats the
// sound, TONE darkens or brightens it, BIAS leans it, CLEAN LOWS keeps its ground calm, HIGH CUT softens it, and the
// wrecked Frost shakes with the live sound (still in silence).
// Under the picture (his ask the same day, "a better way to show clip and clean"): the sound before (dashed) and after
// (solid) drawn live over each other, a CLIP light that flashes when the output hits full scale, and an output meter.
// Mouse: drag a knob up/down (Shift = fine), double-click it for its default, scroll over it to nudge; click a mode
// pad to pick it; click the AUTO LEVEL switch to flip it; the arrows beside STARTING POINT step through the presets.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#include "fd_params.h"
#include "DistScene.h"
#include "../../FrostSuite/kit/live_view.h"   // the window clock, keep-with-FL, the live-view list (+ live_au.hpp, host_window.h)
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostDistortionView_4
#define FACTORY_CLASS FrostDistortionViewFactory_4

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    fdscene::Pictures _pics;
    fdscene::Buf _buf;
    NSTimer *_timer;
    double _t, _last;
    float _level;          // smoothed for the picture
    int _drag;             // parameter being dragged, -1 none
    CGFloat _lastY;
    FdScope _scope;        // the last waveform read from the plugin
    bool _haveScope;
    float _scGain, _peakDb, _clipLit, _peakHold;
    uint32_t _clips;       // the plugin's CLIP count when last read
    bool _clipsKnown;
    fdscene::State _lastState;   // what was drawn last (drawn again if the plugin has gone)
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

static CGImageRef loadArt(NSBundle *b, NSString *name) {
    NSURL *u = [b URLForResource:name withExtension:@"jpg"];
    if (!u) return nullptr;
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)u, nullptr);
    if (!src) return nullptr;
    NSDictionary *o = @{(id)kCGImageSourceShouldCacheImmediately: @YES};
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, (__bridge CFDictionaryRef)o);
    CFRelease(src);
    return img;
}

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, fdscene::kW, fdscene::kH)])) return nil;
    _au = au; _drag = -1; _scGain = 1; _peakDb = -120; _clipLit = 0; _peakHold = 0; _haveScope = false; _clipsKnown = false;
    NSBundle *b = [NSBundle bundleForClass:[self class]];
    _pics.calm = loadArt(b, @"stage-calm"); _pics.hot = loadArt(b, @"stage-hot"); _pics.hell = loadArt(b, @"stage-hell");
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < fdNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    frost::liveview::add(self);   // listed, so the plugin's destructor (frost::live::gone) tells it -auGone:
    return self;
}
// the plugin is going (its destructor says so): the timer stops and the window never calls it again
- (void)auGone:(void *)u { frost::liveview::auGone(u, _au, _listener, _timer); }
- (void)dealloc {
    frost::liveview::dropAU(_listener, _timer);
    if (_pics.calm) CGImageRelease(_pics.calm);
    if (_pics.hot) CGImageRelease(_pics.hot);
    if (_pics.hell) CGImageRelease(_pics.hell);
}
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ~30 frames a second while there is sound or the CLIP light is fading; none at all in silence
// (the suite's window clock, FrostSuite/kit/live_view.h: 0.25 s after joining a window it is kept with FL's frame)
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (void)tick {
    AudioUnit u = _au;
    if (!u) { frost::liveview::stopClock(_timer); return; }
    Float32 lv = 0; UInt32 sz = sizeof lv; OSStatus scopeErr = -1; UInt32 ssz = sizeof(FdScope);
    if (!frost::live::with(u, [&] {
            if (AudioUnitGetProperty(u, kFdLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz) != noErr) lv = 0;
            scopeErr = AudioUnitGetProperty(u, kFdScopeProperty, kAudioUnitScope_Global, 0, &_scope, &ssz); })) {
        [self auGone:u]; return;
    }
    double now = CACurrentMediaTime(), dt = std::min(0.1, now - _last); _last = now;
    float prev = _level, prevLit = _clipLit, prevPk = _peakDb;
    _level += (lv > _level ? 0.6f : 0.25f) * (lv - _level);
    if (_level < 0.002f) _level = 0;
    // the waveform, the peak and the CLIP count
    if (scopeErr == noErr && ssz == sizeof(FdScope)) {
        _haveScope = true;
        if (_clipsKnown && _scope.clips != _clips) _clipLit = 1;
        _clips = _scope.clips; _clipsKnown = true;
        float pk = _scope.peak;
        float pkDb = pk > 1e-6f ? 20 * log10f(pk) : -120;
        _peakDb = pkDb > _peakDb ? pkDb : std::max(pkDb, _peakDb - (float)(dt * 24));   // falls 24 dB a second
        // zoom the waveform so the loudest of the last ~half second fills ~90 % of the box (quiet tracks still show)
        float m = 0; for (int i = kFdScopeN - 1024; i < kFdScopeN; i++) m = std::max(m, std::max(fabsf(_scope.clean[i]), fabsf(_scope.out[i])));
        _peakHold = std::max(m, _peakHold * (float)std::exp(-dt / 0.4));
        float target = 0.9f / std::max(_peakHold, 0.01f);
        _scGain += (target < _scGain ? 0.5f : 0.15f) * (target - _scGain);
    }
    if (_clipLit > 0) _clipLit = std::max(0.f, _clipLit - (float)(dt / 0.6));   // fades over ~0.6 s
    bool moving = _level > 0 || prev > 0 || _clipLit > 0 || prevLit > 0 || fabsf(_peakDb - prevPk) > 0.05f;
    if (moving) { _t += dt; [self setNeedsDisplayInRect:NSMakeRect(0, 0, fdscene::kW, fdscene::kPanelY)]; }   // the panel is unchanged
}

- (float)get:(int)p {
    AudioUnitParameterValue v = kFdParams[p].def; AudioUnit u = _au;
    frost::live::with(u, [&] { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); });
    return v;
}
- (void)set:(int)p to:(float)v {
    v = std::fmin(kFdParams[p].max, std::fmax(kFdParams[p].min, v));
    if (kFdParams[p].kind >= 2) v = roundf(v);
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, v);   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b { frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, b); }
- (void)setOnce:(int)p to:(float)v { [self gesture:p begin:YES]; [self set:p to:v]; [self gesture:p begin:NO]; }

// which starting point the controls are at now (-1 = the user's own)
- (int)currentPreset {
    float v[fdNumParams]; for (int k = 0; k < fdNumParams; k++) v[k] = [self get:k];
    for (int i = 0; i < kFdPresetCount; i++) { bool same = true;
        for (int k = 0; k < fdNumParams && same; k++) same = fabsf(v[k] - kFdPresets[i].v[k]) <= 0.5f;
        if (same) return i; }
    return -1;
}
- (void)stepPreset:(int)dir {
    int cur = [self currentPreset];
    int i = cur < 0 ? (dir > 0 ? 0 : kFdPresetCount - 1) : (cur + dir + kFdPresetCount) % kFdPresetCount;
    for (int k = 0; k < fdNumParams; k++) [self setOnce:k to:kFdPresets[i].v[k]];
}

- (fdscene::State)state {
    fdscene::State s;
    s.drive = [self get:fdDrive] / 100.f; s.tone = [self get:fdTone] / 100.f;
    s.wet = [self get:fdWet] / 100.f; s.dry = [self get:fdDry] / 100.f;
    s.out = ([self get:fdOut] + 12.f) / 24.f;
    s.mode = std::clamp((int)lroundf([self get:fdMode]), 0, kFdModes - 1);
    s.autoLevel = [self get:fdAuto] >= 0.5f;
    s.bias = [self get:fdBias] / 100.f; s.lows = [self get:fdLows] / 100.f; s.highCut = [self get:fdHighCut] / 100.f;
    s.level = _level; s.t = (float)_t;
    int pr = [self currentPreset]; s.preset = pr < 0 ? "YOUR OWN" : kFdPresets[pr].name;
    if (_haveScope) { s.scClean = _scope.clean; s.scOut = _scope.out; s.scN = kFdScopeN; }
    s.scGain = _scGain; s.peakDb = _peakDb; s.clipLit = _clipLit;
    return s;
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    // the picture is worked out at 1 pixel a point (4x cheaper than retina; it is a soft clay picture) while the
    // panel, the waveform and the lettering are drawn sharp at the screen's own scale
    if (_au) _lastState = [self state];   // once the plugin has gone, the last picture stays
    fdscene::drawWindow(g, _pics, _lastState, _buf, 1.f, NSRectToCGRect(dirty));
}

// ---------------------------------------------------------------- mouse
// a knob under the point: big knobs are parameters 0..4, the small ones BIAS / CLEAN LOWS / HIGH CUT
- (int)knobAt:(NSPoint)p {
    for (int i = 0; i < fdscene::kKnobCount; i++) { CGPoint k = fdscene::Layout::knob(i); if (std::hypot(p.x - k.x, p.y - k.y) <= 40) return i; }
    for (int j = 0; j < fdscene::kSmallCount; j++) { CGPoint k = fdscene::Layout::smallKnob(j); if (std::hypot(p.x - k.x, p.y - k.y) <= 28) return fdBias + j; }
    return -1;
}
- (int)modeAt:(NSPoint)p {
    for (int slot = 0; slot < fdscene::kModeCount; slot++)
        if (CGRectContainsPoint(CGRectInset(fdscene::Layout::modeButton(slot), -2, -4), p)) return fdscene::kSlot[slot];
    return -1;
}
- (BOOL)autoAt:(NSPoint)p { return CGRectContainsPoint(CGRectInset(fdscene::Layout::autoSwitch(), -16, -8), p); }

- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p];
    if (k >= 0) {
        if (e.clickCount == 2) { [self setOnce:k to:kFdParams[k].def]; return; }
        _drag = k; _lastY = p.y; [self gesture:k begin:YES]; return;
    }
    int m = [self modeAt:p];
    if (m >= 0) { [self setOnce:fdMode to:m]; return; }
    if ([self autoAt:p]) { [self setOnce:fdAuto to:[self get:fdAuto] >= 0.5f ? 0 : 1]; return; }
    if (CGRectContainsPoint(CGRectInset(fdscene::Layout::presetPrev(), -6, -6), p)) { [self stepPreset:-1]; return; }
    if (CGRectContainsPoint(CGRectInset(fdscene::Layout::presetNext(), -6, -6), p)) { [self stepPreset:+1]; return; }
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const FdParamSpec &s = kFdParams[_drag];
    CGFloat per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200 : 220;   // pixels for the full range
    [self set:_drag to:[self get:_drag] + (_lastY - p.y) / per * (s.max - s.min)];
    _lastY = p.y;
}
- (void)mouseUp:(NSEvent *)e { if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; } }
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int k = [self knobAt:p];
    if (k < 0) return;
    const FdParamSpec &s = kFdParams[k];
    [self set:k to:[self get:k] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) * (s.max - s.min)];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Distortion"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
