// LOOK AT ME's window, v2 (2026-11-23, his word on v1: "it looks nothing like its concepts"). Built to his pick,
// concept/ai/trunk-iced.png: the rear of a candy-red car with the trunk open, rendered in Blender by
// art/trunk/build_trunk.py. The two iced subs in the lid pump with the sound (pictures of the cone pushed out,
// au/art/cone-*.jpg). In the trunk, like the concept:
//   - the stack of frosted CDs: five of them carry a sticker, one per shelf of sounds (click one to open it);
//   - the iced amp: page buttons across its top, a little screen with the open CD's sounds (click = load it and hear
//     it), and the controls as iced knobs (au/art/knob.png) with cyan lettering; a choice is a little readout with arrows;
//   - the licence plate: PLAYS, 808s or TRAP SOUNDS.
// Where each part lands comes from au/TrunkLayout.h (written by tools/trunk/make_art.sh from the render).
// Colour-blind safe: what is ON / chosen is a light filled shape with dark letters (and a bar or marker), what is off
// is a dark shape with light letters and an outline; a knob's amount is its pointer and the length of its arc.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../src/lookatme.hpp"
#include "LookAtMeShared.h"
#include "TrunkLayout.h"
#include "../../FrostSuite/kit/host_window.h"   // one copy for every Frost plugin: keeps the window and FL's frame (the ✕) on FL's full-screen desktop
#include <vector>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS LookAtMeView_1
#define FACTORY_CLASS LookAtMeViewFactory_1

static const CGFloat W = kTrunkW, H = kTrunkH;
static NSColor *rgb(int c, CGFloat a = 1) { return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.0 green:((c >> 8) & 255) / 255.0 blue:(c & 255) / 255.0 alpha:a]; }
// the concept's palette: the amp's lettering glows cyan; chosen things are ice white with near-black letters
static const int cInk = 0x05080c, cIce = 0xeef8ff, cCyan = 0x8fe9ff, cCyanDim = 0x4f8fa3, cLCD = 0x04070a, cTrack = 0x22303a, cRoom = 0xb9c0c6;
static void fill(NSRect r) { NSRectFill(r); }
static void text(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align = 0, NSFontWeight w = NSFontWeightBold) {
    NSDictionary *a = @{NSFontAttributeName: [NSFont systemFontOfSize:size weight:w], NSForegroundColorAttributeName: c};
    NSSize sz = [s sizeWithAttributes:a];
    [s drawAtPoint:NSMakePoint(align == 1 ? x - sz.width : align == 2 ? x - sz.width / 2 : x, y) withAttributes:a];
}
// the same, shrunk to fit maxW (down to 7.5 points), then cut short with an ellipsis
static void fitText(NSString *s, CGFloat x, CGFloat y, CGFloat size, CGFloat maxW, NSColor *c, int align = 0, NSFontWeight w = NSFontWeightBold) {
    CGFloat sz = size; NSDictionary *a;
    for (;; sz -= 0.5) { a = @{NSFontAttributeName: [NSFont systemFontOfSize:sz weight:w]}; if ([s sizeWithAttributes:a].width <= maxW || sz <= 7.5) break; }
    while (s.length > 2 && [s sizeWithAttributes:a].width > maxW) s = [[s substringToIndex:s.length - 2] stringByAppendingString:@"…"];
    text(s, x, y + (size - sz) * 0.6, sz, c, align, w);
}
static void box(NSRect r, int fillC, int lineC, CGFloat radius = 4, CGFloat fillA = 1, CGFloat lineW = 1.2) {
    NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 0.5, 0.5) xRadius:radius yRadius:radius];
    if (fillC >= 0) { [rgb(fillC, fillA) setFill]; [b fill]; }
    if (lineC >= 0) { [rgb(lineC) setStroke]; b.lineWidth = lineW; [b stroke]; }
}
static NSRect rect4(const CGFloat *r) { return NSMakeRect(r[0], r[1], r[2] - r[0], r[3] - r[1]); }
static NSString *up(const char *s) { return [@(s) uppercaseString]; }

// ---------------------------------------------------------------- the amp's pages: rows of controls
// Every control of the side is on exactly one page (au_check proves it). A page holds two rows of up to five.
struct Page { const char *name; std::vector<std::vector<int>> rows; };
static const std::vector<Page> &pages(int side) {
    static std::vector<Page> p808, pSyn;
    if (p808.empty()) {
        using namespace f808; const int b = lam::k808;
        p808 = {{"808",           {{b + kMode, b + kTune, b + kDrop, b + kDropTime, b + kLength}, {b + kAttack, b + kRelease, b + kVelocity, b + kVolume}}},
                {"SLIDE + DIRT",  {{b + kSlideMode, b + kSlideTime, b + kBendRange}, {b + kClick, b + kDrive, b + kDriveShape, b + kTone}}},
                {"LAYER + GROWL", {{b + kLayer, b + kLayerWave, b + kCrunch}, {b + kGrowl, b + kGrowlRate}}}};
    }
    if (pSyn.empty()) {
        using namespace fsyn; const int b = lam::kSyn;
        pSyn = {{"WAVES",        {{b + kAWave, b + kAOct, b + kASemi, b + kAFine, b + kALevel}, {b + kBWave, b + kBOct, b + kBSemi, b + kBFine, b + kBLevel}}},
                {"MIX + PITCH",  {{b + kNoise, b + kUnison, b + kDetune, b + kFM, b + kPulseWidth}, {b + kPEnvAmt, b + kPEnvTime, b + kPEnvMode, b + kGlide}}},
                {"VOLUME",       {{b + kAAtt, b + kADec, b + kASus, b + kARel}, {b + kSwell, b + kSwellFrom, b + kWidth, b + kVolume}}},
                {"FILTER",       {{b + kFiltType, b + kCutoff, b + kReso, b + kFiltEnv, b + kKeyTrack}, {b + kFAtt, b + kFDec, b + kFSus, b + kFRel, b + kVowel}}},
                {"WOBBLE + REED",{{b + kLfoShape, b + kLfoRate, b + kLfoPitch, b + kLfoFilter, b + kLfoAmp}, {b + kReed, b + kReedOct, b + kReedTone}}},
                {"DRIVE + ECHO", {{b + kDrive, b + kEchoTime, b + kEchoFeedback, b + kEchoMix}, {b + kStereoDelay}}}};
    }
    return side == lam::side808 ? p808 : pSyn;
}
static int pageOf(int id) {
    const int side = id >= lam::kSyn ? lam::sideSounds : lam::side808;
    const auto &ps = pages(side);
    for (size_t p = 0; p < ps.size(); p++) for (auto &r : ps[p].rows) for (int i : r) if (i == id) return (int)p;
    return -1;
}

// ---------------------------------------------------------------- what is where
enum { itPlays = 0, itSound, itBar, itStepL, itStepR, itStepMid, itHear, itShelf, itPage };
struct Item { NSRect r; int kind, id; };
static const CGFloat kInset = 8;                        // inside the amp's iced trim
static const CGFloat kTabH = 18, kScreenW = 164, kGap = 8;
static const CGFloat kDragPx = 160;                     // dragging a knob this far up takes it from bottom to top
static NSRect ampIn() { return NSInsetRect(rect4(kTrunkAmp), kInset, kInset - 2); }
static NSRect screenRect() { NSRect a = ampIn(); return NSMakeRect(a.origin.x, a.origin.y + kTabH + 6, kScreenW, a.size.height - kTabH - 6); }
static NSRect knobArea() { NSRect a = ampIn(), s = screenRect(); return NSMakeRect(NSMaxX(s) + kGap, s.origin.y, NSMaxX(a) - NSMaxX(s) - kGap, s.size.height); }

static std::vector<int> sideShelves(int side) {
    std::vector<int> v; for (int s = 0; s < lam::kNumShelves; s++) if ((s < lam::kShelves808) == (side == lam::side808)) v.push_back(s);
    return v;
}
static std::vector<int> shelfSounds(int shelf) {
    std::vector<int> list;
    for (int pass = 0; pass < 2; pass++)                // LOOK AT ME first on its shelf, then the rest in list order
        for (int i = 0; i < lam::kNumPresets; i++) if (lam::presetShelf(i) == shelf && lam::listedFirst(i) == (pass == 0)) list.push_back(i);
    return list;
}
static std::vector<Item> layout(int side, int open, int page) {
    std::vector<Item> it;
    // the licence plate: PLAYS
    const NSRect pl = NSInsetRect(rect4(kTrunkPlate), 3, 3);
    it.push_back({NSMakeRect(pl.origin.x, pl.origin.y, pl.size.width * 0.38, pl.size.height), itPlays, lam::side808});
    it.push_back({NSMakeRect(pl.origin.x + pl.size.width * 0.38, pl.origin.y, pl.size.width * 0.62, pl.size.height), itPlays, lam::sideSounds});
    // the CD stickers: one per shelf of this side, top CD first
    std::vector<int> shelves = sideShelves(side);
    for (size_t k = 0; k < shelves.size() && k < 5; k++) {
        NSRect c = rect4(kTrunkCDs[k]);
        it.push_back({NSMakeRect(c.origin.x + 8, c.origin.y + 1, c.size.width - 16, c.size.height - 2), itShelf, shelves[k]});
    }
    // the amp: page buttons across the top
    const NSRect a = ampIn(); const auto &ps = pages(side);
    const CGFloat tw = a.size.width / ps.size();
    for (size_t p = 0; p < ps.size(); p++) it.push_back({NSMakeRect(a.origin.x + p * tw + 1, a.origin.y, tw - 2, kTabH), itPage, (int)p});
    // the little screen: the open CD's sounds, and HEAR in its corner
    const NSRect s = screenRect();
    it.push_back({NSMakeRect(NSMaxX(s) - 58, s.origin.y + 4, 54, 15), itHear, 0});
    std::vector<int> list = shelfSounds(open);
    const CGFloat y0 = s.origin.y + 22, rowH = std::min<CGFloat>(16.5, (NSMaxY(s) - 4 - y0) / std::max<size_t>(1, list.size()));
    for (size_t k = 0; k < list.size(); k++) it.push_back({NSMakeRect(s.origin.x + 4, y0 + k * rowH, s.size.width - 8, rowH - 1), itSound, list[k]});
    // the knobs: two rows, each control a slot (a choice is wider)
    if (page >= 0 && page < (int)ps.size()) {
        const NSRect k = knobArea(); const CGFloat rowH2 = k.size.height / 2;
        for (size_t r = 0; r < ps[page].rows.size(); r++) {
            const auto &row = ps[page].rows[r];
            float units = 0; for (int id : row) units += lam::spec(id).kind == lam::kindChoice ? 1.45f : 1.0f;
            const CGFloat pitch = std::min<CGFloat>(k.size.width / 5.0, k.size.width / std::max(1.0f, units));
            CGFloat x = k.origin.x; const CGFloat y = k.origin.y + r * rowH2;
            for (int id : row) {
                const bool choice = lam::spec(id).kind == lam::kindChoice;
                const CGFloat w = pitch * (choice ? 1.45 : 1.0);
                if (choice) {               // a readout in the knob's place, arrows each side
                    const NSRect ro = NSMakeRect(x + 2, y + 18, w - 4, 20);
                    it.push_back({NSMakeRect(ro.origin.x, ro.origin.y, 16, ro.size.height), itStepL, id});
                    it.push_back({NSMakeRect(NSMaxX(ro) - 16, ro.origin.y, 16, ro.size.height), itStepR, id});
                    it.push_back({NSMakeRect(ro.origin.x + 16, ro.origin.y, ro.size.width - 32, ro.size.height), itStepMid, id});
                } else {
                    const CGFloat d = std::min<CGFloat>(28, std::min(pitch - 14, rowH2 - 36));
                    it.push_back({NSMakeRect(x + (w - d) / 2, y + 16, d, d), itBar, id});
                }
                x += w;
            }
        }
    }
    return it;
}
// a slot's whole width (for its label and value), from its knob or readout
static NSRect slotOf(const Item &it, const std::vector<Item> &items) {
    if (it.kind == itBar) { const CGFloat w = std::max<CGFloat>(it.r.size.width + 22, 60); return NSMakeRect(NSMidX(it.r) - w / 2, it.r.origin.y - 17, w, it.r.size.height + 30); }
    NSRect r = it.r;
    for (const Item &o : items) if (o.id == it.id && (o.kind == itStepL || o.kind == itStepR)) r = NSUnionRect(r, o.r);
    return NSMakeRect(r.origin.x, r.origin.y - 18, r.size.width, r.size.height + 36);
}
// times and frequencies are easier to set on a curve: the first half of the turn is the low quarter of the range
static int curve(int id) { const char *u = lam::spec(id).unit; return !strcmp(u, "Hz") ? 2 : (!strcmp(u, "ms") || !strcmp(u, "s")) ? 1 : 0; }

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    int _drag;            // control being turned, -1 none
    CGFloat _dragY0; float _dragN0;
    BOOL _hear;           // clicking a sound plays it
    int _heardNote, _heardSerial;
    NSTimer *_timer;
    float _pump, _ring;   // the subs: how far the cones are pushed out, and the iced rings' glow
    uint32_t _lastCount;
    int _open[2];         // the CD open on each side, -1 = the one holding the loaded sound
    int _page[2];         // the amp's page on each side
    NSImage *_trunk, *_knob, *_cone[kTrunkConeFrames];
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)tick;
- (void)auGone:(AudioUnit)u;
@end

static NSHashTable *liveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
static void lamViewsAUGone(void *u) {   // the plugin is going (frost::live::gone): its windows stop their timer and stop calling it
    void (^stop)(void) = ^{ for (VIEW_CLASS *v in liveViews().allObjects) [v auGone:(AudioUnit)u]; };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES]; }

@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _drag = -1; _hear = YES; _heardNote = -1; _open[0] = _open[1] = -1; _page[0] = _page[1] = 0;
    NSBundle *b = [NSBundle bundleForClass:[self class]];
    _trunk = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:@"trunk" ofType:@"jpg"]]; _trunk.size = NSMakeSize(W, H);
    _knob = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:@"knob" ofType:@"png"]];
    const NSRect cr = rect4(kTrunkConeCrop);
    for (int k = 0; k < kTrunkConeFrames; k++) { _cone[k] = [[NSImage alloc] initWithContentsOfFile:[b pathForResource:[NSString stringWithFormat:@"cone-%d", k] ofType:@"jpg"]]; _cone[k].size = cr.size; }
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < lam::kNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
        AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_PropertyChange;
        e.mArgument.mProperty = {_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0};
        AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
    }
    [liveViews() addObject:self];
    frost::live::onGone(lamViewsAUGone);
    return self;
}
// the subs' timer runs only while the view is in a window and its plugin is alive
- (void)startTimer {
    if (_timer || !_au) return;
    __weak VIEW_CLASS *weak = self;
    _timer = [NSTimer timerWithTimeInterval:1.0 / 30 repeats:YES block:^(NSTimer *t) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)stopTimer { [_timer invalidate]; _timer = nil; }
- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) [self stopTimer]; }
- (void)viewDidMoveToWindow {
    if (!self.window) return;
    [self startTimer];
    __weak VIEW_CLASS *weak = self;           // FL has finished placing its frame by then
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (void)auGone:(AudioUnit)u { if (u == _au) { [self stopTimer]; _au = nullptr; _heardNote = -1; [self setNeedsDisplay:YES]; } }
// every call into the plugin goes through here: it runs only while the plugin is alive
- (BOOL)withAU:(const std::function<void(AudioUnit)> &)f { AudioUnit u = _au; return frost::live::with(u, [&] { f(u); }); }
- (void)dealloc {
    [_timer invalidate];
    if (_heardNote >= 0) { const int n = _heardNote; [self withAU:[&](AudioUnit u) { MusicDeviceMIDIEvent(u, 0x80, n, 0, 0); }]; }
    if (_listener) AUListenerDispose(_listener);
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---------------------------------------------------------------- values
- (float)get:(int)p { AudioUnitParameterValue v = 0; [self withAU:[&](AudioUnit u) { AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &v); }]; return v; }
- (int)side { return [self get:lam::kPlays] >= 0.5f ? lam::sideSounds : lam::side808; }
- (int)openShelf {          // the CD chosen on this side, else the one holding the loaded sound, else the first
    const int side = [self side]; if (_open[side] >= 0) return _open[side];
    const int cur = [self presentPreset];
    if (cur >= 0 && cur < lam::kNumPresets && lam::presetSide(cur) == side) return lam::presetShelf(cur);
    return sideShelves(side)[0];
}
- (int)page { const int s = [self side]; return std::max(0, std::min((int)pages(s).size() - 1, _page[s])); }
- (std::vector<Item>)items { return layout([self side], [self openShelf], [self page]); }
- (void)set:(int)p to:(float)v {
    const lam::Spec s = lam::spec(p);
    v = std::fmin(s.max, std::fmax(s.min, v));
    if (s.kind == lam::kindChoice) v = std::round(v);
    [self withAU:[&](AudioUnit u) { AudioUnitParameter ap = {u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
        AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0); }];   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    [self withAU:[&](AudioUnit u) { e.mArgument.mParameter = {u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
        AUEventListenerNotify(_listener, (__bridge void *)self, &e); }];
}
- (void)change:(int)p to:(float)v { [self gesture:p begin:YES]; [self set:p to:v]; [self gesture:p begin:NO]; }
- (float)norm:(int)p {
    const lam::Spec s = lam::spec(p); float n = ([self get:p] - s.min) / (s.max - s.min);
    switch (curve(p)) { case 1: return std::sqrt(std::fmax(0, n)); case 2: return std::log(std::fmax(1e-6f, [self get:p] / s.min)) / std::log(s.max / s.min); default: return n; }
}
- (float)valueAt:(float)n of:(int)p {
    const lam::Spec s = lam::spec(p); n = std::fmin(1, std::fmax(0, n));
    switch (curve(p)) { case 1: return s.min + (s.max - s.min) * n * n; case 2: return s.min * std::pow(s.max / s.min, n); default: return s.min + (s.max - s.min) * n; }
}
- (NSString *)valueText:(int)p {
    const lam::Spec s = lam::spec(p); float v = [self get:p];
    if (s.kind == lam::kindChoice) return @(s.choices[std::max(0, std::min((int)s.max, (int)std::lround(v)))]);
    if (!strcmp(s.unit, "Hz")) return v >= 1000 ? [NSString stringWithFormat:@"%.1fk", v / 1000] : [NSString stringWithFormat:@"%.*f Hz", v < 10 ? 1 : 0, v];
    if (!strcmp(s.unit, "ms")) return v >= 1000 ? [NSString stringWithFormat:@"%.2f s", v / 1000] : [NSString stringWithFormat:@"%.*f ms", v < 10 ? 1 : 0, v];
    if (!strcmp(s.unit, "s")) return [NSString stringWithFormat:@"%.2f s", v];
    if (!strcmp(s.unit, "dB")) return [NSString stringWithFormat:@"%+.1f dB", v];
    if (!strcmp(s.unit, "st") || !strcmp(s.unit, "oct") || !strcmp(s.unit, "ct")) return [NSString stringWithFormat:@"%+.*f %s", std::fabs(v - std::round(v)) < 0.01 ? 0 : 1, v, s.unit];
    if (s.max <= 1.0001f && s.min >= -1.0001f) return [NSString stringWithFormat:@"%.0f%%", v * 100];
    if (!*s.unit) return std::fabs(v - std::round(v)) < 0.005f ? [NSString stringWithFormat:@"%.0f", v] : [NSString stringWithFormat:@"%.2f", v];
    return [NSString stringWithFormat:@"%.*f %s", v < 10 ? 1 : 0, v, s.unit];
}
- (int)presentPreset {
    AUPreset pr{-1, nullptr}; UInt32 sz = sizeof pr; OSStatus r = -1;
    [self withAU:[&](AudioUnit u) { r = AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, &sz); }];
    if (r != noErr) return -1;
    if (pr.presetName) CFRelease(pr.presetName);
    return (int)pr.presetNumber;
}
- (void)loadSound:(int)i {
    [self withAU:[&](AudioUnit au) { [self loadSound:i into:au]; }];
    [self setNeedsDisplay:YES];
}
- (void)loadSound:(int)i into:(AudioUnit)au {                  // called only with the plugin alive (loadSound:)
    AUPreset pr{i, nullptr};
    AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
    for (int p = 0; p < lam::kNumParams; p++) {               // the host's own knobs and automation see the new values
        AudioUnitParameter ap = {au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &ap);
    }
    if (_hear) {                                               // and you hear it: an 808 on C2, the rest on middle C
        if (_heardNote >= 0) MusicDeviceMIDIEvent(au, 0x80, _heardNote, 0, 0);
        const int note = lam::presetSide(i) == lam::side808 ? 36 : 60, serial = ++_heardSerial;
        const int shelf = lam::presetShelf(i); const double hold = (shelf == lam::kShelves808 + fsyn::gDJ || shelf == lam::kShelves808 + fsyn::gRisers || shelf == lam::kShelves808 + fsyn::gPads) ? 1.5 : 0.6;
        MusicDeviceMIDIEvent(au, 0x90, note, 100, 0); _heardNote = note;
        __weak VIEW_CLASS *weak = self;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(hold * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ [weak letGo:serial]; });
    }
}
- (void)letGo:(int)serial { if (serial == _heardSerial && _heardNote >= 0) { const int n = _heardNote; [self withAU:[&](AudioUnit u) { MusicDeviceMIDIEvent(u, 0x80, n, 0, 0); }]; _heardNote = -1; } }

// for the checks: where a thing is drawn (kind as above, id = side, sound number, control id or page), and which page a control is on
- (NSValue *)rectOfKind:(NSNumber *)k item:(NSNumber *)i {
    for (const Item &it : [self items]) if (it.kind == k.intValue && it.id == i.intValue) return [NSValue valueWithRect:it.r];
    return [NSValue valueWithRect:NSZeroRect];
}
- (NSNumber *)pageOfControl:(NSNumber *)i { return @(pageOf(i.intValue)); }
- (NSNumber *)pageCount:(NSNumber *)side { return @((int)pages(side.intValue).size()); }
- (NSArray *)controlsOnPage:(NSNumber *)p side:(NSNumber *)s {
    NSMutableArray *a = [NSMutableArray array];
    const auto &ps = pages(s.intValue); if (p.intValue < 0 || p.intValue >= (int)ps.size()) return a;
    for (auto &r : ps[p.intValue].rows) for (int id : r) [a addObject:@(id)];
    return a;
}

// ---------------------------------------------------------------- the subs
- (NSRect)subsRect { return NSInsetRect(rect4(kTrunkConeCrop), -8, -8); }
- (void)tick {
    LamMeter m{}; UInt32 sz = sizeof m; float level = 0;
    OSStatus r = -1; AudioUnit was = _au;
    if (!frost::live::with(was, [&] { r = AudioUnitGetProperty(was, kLamProperty_Meter, kAudioUnitScope_Global, 0, &m, &sz); })) { [self auGone:was]; return; }
    if (r == noErr && m.count != _lastCount) { _lastCount = m.count; level = m.level; }
    const float target = std::fmin(1.0f, std::sqrt(level) * 1.6f), pump0 = _pump, ring0 = _ring;
    _pump = target > _pump ? target : _pump * 0.8f;           // jumps out on a hit, falls back
    _ring = _ring * 0.9f + target * 0.1f;
    if (_pump < 0.01f) _pump = 0; if (_ring < 0.01f) _ring = 0;   // and comes to rest: in silence nothing redraws
    if (_pump != pump0 || _ring != ring0) [self setNeedsDisplayInRect:[self subsRect]];
}
- (void)drawSubs {
    const int k = std::max(0, std::min(kTrunkConeFrames - 1, (int)std::lround(_pump * (kTrunkConeFrames - 1))));
    const NSRect cr = rect4(kTrunkConeCrop);
    for (const TrunkSub &s : kTrunkSubs) {
        if (_cone[k]) {                                         // the cone pushed out by the level, a touch bigger as it comes
            [NSGraphicsContext saveGraphicsState];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(s.cx - s.rx, s.cy - s.ry, 2 * s.rx, 2 * s.ry)] addClip];
            const CGFloat g = 1 + 0.035 * _pump;
            NSRect d = NSMakeRect(s.cx + (cr.origin.x - s.cx) * g, s.cy + (cr.origin.y - s.cy) * g, cr.size.width * g, cr.size.height * g);
            [_cone[k] drawInRect:d fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
            [NSGraphicsContext restoreGraphicsState];
        }
        if (_ring > 0) {                                        // the iced rim glows with the sound
            const CGFloat ro = s.outer * kTrunkRingMid;
            NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(s.cx - ro, s.cy - ro, 2 * ro, 2 * ro)];
            b.lineWidth = s.outer * (1 - kTrunkRingMid) * 1.6; [rgb(cIce, std::min(0.45f, 0.6f * _ring)) setStroke]; [b stroke];
        }
    }
}

// ---------------------------------------------------------------- drawing
- (void)drawKnob:(const Item &)it {
    const NSRect r = it.r; const CGFloat cx = NSMidX(r), cy = NSMidY(r), rad = r.size.width / 2;
    const float n = std::fmin(1, std::fmax(0, [self norm:it.id]));
    const lam::Spec s = lam::spec(it.id);
    const CGFloat a0 = 225, a1 = -45;                          // degrees, flipped view: the turn runs from lower left over the top to lower right
    auto arc = [&](CGFloat from, CGFloat to, int c, CGFloat w) {
        NSBezierPath *b = [NSBezierPath bezierPath];
        [b appendBezierPathWithArcWithCenter:NSMakePoint(cx, cy) radius:rad + 4 startAngle:-from endAngle:-to clockwise:from < to];
        b.lineWidth = w; b.lineCapStyle = NSLineCapStyleRound; [rgb(c) setStroke]; [b stroke];
    };
    arc(a0, a1, cTrack, 3);
    const CGFloat zero = (s.min < 0 && s.max > 0) ? [self normOfValue:0 of:it.id] : 0;   // a control that goes both ways lights from its middle
    const CGFloat az = a0 + (a1 - a0) * zero, an = a0 + (a1 - a0) * n;
    if (std::fabs(an - az) > 0.5) arc(std::max(az, an), std::min(az, an), cCyan, 3);
    if (_knob) [_knob drawInRect:NSInsetRect(r, -2, -2) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    else { [rgb(0xc8ced6) setFill]; [[NSBezierPath bezierPathWithOvalInRect:r] fill]; }
    // the pointer: a dark notch with a light edge, readable on the glittering cap
    const CGFloat ang = an * M_PI / 180; const CGFloat dx = std::cos(ang), dy = -std::sin(ang);
    NSBezierPath *p = [NSBezierPath bezierPath]; [p moveToPoint:NSMakePoint(cx + dx * rad * 0.18, cy + dy * rad * 0.18)]; [p lineToPoint:NSMakePoint(cx + dx * rad * 0.86, cy + dy * rad * 0.86)];
    p.lineCapStyle = NSLineCapStyleRound; p.lineWidth = 5; [rgb(cIce) setStroke]; [p stroke];
    p.lineWidth = 2.6; [rgb(cInk) setStroke]; [p stroke];
}
- (CGFloat)normOfValue:(float)v of:(int)p { const lam::Spec s = lam::spec(p); return (v - s.min) / (s.max - s.min); }
- (void)drawRect:(NSRect)dirty {
    if (_trunk) [_trunk drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
    else { [rgb(0x2a2b2d) setFill]; fill(self.bounds); }
    [self drawSubs];
    if (!NSIntersectsRect(dirty, NSMakeRect(0, 0, W, H)) || NSContainsRect([self subsRect], dirty)) return;
    const int side = [self side], cur = [self presentPreset], open = [self openShelf], page = [self page];
    std::vector<Item> items = [self items];
    // the amp's little screen
    const NSRect scr = screenRect();
    box(scr, cLCD, cCyanDim, 3, 0.96, 1);
    fitText(up(lam::shelfName(open)), scr.origin.x + 6, scr.origin.y + 4, 10.5, scr.size.width - 72, rgb(cCyan), 0, NSFontWeightHeavy);
    [rgb(cCyanDim) setFill]; fill(NSMakeRect(scr.origin.x + 4, scr.origin.y + 20, scr.size.width - 8, 1));
    // words for the room's grey floor: how the window works
    text(@"DRAG A KNOB UP OR DOWN  ·  DOUBLE-CLICK IT: BACK TO ITS START  ·  CLICK A CD TO OPEN IT", 22, H - 24, 10, rgb(cRoom), 0, NSFontWeightSemibold);
    for (const Item &it : items) {
        switch (it.kind) {
            case itPlays: {                    // the licence plate: the chosen side light with a bar under it
                const bool on = it.id == side;
                box(it.r, on ? cIce : cInk, on ? cIce : cCyanDim, 3, on ? 1 : 0.9);
                text(it.id == lam::side808 ? @"808s" : @"TRAP SOUNDS", NSMidX(it.r), NSMidY(it.r) - 10, 13.5, rgb(on ? cInk : cCyan), 2, NSFontWeightHeavy);
                if (on) { [rgb(cInk) setFill]; fill(NSMakeRect(it.r.origin.x + 10, NSMaxY(it.r) - 7, it.r.size.width - 20, 2.5)); }
                break;
            }
            case itShelf: {                    // a CD's sticker: the open one light, pointing at the amp's screen
                const bool on = it.id == open, holds = cur >= 0 && cur < lam::kNumPresets && lam::presetShelf(cur) == it.id;
                box(it.r, on ? cIce : cInk, on ? cIce : cCyanDim, it.r.size.height / 2, on ? 1 : 0.82);
                fitText(up(lam::shelfName(it.id)), NSMidX(it.r), NSMidY(it.r) - 8, 11, it.r.size.width - 30, rgb(on ? cInk : cCyan), 2, NSFontWeightHeavy);
                const CGFloat mx = NSMaxX(it.r) - 11, my = NSMidY(it.r);
                if (holds) { [rgb(on ? cInk : cIce) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(mx - 4.5, my - 4.5, 9, 9)] fill]; }
                if (on) { NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(NSMaxX(it.r) + 2, my - 6)]; [t lineToPoint:NSMakePoint(NSMaxX(it.r) + 9, my)]; [t lineToPoint:NSMakePoint(NSMaxX(it.r) + 2, my + 6)]; [t closePath]; [rgb(cIce) setFill]; [t fill]; }
                break;
            }
            case itPage: {                     // the amp's page buttons
                const bool on = it.id == page;
                box(it.r, on ? cIce : cInk, on ? cIce : cCyanDim, 3, on ? 1 : 0.7);
                fitText(@(pages(side)[it.id].name), NSMidX(it.r), it.r.origin.y + 2, 10, it.r.size.width - 6, rgb(on ? cInk : cCyan), 2, NSFontWeightHeavy);
                break;
            }
            case itSound: {                    // a disc and the name; the loaded one is a light bar with a filled disc
                const bool on = it.id == cur;
                if (on) box(it.r, cIce, -1, 3);
                const CGFloat d = std::min<CGFloat>(10, it.r.size.height - 5), dx = it.r.origin.x + 4, dy = NSMidY(it.r) - d / 2;
                NSBezierPath *disc = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(dx, dy, d, d)];
                if (on) { [rgb(cInk) setFill]; [disc fill]; }
                else { [rgb(cCyanDim) setStroke]; disc.lineWidth = 1.3; [disc stroke]; }
                fitText(@(lam::presetName(it.id)), dx + d + 6, NSMidY(it.r) - 7.5, 10.5, NSMaxX(it.r) - (dx + d + 6) - 3, rgb(on ? cInk : cIce), 0, on ? NSFontWeightHeavy : NSFontWeightSemibold);
                break;
            }
            case itHear: {                     // HEAR on the screen's corner: light with a tick when on
                box(it.r, _hear ? cIce : cLCD, _hear ? cIce : cCyanDim, 3);
                const NSRect cb = NSMakeRect(it.r.origin.x + 4, NSMidY(it.r) - 4.5, 9, 9);
                if (_hear) { [rgb(cInk) setStroke]; NSBezierPath *t = [NSBezierPath bezierPath]; t.lineWidth = 2; [t moveToPoint:NSMakePoint(cb.origin.x, cb.origin.y + 4.5)]; [t lineToPoint:NSMakePoint(cb.origin.x + 3.5, cb.origin.y + 8.5)]; [t lineToPoint:NSMakePoint(cb.origin.x + 9, cb.origin.y + 0.5)]; [t stroke]; }
                else { NSBezierPath *o = [NSBezierPath bezierPathWithRect:cb]; o.lineWidth = 1.2; [rgb(cCyanDim) setStroke]; [o stroke]; }
                text(_hear ? @"HEAR" : @"QUIET", it.r.origin.x + 16, it.r.origin.y + 1, 9.5, rgb(_hear ? cInk : cCyan), 0, NSFontWeightHeavy);
                break;
            }
            case itBar: {                      // a knob: its name above in cyan, its value under it
                const NSRect sl = slotOf(it, items);
                fitText(up(lam::shortName(it.id)), NSMidX(sl), sl.origin.y, 9, sl.size.width - 2, rgb(cCyan), 2, NSFontWeightHeavy);
                [self drawKnob:it];
                fitText([self valueText:it.id], NSMidX(sl), NSMaxY(it.r) + 4, 9, sl.size.width - 2, rgb(cIce), 2, NSFontWeightSemibold);
                break;
            }
            case itStepMid: {                  // a choice: its name above, the chosen word in a little readout
                const NSRect sl = slotOf(it, items);
                fitText(up(lam::shortName(it.id)), NSMidX(sl), sl.origin.y + 5, 9, sl.size.width - 2, rgb(cCyan), 2, NSFontWeightHeavy);
                const NSRect ro = NSMakeRect(sl.origin.x, it.r.origin.y, sl.size.width, it.r.size.height);
                box(ro, cLCD, cCyanDim, 3);
                fitText([self valueText:it.id], NSMidX(it.r), it.r.origin.y + 3, 10, it.r.size.width - 2, rgb(cIce), 2, NSFontWeightHeavy);
                break;
            }
            case itStepL: case itStepR: {
                const CGFloat mx = NSMidX(it.r), my = NSMidY(it.r), s = it.kind == itStepL ? -1 : 1;
                NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(mx + 4 * s, my)]; [t lineToPoint:NSMakePoint(mx - 3 * s, my - 5)]; [t lineToPoint:NSMakePoint(mx - 3 * s, my + 5)]; [t closePath];
                [rgb(cCyan) setFill]; [t fill];
                break;
            }
        }
    }
}

// ---------------------------------------------------------------- the mouse
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    std::vector<Item> items = [self items];
    const Item *it = nullptr;
    for (const Item &i : items) if (NSPointInRect(p, i.kind == itBar ? NSInsetRect(i.r, -6, -6) : i.r)) { it = &i; break; }
    if (!it) return;
    switch (it->kind) {
        case itPlays: [self change:lam::kPlays to:(float)it->id]; break;
        case itSound: [self loadSound:it->id]; break;
        case itHear: _hear = !_hear; [self setNeedsDisplay:YES]; break;
        case itShelf: _open[[self side]] = it->id; [self setNeedsDisplay:YES]; break;
        case itPage: _page[[self side]] = it->id; [self setNeedsDisplay:YES]; break;
        case itStepL: case itStepR: case itStepMid: {
            const lam::Spec s = lam::spec(it->id); const int n = (int)s.max + 1, v = (int)std::lround([self get:it->id]);
            [self change:it->id to:(float)((v + (it->kind == itStepL ? n - 1 : 1)) % n)];
            break;
        }
        case itBar:
            if (e.clickCount >= 2) { [self change:it->id to:lam::spec(it->id).def]; break; }
            _drag = it->id; _dragY0 = p.y; _dragN0 = [self norm:_drag];
            [self gesture:_drag begin:YES];
            break;
    }
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const CGFloat fine = (e.modifierFlags & NSEventModifierFlagShift) ? 0.2 : 1;   // shift: slow
    [self set:_drag to:[self valueAt:_dragN0 + (_dragY0 - p.y) / kDragPx * fine of:_drag]];
}
- (void)mouseUp:(NSEvent *)e { if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; } }
- (void)scrollWheel:(NSEvent *)e {                     // a wheel over a knob turns it
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    for (const Item &i : [self items]) if (i.kind == itBar && NSPointInRect(p, NSInsetRect(i.r, -6, -6))) {
        [self change:i.id to:[self valueAt:[self norm:i.id] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.004 : 0.04) of:i.id]];
        return;
    }
    [super scrollWheel:e];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"LOOK AT ME"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
