// FROST EQ's own window, drawn in code, laid out like the three pictures he took of a vocal EQ (2026-11-20): a header
// (undo, redo, the FROST drawer, power), a row for the voice type + LEARN, the starting point and the spectrum, the
// meters and trims down both sides, an octave ruler over the graph with the voice's range shaded, coloured numbered
// markers whose SHAPE is their kind, a button for every band under the graph, and one strip at the bottom for the
// chosen band: Frequency (+ TRACK the note), Q, Shape, Gain, Threshold, Range, Attack, Release, Side chain, On, Solo.
// Everything else (mid/side, auto level, clean master, colour, hold to hear, solo plays, the 808 / kick helper) is in
// the FROST drawer, opened from the header.
//
// In the graph: DOUBLE-CLICK to add a band; PRESS AND HOLD a marker to hear only what it touches (Cmd: drag without
// hearing); press on empty graph for the SEARCHLIGHT; SCROLL for width; OPTION-click deletes; double-click a marker
// switches it off and on; dragging a band that is off switches it on; right-click for its menu.
// He is colour-blind: every band carries its NUMBER (or its cut / notch / AIR sign) and its kind's SHAPE as well as a
// colour; chosen = filled with dark writing, the rest = outlined; off = dashed and dim; every switch says ON or OFF.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../src/eq_params.h"
#include "eq_link.h"
#include "host_window.h"   // copied from FrostTrap/au (2026-11-20): keep the window and FL's frame on FL's full-screen desktop
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

using namespace frosteq;

#define VIEW_CLASS FrostEQView_1
#define FACTORY_CLASS FrostEQViewFactory_1

static const CGFloat W = 900, H = 600;
static const CGFloat GX = 120, GY = 106, GW = 650, GH = 244;          // the graph
static const CGFloat RY = 86;                                          // the octave ruler, over it
static const CGFloat BY = 372;                                         // the band buttons, under it
static const CGFloat PY = 404;                                         // the strip at the bottom
static const CGFloat MT = 104, MB = 262;                               // the side meters' top and bottom (0 .. -60 dB)
static const double FLO = 16, FHI = 25000;                             // the graph's ends
static const CGFloat kDbRange = 18;

static NSColor *rgb(int c, CGFloat a = 1) { return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.0 green:((c >> 8) & 255) / 255.0 blue:(c & 255) / 255.0 alpha:a]; }
static const int kBg = 0x2b2d32, kHead = 0x222428, kGraph = 0x1c1e23, kVoice = 0x26324a, kPanel = 0x26282d, kLine = 0x3b3e45,
                 kTxt = 0xe8eaee, kDim = 0x9da1ab, kVal = 0x6fdc8c, kBlue = 0x5fb0ff, kInk = 0x111216, kIce = 0x8fd3ff;
// the bands' colours, lightest to darkest steps apart as well as hue apart; a band is never told by colour alone
static const int kBandCol[6] = {0xff7a5c, 0xffb347, 0xf4e04d, 0x5fd27a, 0x4fa9ff, 0xc58bff};
static const int kSignCol = 0xd9dde5;   // cuts, the notch and AIR

static NSFont *font(CGFloat size, NSFontWeight w, bool italic = false) {
    NSFont *f = [NSFont systemFontOfSize:size weight:w];
    if (italic) f = [[NSFontManager sharedFontManager] convertFont:f toHaveTrait:NSItalicFontMask];
    return f;
}
// align: 0 left, 1 right, 2 centre; y is the top of the text
static CGFloat text(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align = 0, NSFontWeight w = NSFontWeightSemibold, CGFloat kern = 0, bool italic = false) {
    NSDictionary *a = @{NSFontAttributeName: font(size, w, italic), NSForegroundColorAttributeName: c, NSKernAttributeName: @(kern)};
    NSSize sz = [s sizeWithAttributes:a];
    CGFloat x0 = align == 1 ? x - sz.width : align == 2 ? x - sz.width / 2 : x;
    [s drawAtPoint:NSMakePoint(x0, y) withAttributes:a];
    return sz.width;
}
static CGFloat textW(NSString *s, CGFloat size, NSFontWeight w = NSFontWeightSemibold) { return [s sizeWithAttributes:@{NSFontAttributeName: font(size, w)}].width; }
static void fill(NSRect r) { NSRectFillUsingOperation(r, NSCompositingOperationSourceOver); }
static void rrect(NSRect r, CGFloat rad, NSColor *f, NSColor *s = nil, CGFloat lw = 1.5) {
    NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, lw / 2, lw / 2) xRadius:rad yRadius:rad];
    if (f) { [f setFill]; [p fill]; }
    if (s) { [s setStroke]; p.lineWidth = lw; [p stroke]; }
}
static void line(CGFloat x0, CGFloat y0, CGFloat x1, CGFloat y1, NSColor *c, CGFloat w = 1) {
    NSBezierPath *p = [NSBezierPath bezierPath]; [p moveToPoint:NSMakePoint(x0, y0)]; [p lineToPoint:NSMakePoint(x1, y1)]; p.lineWidth = w; p.lineCapStyle = NSLineCapStyleRound; [c setStroke]; [p stroke];
}
static NSString *hzLong(double f) { return f < 10000 ? [NSString stringWithFormat:@"%.1f Hz", f] : [NSString stringWithFormat:@"%.0f Hz", f]; }
static NSString *hzShort(double f) { return f >= 1000 ? [NSString stringWithFormat:@"%.*f kHz", f >= 10000 ? 1 : 2, f / 1000] : [NSString stringWithFormat:@"%.0f Hz", f]; }

static double xToF(CGFloat x) { return FLO * std::pow(FHI / FLO, std::clamp((x - GX) / GW, 0.0, 1.0)); }
static CGFloat fToX(double f) { return GX + GW * std::log(std::max(1.0, f) / FLO) / std::log(FHI / FLO); }
static CGFloat dbToY(double d) { return GY + GH / 2 - std::clamp(d, -kDbRange - 2, kDbRange + 2) / kDbRange * (GH / 2 - 12); }
static double yToDb(CGFloat y) { return -(y - GY - GH / 2) / (GH / 2 - 12) * kDbRange; }
static CGFloat specY(float v) { return GY + GH - std::clamp((v + 90.0) / 90.0, 0.0, 1.0) * (GH - 6); }
static CGFloat meterY(double db) { return MT + (MB - MT) * std::clamp(-db / 60.0, 0.0, 1.0); }

// what a band looks like: its colour, its sign (number, or a cut / notch / AIR sign)
static bool isAir(const BandSet &b) { return b.type == HighShelf && b.freq >= 8000; }
static int bandColour(int b, const BandSet &x) { return (isCut(x.type) || x.type == Notch || isAir(x)) ? kSignCol : kBandCol[b % 6]; }

// ---------------------------------------------------------------- the controls
enum Hot { hNone, hUndo, hRedo, hDrawer, hPower, hVoice, hLearn, hStartL, hStartR, hStartMenu, hSpec, hBandBtn, hAdd,
           hTrack, hTrackMul, hShape, hSlope, hSideRad, hOn, hSolo, hKnob, hSlider,
           hDrawerClose, hChan, hDelete, hAuto, hClean, hHold, hListen, hThisL, hThisR, hCmpL, hCmpR, hCarve };
enum Knob { kFreqK, kQK, kAttK, kRelK, kMixK, kColourK, kNumKnobs };
enum Slider { sGain, sThr, sRange, sIn, sOut, kNumSliders };
static NSPoint knobAt(int k) { static const NSPoint p[kNumKnobs] = {{100, 488}, {262, 456}, {652, 456}, {734, 456}, {825, 340}, {214, 276}}; return p[k]; }
static CGFloat knobR(int k) { return k == kFreqK ? 38 : k == kMixK ? 19 : 20; }
// sliders: x, top, bottom
static void sliderAt(int s, CGFloat &x, CGFloat &y0, CGFloat &y1) {
    switch (s) {
        case sGain: x = 372; y0 = 434; y1 = 546; break;
        case sThr: x = 466; y0 = 434; y1 = 546; break;
        case sRange: x = 572; y0 = 434; y1 = 546; break;
        case sIn: x = 43; y0 = MT; y1 = MB; break;
        default: x = 825; y0 = MT; y1 = MB; break;
    }
}
static NSRect undoRect() { return NSMakeRect(704, 8, 26, 24); }
static NSRect redoRect() { return NSMakeRect(734, 8, 26, 24); }
static NSRect drawerBtn() { return NSMakeRect(766, 8, 82, 24); }
static NSRect powerRect() { return NSMakeRect(854, 6, 34, 28); }
static NSRect voiceRect() { return NSMakeRect(124, 47, 100, 24); }
static NSRect learnRect() { return NSMakeRect(230, 47, 72, 24); }
static NSRect startArrow(bool r) { return NSMakeRect(r ? 342 : 316, 47, 24, 24); }
static NSRect startName() { return NSMakeRect(372, 47, 214, 24); }
static NSRect specRect(int i) { return NSMakeRect(664 + i * 57, 47, 55, 24); }
static NSRect trackRect() { return NSMakeRect(156, 462, 56, 26); }
static NSRect trackMulRect() { return NSMakeRect(152, 492, 64, 20); }
static NSRect shapeRect(int t) { return NSMakeRect(188 + t * 25, 518, 24, 22); }
static NSRect slopeRect(int i) { return NSMakeRect(194 + i * 47, 546, 43, 18); }
static NSRect sideRect(int i) { return NSMakeRect(i ? 700 : 622, 524, i ? 82 : 76, 22); }
static NSRect onRect() { return NSMakeRect(806, 448, 74, 32); }
static NSRect soloRect() { return NSMakeRect(806, 500, 74, 32); }
// the drawer
static NSRect drawerRect() { return NSMakeRect(GX - 3, 80, GW + 13, 286); }
static NSRect drawerClose() { return NSMakeRect(GX + GW - 32, 88, 30, 24); }
static NSRect chanRect(int i) { return NSMakeRect(126 + i * 58, 146, 54, 28); }
static NSRect deleteRect() { return NSMakeRect(126, 184, 170, 26); }
static NSRect toggleRow(int i) { return NSMakeRect(318, 140 + i * 34, 220, 30); }
static NSRect listenRect(int i) { return NSMakeRect(318 + i * 112, 264, 108, 28); }
static NSRect arrowRect(int row, bool right) { return NSMakeRect(right ? 742 : 556, 158 + row * 56, 26, 26); }
static NSRect nameBox(int row) { return NSMakeRect(588, 158 + row * 56, 150, 26); }
static NSRect carveRect() { return NSMakeRect(556, 296, 212, 30); }

@interface VIEW_CLASS : NSView {
    AudioUnit _au;
    EqLink *_link;
    BOOL _dead;                       // set by eqPluginGone (frost::live::gone) the moment our plugin is freed
    AUEventListenerRef _listener;
    NSTimer *_timer;
    Analyzer *_an;
    float _pre[kBins], _post[kBins], _peer[kBins];
    float _inDb[2], _outDb[2];
    int _sel;
    int _drag, _dragIdx; NSPoint _from; float _fromA, _fromB; BOOL _turnedOn;
    int _audMode, _audBand; double _audFreq, _audQ;
    uint64_t _peerId; char _peerName[48]; BOOL _peerLive;
    int _start; BOOL _drawer;
    std::vector<float> _before; std::vector<std::vector<float>> _undo, _redo;
    double _learnUntil, _learnMsgUntil; float _learnLo, _learnHi; int _learnHits;
}
- (instancetype)initWithAU:(AudioUnit)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES]; }

@implementation VIEW_CLASS

// Every Frost EQ window that is open, so frost::live::gone() can mark a freed plugin's windows dead from inside its
// destructor, before its memory is freed (a plugin born later at the same address is then never taken for it).
static std::set<void *> &eqViews() { static std::set<void *> s; return s; }
static void eqPluginGone(void *au) {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock());
    for (void *p : eqViews()) { __unsafe_unretained VIEW_CLASS *v = (__bridge VIEW_CLASS *)p; if ((void *)v->_au == au) v->_dead = YES; }
}

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _sel = -1; _drag = 0; _audMode = 0; _audBand = -1; _audQ = 2; _start = 0; _drawer = NO;
    static std::once_flag once; std::call_once(once, [] { frost::live::onGone(eqPluginGone); });
    { std::lock_guard<std::recursive_mutex> g(frost::live::lock()); eqViews().insert((__bridge void *)self); }
    UInt32 sz = sizeof(EqLink *); EqLink *l = nullptr;
    if (AudioUnitGetProperty(_au, kEQProperty_Link, kAudioUnitScope_Global, 0, &l, &sz) == noErr && l && l->magic == kEQLinkMagic) { _link = l; }
    _an = new Analyzer();
    for (int i = 0; i < kBins; i++) _pre[i] = _post[i] = _peer[i] = -140;
    for (int c = 0; c < 2; c++) _inDb[c] = _outDb[c] = -90;
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (unsigned id : allIds()) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    AUPreset pr{-1, nullptr}; UInt32 ps = sizeof pr;
    if (AudioUnitGetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, &ps) == noErr) { if (pr.presetNumber >= 0 && pr.presetNumber < kNumStarts) _start = pr.presetNumber; if (pr.presetName) CFRelease(pr.presetName); }
    [self pickFirst];
    __weak VIEW_CLASS *weak = self;
    _timer = [NSTimer timerWithTimeInterval:1.0 / 30 repeats:YES block:^(NSTimer *) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    return self;
}
- (void)dealloc {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock());
    eqViews().erase((__bridge void *)self);
    [_timer invalidate];
    if (![self gone]) [self hear:0 band:-1];
    if (_listener) AUListenerDispose(_listener);
    delete _an;
}
// Is our plugin still alive? Once FL has freed it, stop the timer and the listener and forget the plugin for good.
// Callers hold frost::live::lock() so the plugin cannot be freed between this answer and their use of it.
- (BOOL)gone {
    if (!_au) return YES;
    if (!_dead && frost::live::alive().count((void *)_au)) return NO;
    [_timer invalidate]; _timer = nil;
    if (_listener) { AUListenerDispose(_listener); _listener = nullptr; }
    _au = nullptr; _link = nullptr; _drag = 0;
    [self setNeedsDisplay:YES];
    return YES;
}
- (BOOL)pluginGone { std::lock_guard<std::recursive_mutex> g(frost::live::lock()); return [self gone]; }
- (void)viewDidMoveToWindow {   // FL places its frame (the bar with the ✕) just after it adds the picture
    if (!self.window) return;
    __weak NSView *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)pickFirst {   // the first band that is on (the ready row's band 4 if it is there, as in his picture)
    _sel = -1;
    for (int b = 0; b < kMaxBands; b++) if ([self get:bandId(b, pUsed)] >= 0.5f && [self get:bandId(b, pOn)] >= 0.5f) { _sel = b; break; }
    if (_sel < 0) for (int b = 0; b < kMaxBands; b++) if ([self get:bandId(b, pUsed)] >= 0.5f) { _sel = b; break; }
}

// ---------------------------------------------------------------- values
- (float)get:(unsigned)id { AudioUnitParameterValue v = 0; std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return spec(id).def; AudioUnitGetParameter(_au, id, kAudioUnitScope_Global, 0, &v); return v; }
- (void)set:(unsigned)id to:(float)v {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    const ParamSpec &s = spec(id); v = std::fmin(s.max, std::fmax(s.min, v));
    if (s.unit == uToggle || s.unit == uList) v = std::round(v);
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);
    [self setNeedsDisplay:YES];
}
- (void)gesture:(unsigned)id begin:(BOOL)b {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (void)change:(unsigned)id to:(float)v { [self gesture:id begin:YES]; [self set:id to:v]; [self gesture:id begin:NO]; }
- (BOOL)isOn:(unsigned)id { return [self get:id] >= 0.5f; }
- (void)flip:(unsigned)id { [self change:id to:[self isOn:id] ? 0 : 1]; }
- (Settings)settings { return settingsFrom([self](unsigned id) { return [self get:id]; }); }
- (double)rate { return _link && _link->engine->rate() > 0 ? _link->engine->rate() : 48000; }
- (void)hear:(int)mode band:(int)b {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock());
    _audMode = mode; _audBand = b;
    if (_link && ![self gone]) { Audition a; a.mode = mode; a.band = b; a.freq = _audFreq; a.q = _audQ; _link->engine->shared.hold(a); }
    [self setNeedsDisplay:YES];
}
// undo / redo: every value, before each press that changed something
- (std::vector<float>)snapshot { std::vector<float> v; for (unsigned id : allIds()) v.push_back([self get:id]); return v; }
- (void)restore:(const std::vector<float> &)v {
    auto ids = allIds(); for (size_t i = 0; i < ids.size() && i < v.size(); i++) if ([self get:ids[i]] != v[i]) [self change:ids[i] to:v[i]];
    if (_sel >= 0 && ![self isOn:bandId(_sel, pUsed)]) [self pickFirst];
}
- (void)undo { if (_undo.empty()) return; _redo.push_back([self snapshot]); auto v = _undo.back(); _undo.pop_back(); [self restore:v]; }
- (void)redo { if (_redo.empty()) return; _undo.push_back([self snapshot]); auto v = _redo.back(); _redo.pop_back(); [self restore:v]; }
- (void)beginEdit { _before = [self snapshot]; }
- (void)endEdit { if (_before.empty()) return; if ([self snapshot] != _before) { _undo.push_back(_before); if (_undo.size() > 100) _undo.erase(_undo.begin()); _redo.clear(); } _before.clear(); }
// is the sound still the starting point's?
- (BOOL)startChanged {
    bool diff = false; const StartingPoint &sp = kStarts[_start];
    settingsTo(sp.bands, sp.n, [&](unsigned id, float v) { int b, p; splitId(id, b, p); if (p == pSolo) return; if (std::fabs([self get:id] - v) > 1e-3f * std::max(1.0f, std::fabs(v))) diff = true; });
    return diff;
}
- (void)loadStart:(int)n {
    [self beginEdit];
    _start = (n + kNumStarts) % kNumStarts;
    AUPreset pr{_start, nullptr}; AudioUnitSetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
    for (unsigned id : allIds()) { AudioUnitParameter ap = {_au, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0}; AUParameterListenerNotify(nullptr, nullptr, &ap); }
    [self pickFirst]; [self endEdit]; [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- the live sound, the meters, the singer, the other Frost EQs
- (void)tick {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    if (_link) {
        Shared &sh = _link->engine->shared; uint32_t w = sh.written.load(std::memory_order_acquire); float a[kBins];
        _an->compute(sh.pre, w, [self rate], a); for (int i = 0; i < kBins; i++) _pre[i] = std::max(a[i], _pre[i] - 1.5f);
        _an->compute(sh.post, w, [self rate], a); for (int i = 0; i < kBins; i++) _post[i] = std::max(a[i], _post[i] - 1.5f);
        for (int c = 0; c < 2; c++) {
            float i = sh.inPk[c].exchange(0), o = sh.outPk[c].exchange(0);
            _inDb[c] = std::max((float)(20 * std::log10(std::max(1e-6f, i))), _inDb[c] - 1.2f);
            _outDb[c] = std::max((float)(20 * std::log10(std::max(1e-6f, o))), _outDb[c] - 1.2f);
        }
        Peer ps[32]; int n = _link->board->peers(ps, 32); _peerLive = NO;
        int want = (int)std::lround([self get:gCompare]);
        for (int i = 0; i < n && !_peerLive; i++) if (ps[i].id == _peerId) { _peerLive = YES; std::memcpy(_peer, ps[i].bins, sizeof _peer); std::memcpy(_peerName, ps[i].name, sizeof _peerName); }
        if (!_peerLive && want > 0) for (int i = 0; i < n && !_peerLive; i++) if (ps[i].label == want) { _peerId = ps[i].id; _peerLive = YES; std::memcpy(_peer, ps[i].bins, sizeof _peer); std::memcpy(_peerName, ps[i].name, sizeof _peerName); }
        // LEARN: listen to the singer for 4 s, keep the lowest and highest notes heard
        double now = [NSDate timeIntervalSinceReferenceDate];
        if (_learnUntil > 0) {
            sh.wantPitch.store(400, std::memory_order_relaxed);
            float hz = sh.pitchHz.load(), conf = sh.pitchConf.load();
            if (hz > 40 && hz < 2000 && conf > 0.6f) { _learnLo = std::min(_learnLo, hz); _learnHi = std::max(_learnHi, hz); _learnHits++; }
            if (now >= _learnUntil) {
                _learnUntil = 0;
                if (_learnHits >= 8) { [self beginEdit]; [self change:gVoiceLo to:_learnLo / 1.06f]; [self change:gVoiceHi to:_learnHi * 1.06f]; [self change:gVoice to:7]; [self endEdit]; }
                else _learnMsgUntil = now + 2.5;
            }
        }
    }
    [self setNeedsDisplay:YES];
}
- (std::vector<Peer>)peers { std::vector<Peer> v(32); int n = _link ? _link->board->peers(v.data(), 32) : 0; v.resize(n); return v; }
- (Clash)clash { Clash c; if (_peerLive) c = findClash(_post, _peer); return c; }

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock());
    if ([self gone]) {   // FL freed the plugin but kept its window
        [rgb(kBg) setFill]; fill(self.bounds);
        text(@"THIS FROST EQ WAS CLOSED", W / 2, H / 2 - 20, 20, rgb(kTxt), 2, NSFontWeightHeavy, 1.5);
        text(@"close this window and open the EQ again from the mixer", W / 2, H / 2 + 12, 13, rgb(kDim), 2, NSFontWeightMedium);
        return;
    }
    Settings s = [self settings]; double sr = [self rate];
    [rgb(kBg) setFill]; fill(self.bounds);
    [self drawHeader:s];
    [self drawMeters:s];
    [self drawGraph:s rate:sr];
    [self drawButtonRow:s];
    [self drawStrip:s];
    if (_drawer) [self drawDrawer:s];
}

static void iconUndo(NSRect r, bool redo, NSColor *c) {     // a round arrow: three quarters of a ring, its head at the top
    NSPoint m = NSMakePoint(NSMidX(r), NSMidY(r) + 1); CGFloat rad = 8, s = redo ? -1 : 1;
    NSBezierPath *p = [NSBezierPath bezierPath];
    for (int i = 0; i <= 24; i++) { double a = (-90 - s * 40 + s * (-290.0 * i / 24)) * M_PI / 180; NSPoint q = NSMakePoint(m.x + rad * std::cos(a), m.y + rad * std::sin(a)); if (i) [p lineToPoint:q]; else [p moveToPoint:q]; }
    p.lineWidth = 2.6; p.lineCapStyle = NSLineCapStyleRound; p.lineJoinStyle = NSLineJoinStyleRound; [c setStroke]; [p stroke];
    double a0 = (-90 - s * 40) * M_PI / 180; NSPoint e = NSMakePoint(m.x + rad * std::cos(a0), m.y + rad * std::sin(a0));
    NSBezierPath *h = [NSBezierPath bezierPath]; [h moveToPoint:NSMakePoint(e.x - s * 1, e.y - 6)]; [h lineToPoint:NSMakePoint(e.x + s * 6, e.y + 1)]; [h lineToPoint:NSMakePoint(e.x - s * 3, e.y + 4)]; [h closePath];
    [c setFill]; [h fill];
}
static void iconGear(NSPoint c, NSColor *col) {
    NSBezierPath *p = [NSBezierPath bezierPath];
    for (int i = 0; i < 16; i++) { double a = i * M_PI / 8, r = (i % 2) ? 5.0 : 7.5; NSPoint q = NSMakePoint(c.x + r * std::cos(a), c.y + r * std::sin(a)); if (i) [p lineToPoint:q]; else [p moveToPoint:q]; }
    [p closePath]; [col setFill]; [p fill];
    [rgb(kHead) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - 2.6, c.y - 2.6, 5.2, 5.2)] fill];
}
static void iconPower(NSRect r, bool on) {
    NSPoint m = NSMakePoint(NSMidX(r), NSMidY(r) + 1);
    if (on) { [rgb(kIce) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSInsetRect(r, 4, 1)] fill]; }
    else { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(r, 4.5, 1.5)]; o.lineWidth = 1.5; [rgb(kDim) setStroke]; [o stroke]; }
    NSColor *c = on ? rgb(kInk) : rgb(kDim);
    NSBezierPath *p = [NSBezierPath bezierPath]; [p appendBezierPathWithArcWithCenter:m radius:7 startAngle:-50 endAngle:230 clockwise:NO];
    p.lineWidth = 2.2; p.lineCapStyle = NSLineCapStyleRound; [c setStroke]; [p stroke];
    line(m.x, m.y - 9, m.x, m.y - 1, c, 2.2);
}
static void snowflake(NSPoint c, CGFloat r, NSColor *col) {
    for (int i = 0; i < 6; i++) { double a = i * M_PI / 3; NSPoint e = NSMakePoint(c.x + r * std::cos(a), c.y + r * std::sin(a)); line(c.x, c.y, e.x, e.y, col, 2);
        for (int s = -1; s <= 1; s += 2) { double b = a + s * 0.6; NSPoint m = NSMakePoint(c.x + r * 0.6 * std::cos(a), c.y + r * 0.6 * std::sin(a)); line(m.x, m.y, m.x + r * 0.35 * std::cos(b), m.y + r * 0.35 * std::sin(b), col, 1.6); } }
}
// a radio button: the chosen one is a filled dot and bright words; the rest a ring and dim words
static void radio(NSRect r, NSString *label, bool on, int col = kBlue) {
    NSRect dot = NSMakeRect(r.origin.x + 2, NSMidY(r) - 7, 14, 14);
    if (on) { [rgb(col) setFill]; [[NSBezierPath bezierPathWithOvalInRect:dot] fill]; [rgb(kTxt) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSInsetRect(dot, 4.5, 4.5)] fill]; }
    else { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(dot, 1, 1)]; o.lineWidth = 1.5; [rgb(kDim) setStroke]; [o stroke]; }
    text(label, r.origin.x + 21, NSMidY(r) - 8, 12, on ? rgb(kTxt) : rgb(kDim), 0, on ? NSFontWeightBold : NSFontWeightMedium);
}
// a button: chosen = filled with dark writing; otherwise outlined with light writing
static void button(NSRect r, NSString *s, bool chosen, CGFloat size = 12, bool dim = false, int col = 0x4a4e57) {
    while (size > 8 && textW(s, size, NSFontWeightBold) > r.size.width - 10) size -= 0.5;
    if (chosen) rrect(r, 5, rgb(col == 0x4a4e57 ? kTxt : col), nil);
    else rrect(r, 5, rgb(0x34373d), rgb(col == 0x4a4e57 ? 0x5a5e68 : col, dim ? 0.35 : 1), 1.5);
    text(s, NSMidX(r), NSMidY(r) - size * 0.62, size, chosen ? rgb(kInk) : rgb(kTxt, dim ? 0.35 : 1), 2, NSFontWeightBold);
}
- (void)drawHeader:(const Settings &)s {
    [rgb(kHead) setFill]; fill(NSMakeRect(0, 0, W, 40));
    snowflake(NSMakePoint(24, 20), 11, rgb(kIce));
    text(@"FROST MILANO", 42, 13, 10, rgb(kDim), 0, NSFontWeightHeavy, 2);
    CGFloat w1 = text(@"FROST", -1000, 6, 22, rgb(kTxt), 0, NSFontWeightBold, 2.5), gap = 12, w2 = text(@"EQ", -1000, 6, 22, rgb(kTxt), 0, NSFontWeightBold, 2.5), x = W / 2 - (w1 + gap + w2) / 2;
    text(@"FROST", x, 6, 22, rgb(kTxt), 0, NSFontWeightBold, 2.5); text(@"EQ", x + w1 + gap, 6, 22, rgb(kIce), 0, NSFontWeightBold, 2.5);
    iconUndo(undoRect(), false, rgb(kIce, _undo.empty() ? 0.3 : 1)); iconUndo(redoRect(), true, rgb(kIce, _redo.empty() ? 0.3 : 1));
    NSRect d = drawerBtn(); rrect(d, 5, _drawer ? rgb(kTxt) : rgb(0x34373d), _drawer ? nil : rgb(0x5a5e68));
    iconGear(NSMakePoint(d.origin.x + 14, NSMidY(d)), _drawer ? rgb(kInk) : rgb(kTxt));
    text(@"FROST", d.origin.x + 26, d.origin.y + 4, 12, _drawer ? rgb(kInk) : rgb(kTxt), 0, NSFontWeightHeavy, 1.5);
    iconPower(powerRect(), s.power);
    if (!s.power) text(@"OFF", NSMinX(powerRect()) - 4, 13, 11, rgb(kDim), 1, NSFontWeightHeavy);
    // the second row: the voice, the starting point, the spectrum
    [rgb(0x303237) setFill]; fill(NSMakeRect(0, 40, W, 38));
    [rgb(kLine) setFill]; fill(NSMakeRect(0, 78, W, 1));
    { NSRect ic = NSMakeRect(10, 47, 24, 24); rrect(ic, 5, rgb(kBlue));
      NSBezierPath *p = [NSBezierPath bezierPath]; for (int i = 0; i <= 16; i++) { CGFloat xx = ic.origin.x + 4 + i, yy = NSMidY(ic) - 6 * std::sin(i * 0.8) * std::exp(-std::fabs(i - 8) * 0.12); if (i) [p lineToPoint:NSMakePoint(xx, yy)]; else [p moveToPoint:NSMakePoint(xx, yy)]; }
      p.lineWidth = 1.8; [rgb(kTxt) setStroke]; [p stroke]; }
    text(@"Input Type", 40, 52, 12, rgb(kTxt), 0, NSFontWeightSemibold);
    int voice = std::clamp((int)std::lround([self get:gVoice]), 0, 7);
    NSString *vn = voice == 7 ? @"Your voice" : @(kVoiceNames[voice]);
    CGFloat vs = 12; while (vs > 8 && textW(vn, vs) > voiceRect().size.width - 18) vs -= 0.5;
    text(vn, voiceRect().origin.x + 2, NSMidY(voiceRect()) - vs * 0.62, vs, rgb(kBlue), 0, NSFontWeightSemibold);
    text(@"▾", NSMaxX(voiceRect()) - 4, NSMidY(voiceRect()) - 8, 11, rgb(kDim), 1);
    double now = [NSDate timeIntervalSinceReferenceDate];
    if (_learnUntil > 0) button(learnRect(), [NSString stringWithFormat:@"LISTEN %.0f", std::ceil(_learnUntil - now)], true, 11);
    else button(learnRect(), now < _learnMsgUntil ? @"NO NOTE" : @"Learn", false, 12);
    [rgb(kLine) setFill]; fill(NSMakeRect(308, 46, 1, 26));
    text(@"‹", NSMidX(startArrow(false)), 46, 20, rgb(kTxt), 2, NSFontWeightMedium); text(@"›", NSMidX(startArrow(true)), 46, 20, rgb(kTxt), 2, NSFontWeightMedium);
    NSString *sn = [NSString stringWithFormat:@"%@%s", [self startChanged] ? @"*" : @"", kStarts[_start].name];
    text(sn, NSMidX(startName()) - 8, 48, 18, rgb(kBlue), 2, NSFontWeightMedium, 0, true);
    text(@"▾", NSMaxX(startName()) - 4, 51, 12, rgb(kDim), 1);
    [rgb(kLine) setFill]; fill(NSMakeRect(596, 46, 1, 26));
    text(@"Spectrum", 606, 44, 11, rgb(kTxt), 0, NSFontWeightSemibold); text(@"Analyzer", 606, 58, 11, rgb(kTxt), 0, NSFontWeightSemibold);
    int sp = std::clamp((int)std::lround([self get:gSpectrum]), 0, 3);
    for (int i = 0; i < 4; i++) radio(specRect(i), @(kSpectrumNames[i]), sp == i);
}

- (void)drawMeters:(const Settings &)s {
    for (int side = 0; side < 2; side++) {
        CGFloat x, y0, y1; sliderAt(side ? sOut : sIn, x, y0, y1);
        const float *lv = side ? _outDb : _inDb;
        for (int c = 0; c < 2; c++) {
            NSRect bar = NSMakeRect(x - 6 + c * 7, MT, 5, MB - MT);
            [rgb(0x15161a) setFill]; fill(bar);
            CGFloat top = meterY(lv[c]);
            [rgb(lv[c] > -0.5 ? 0xffffff : 0xb9c7d8) setFill]; fill(NSMakeRect(bar.origin.x, top, 5, MB - top));
            NSRect clip = NSMakeRect(bar.origin.x, MT - 9, 5, 6);            // the clip box: lit (white) at full scale
            if (lv[c] > -0.1f) { [rgb(0xffffff) setFill]; fill(clip); } else { [rgb(0x4a4e57) setFill]; fill(clip); }
        }
        for (int d : {0, -10, -20, -30, -40, -50, -60}) {
            NSString *t = [NSString stringWithFormat:@"%d", d];
            if (side) text(t, x + 16, meterY(d) - 7, 11, rgb(kDim), 0, NSFontWeightMedium); else text(t, x - 14, meterY(d) - 7, 11, rgb(kDim), 1, NSFontWeightMedium);
        }
        // the trim on the meter: -24 .. +24 dB, 0 in the middle
        float v = side ? s.outDb : s.inDb; CGFloat hy = MB - (MB - MT) * (v + 24) / 48;
        rrect(NSMakeRect(x - 13, hy - 5, 26, 10), 3, rgb(0xd8dbe2), rgb(0x16171a), 1);
        [rgb(0x16171a) setFill]; fill(NSMakeRect(x - 8, hy - 0.5, 16, 1.2));
        text([NSString stringWithFormat:@"%.1f dB", v], x, MB + 6, 12, rgb(kTxt), 2, NSFontWeightSemibold);
        text(side ? @"OUT" : @"IN", x, MT - 16, 9, rgb(kDim), 2, NSFontWeightHeavy, 1);
    }
    text(@"Dry / Wet", 825, 292, 12, rgb(kTxt), 2, NSFontWeightSemibold);
    [self drawKnob:kMixK dim:false];
    text([NSString stringWithFormat:@"%.1f%%", s.mix * 100], 825, 364, 12, rgb(kTxt), 2, NSFontWeightSemibold);
}

- (void)drawGraph:(const Settings &)s rate:(double)sr {
    [rgb(kGraph) setFill]; fill(NSMakeRect(GX, RY, GW, GY + GH - RY));
    // the voice's range, shaded the whole height
    // the octave ruler: a tick a semitone, taller on C, and the octave's number in its middle (middle C starts octave 3)
    [rgb(0x15161a) setFill]; fill(NSMakeRect(GX, RY, GW, GY - RY - 2));
    // the voice's range, shaded the whole height, the ruler too
    int voice = std::clamp((int)std::lround([self get:gVoice]), 0, 7);
    if (voice > 0) { double lo = [self get:gVoiceLo], hi = [self get:gVoiceHi]; [rgb(0x4a78c8, 0.22) setFill]; fill(NSMakeRect(fToX(lo), RY, fToX(hi) - fToX(lo), GY + GH - RY)); [rgb(0x6a9ae8, 0.30) setFill]; fill(NSMakeRect(fToX(lo), RY, fToX(hi) - fToX(lo), GY - RY - 2));
        text(voice == 7 ? [NSString stringWithFormat:@"YOUR VOICE %.0f–%.0f Hz", lo, hi] : [NSString stringWithFormat:@"%s %.0f–%.0f Hz", kVoiceNames[voice], lo, hi], (fToX(lo) + fToX(hi)) / 2, GY + 6, 9, rgb(kBlue), 2, NSFontWeightHeavy, 1); }
    for (int n = -12 * 6; n < 12 * 7; n++) {
        double f = 261.6256 * std::pow(2.0, n / 12.0); if (f < FLO || f > FHI) continue;
        int k = ((n % 12) + 12) % 12; bool black = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
        if (black) { CGFloat x0 = fToX(f * std::pow(2.0, -0.3 / 12)), x1 = fToX(f * std::pow(2.0, 0.3 / 12)); [rgb(0x60646d) setFill]; fill(NSMakeRect(x0, RY + 2, std::max<CGFloat>(1.5, x1 - x0), 9)); }
        else if (k == 0) { [rgb(kDim, 0.9) setFill]; fill(NSMakeRect(std::round(fToX(f)), RY + 2, 1, 16)); }
    }
    for (int o = -1; o <= 9; o++) { double c = 261.6256 * std::pow(2.0, o - 3) * std::sqrt(2.0); if (c > FLO && c < FHI) text([NSString stringWithFormat:@"%d", o], fToX(c), RY + 4, 11, rgb(kTxt), 2, NSFontWeightMedium); }
    // the grid
    for (double f : {32., 64., 128., 250., 500., 1000., 2000., 4000., 8000., 16000.}) { [rgb(0xffffff, 0.09) setFill]; fill(NSMakeRect(std::round(fToX(f)), GY, 1, GH)); }
    for (int d : {-18, -12, -6, 0, 6, 12, 18}) {
        { [rgb(0xffffff, d == 0 ? 0.14 : 0.09) setFill]; fill(NSMakeRect(GX, std::round(dbToY(d)), GW, 1)); }   // a line every 6 dB, as in his picture
        text([NSString stringWithFormat:d > 0 ? @"+%d" : @"%d", d], GX - 8, dbToY(d) - 7, 11, rgb(kTxt), 1, NSFontWeightMedium);
    }
    for (double f : {16., 32., 64., 128., 250., 500., 1000., 2000., 4000., 8000., 16000., 25000.})
        text(f >= 1000 ? [NSString stringWithFormat:@"%gk", f / 1000] : [NSString stringWithFormat:@"%g", f], std::clamp(fToX(f), GX + 8, GX + GW - 12), GY + GH + 3, 11, rgb(kTxt), 2, NSFontWeightMedium);
    NSRect clip = NSMakeRect(GX, GY, GW, GH);
    [NSGraphicsContext saveGraphicsState]; NSRectClip(clip);
    // the sound: what comes in (dim fill), what goes out (line), as the SPECTRUM switch says
    int spec = std::clamp((int)std::lround([self get:gSpectrum]), 0, 3);
    auto specPath = [&](const float *v, bool closed) {
        NSBezierPath *p = [NSBezierPath bezierPath];
        for (int i = 0; i < kBins; i++) { NSPoint q = NSMakePoint(fToX(binFreq(i)), specY(v[i])); if (i == 0) { if (closed) [p moveToPoint:NSMakePoint(GX, GY + GH)], [p lineToPoint:q]; else [p moveToPoint:q]; } else [p lineToPoint:q]; }
        if (closed) { [p lineToPoint:NSMakePoint(GX + GW, GY + GH)]; [p closePath]; }
        return p;
    };
    if (spec == 1 || spec == 3) { [rgb(0x9fb2cc, 0.09) setFill]; [specPath(_pre, true) fill]; }
    if (spec == 2 || spec == 3) { NSBezierPath *p = specPath(_post, false); [rgb(0xc4d0e0, 0.45) setStroke]; p.lineWidth = 1.2; [p stroke]; }
    // the other track, and where the two fight
    if (_peerLive) {
        NSBezierPath *p = specPath(_peer, false); CGFloat dash[2] = {6, 5}; [p setLineDash:dash count:2 phase:0]; p.lineWidth = 1.6; [rgb(kTxt, 0.75) setStroke]; [p stroke];
        int top = 0; for (int i = 0; i < kBins; i++) if (_peer[i] > _peer[top]) top = i;
        text([NSString stringWithFormat:@"%s (THE OTHER TRACK, DASHED)", _peerName], fToX(binFreq(top)) + 8, specY(_peer[top]) - 18, 10, rgb(kTxt), 0, NSFontWeightHeavy);
        Clash c = [self clash];
        if (c.found) {
            CGFloat x0 = fToX(c.lo), x1 = fToX(c.hi);
            [NSGraphicsContext saveGraphicsState]; NSRectClip(NSMakeRect(x0, GY, x1 - x0, GH));
            [rgb(kTxt, 0.22) setStroke];
            for (CGFloat k = x0 - GH; k < x1; k += 9) line(k, GY + GH, k + GH, GY, rgb(kTxt, 0.22), 1.5);
            [NSGraphicsContext restoreGraphicsState];
            text([NSString stringWithFormat:@"THEY FIGHT HERE %@–%@", hzShort(c.lo), hzShort(c.hi)], x1 + 6, GY + 8, 10, rgb(kTxt), 0, NSFontWeightHeavy);
        }
    }
    [self drawSolo:s banner:NO];
    const float *dyn = nullptr; float dynNow[kMaxBands] = {}, trk[kMaxBands] = {};
    if (_link) { for (int b = 0; b < kMaxBands; b++) { dynNow[b] = _link->engine->shared.dynDb[b].load(std::memory_order_relaxed); trk[b] = _link->engine->shared.trackHz[b].load(std::memory_order_relaxed); } dyn = dynNow; }
    Settings live = s;   // tracking bands drawn where they are right now
    for (int b = 0; b < kMaxBands; b++) if (s.band[b].used && s.band[b].on && s.band[b].track && trk[b] > 10) live.band[b].freq = trk[b];
    // the chosen band's own shape, filled in its colour
    if (_sel >= 0 && live.band[_sel].used && live.band[_sel].on) {
        const BandSet &b = live.band[_sel];
        NSBezierPath *p = [NSBezierPath bezierPath]; [p moveToPoint:NSMakePoint(GX, dbToY(0))];
        BandDesign d = designBand(b.type, b.slope, b.freq, b.q, b.gain + (b.dyn && hasGain(b.type) ? dynNow[_sel] : 0), sr);
        for (int i = 0; i <= 400; i++) { double f = FLO * std::pow(FHI / FLO, i / 400.0); [p lineToPoint:NSMakePoint(fToX(f), dbToY(20 * std::log10(std::abs(bandResponse(d, std::min(f, sr * 0.49), sr)))))]; }
        [p lineToPoint:NSMakePoint(GX + GW, dbToY(0))]; [p closePath];
        [rgb(bandColour(_sel, b), 0.33) setFill]; [p fill];
        if (b.dyn && hasGain(b.type) && b.range != 0) {           // a dynamic band: where it can go, dotted
            NSBezierPath *q = [NSBezierPath bezierPath]; BandDesign e = designBand(b.type, b.slope, b.freq, b.q, b.gain + b.range, sr);
            for (int i = 0; i <= 400; i++) { double f = FLO * std::pow(FHI / FLO, i / 400.0); NSPoint pt = NSMakePoint(fToX(f), dbToY(20 * std::log10(std::abs(bandResponse(e, std::min(f, sr * 0.49), sr))))); if (i) [q lineToPoint:pt]; else [q moveToPoint:pt]; }
            CGFloat dash[2] = {2, 4}; [q setLineDash:dash count:2 phase:0]; q.lineWidth = 1.5; [rgb(kTxt, 0.8) setStroke]; [q stroke];
        }
    }
    // a band switched off still shows what it would do: a thin grey line, for the low and high cut (as in his picture)
    for (int b = 0; b < kMaxBands; b++) {
        const BandSet &x = s.band[b]; if (!x.used || x.on || (x.type != LowCut && x.type != HighCut)) continue;
        BandDesign d = designBand(x.type, x.slope, x.freq, x.q, x.gain, sr);
        NSBezierPath *p = [NSBezierPath bezierPath];
        for (int i = 0; i <= 400; i++) { double f = FLO * std::pow(FHI / FLO, i / 400.0); NSPoint pt = NSMakePoint(fToX(f), dbToY(std::max(-40.0, 20 * std::log10(std::abs(bandResponse(d, std::min(f, sr * 0.49), sr)) + 1e-9)))); if (i) [p lineToPoint:pt]; else [p moveToPoint:pt]; }
        p.lineWidth = 1; [rgb(kDim, 0.55) setStroke]; [p stroke];
    }
    // the curve: the middle solid; the sides dashed when any band is on one side only
    bool split = false; for (auto &b : s.band) if (b.used && b.on && b.chan != Stereo) split = true;
    for (int side = split ? 1 : 0; side >= 0; side--) {
        NSBezierPath *p = [NSBezierPath bezierPath];
        for (int i = 0; i <= 500; i++) { double f = FLO * std::pow(FHI / FLO, i / 500.0); NSPoint pt = NSMakePoint(fToX(f), dbToY(curveDb(live, std::min(f, sr * 0.49), sr, side, false, dyn))); if (i) [p lineToPoint:pt]; else [p moveToPoint:pt]; }
        p.lineJoinStyle = NSLineJoinStyleRound; p.lineWidth = side ? 1.5 : 2;
        if (side == 1) { CGFloat dash[2] = {8, 5}; [p setLineDash:dash count:2 phase:0]; }
        [rgb(0xffffff, side ? 0.75 : 1) setStroke]; [p stroke];
        if (split) text(side ? @"SIDES: DASHED" : @"MIDDLE: SOLID", GX + 10, side ? GY + 24 : GY + 8, 10, rgb(kTxt), 0, NSFontWeightHeavy);
    }
    // the markers: off ones first, the chosen one last (on top)
    for (int pass = 0; pass < 3; pass++) for (int b = 0; b < kMaxBands; b++) {
        if (!s.band[b].used) continue; int want = b == _sel ? 2 : s.band[b].on ? 1 : 0; if (want != pass) continue;
        [self drawMarker:b band:live.band[b] dyn:dynNow[b]];
    }
    bool anyUsed = false; for (auto &b : s.band) anyUsed |= b.used;
    if (!anyUsed) text(@"DOUBLE-CLICK ANYWHERE ON THE GRAPH TO ADD A BAND", GX + GW / 2, GY + GH / 2 - 34, 14, rgb(kTxt), 2, NSFontWeightHeavy);
    [self drawSolo:s banner:YES];
    if (!s.power) { [rgb(0x000000, 0.55) setFill]; fill(clip); text(@"POWER OFF · THE SOUND PASSES THROUGH UNTOUCHED", GX + GW / 2, GY + GH / 2 - 10, 14, rgb(kTxt), 2, NSFontWeightHeavy); }
    [NSGraphicsContext restoreGraphicsState];
}
- (NSPoint)markerAt:(const BandSet &)b dyn:(float)d {
    double g = hasGain(b.type) && b.on ? b.gain + (b.dyn ? d : 0) : 0;
    return NSMakePoint(fToX(b.freq), dbToY(g));
}
// a band's sign: its number, or a cut / notch / AIR sign drawn in the marker
static NSString *bandSign(int b, const BandSet &x) { return isAir(x) ? @"A" : (isCut(x.type) || x.type == Notch) ? @"" : [NSString stringWithFormat:@"%d", b + 1]; }
static void signGlyph(int type, NSPoint c, CGFloat r, NSColor *col) {
    if (type == Notch) { line(c.x - r * 0.45, c.y - r * 0.45, c.x + r * 0.45, c.y + r * 0.45, col, 1.6); line(c.x - r * 0.45, c.y + r * 0.45, c.x + r * 0.45, c.y - r * 0.45, col, 1.6); return; }
    NSBezierPath *p = [NSBezierPath bezierPath]; CGFloat s = type == LowCut ? 1 : -1;
    [p moveToPoint:NSMakePoint(c.x - s * r * 0.55, c.y + r * 0.45)]; [p curveToPoint:NSMakePoint(c.x + s * r * 0.55, c.y - r * 0.3) controlPoint1:NSMakePoint(c.x - s * r * 0.3, c.y - r * 0.35) controlPoint2:NSMakePoint(c.x, c.y - r * 0.3)];
    p.lineWidth = 1.6; p.lineCapStyle = NSLineCapStyleRound; [col setStroke]; [p stroke];
}
- (void)drawMarker:(int)i band:(const BandSet &)b dyn:(float)d {
    NSPoint c = [self markerAt:b dyn:d]; bool chosen = i == _sel; int col = bandColour(i, b);
    CGFloat r = chosen ? 10.5 : 9.5;
    NSBezierPath *p;
    if (b.type == LowShelf || b.type == HighShelf) p = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(c.x - r, c.y - r, 2 * r, 2 * r) xRadius:3 yRadius:3];
    else if (b.type == Notch) { p = [NSBezierPath bezierPath]; CGFloat q = r * 1.2; [p moveToPoint:NSMakePoint(c.x, c.y - q)]; [p lineToPoint:NSMakePoint(c.x + q, c.y)]; [p lineToPoint:NSMakePoint(c.x, c.y + q)]; [p lineToPoint:NSMakePoint(c.x - q, c.y)]; [p closePath]; }
    else p = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - r, c.y - r, 2 * r, 2 * r)];
    p.lineWidth = 1.8;
    [(chosen ? rgb(col) : rgb(kGraph)) setFill]; [p fill];
    if (!b.on) { CGFloat dash[2] = {2.5, 2.5}; [p setLineDash:dash count:2 phase:0]; }
    [(chosen ? rgb(0xffffff) : rgb(col, b.on ? 1 : 0.55)) setStroke]; [p stroke];
    NSColor *ink = chosen ? rgb(kInk) : rgb(col, b.on ? 1 : 0.55);
    NSString *sg = bandSign(i, b);
    if (sg.length) text(sg, c.x, c.y - 7.5, 11, ink, 2, NSFontWeightBold);
    else signGlyph(b.type, c, r, ink);
    if (b.solo) { NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - r - 5, c.y - r - 5, 2 * r + 10, 2 * r + 10)]; ring.lineWidth = 1.5; [rgb(kTxt) setStroke]; [ring stroke]; }
    if (b.chan != Stereo) text(b.chan == Mid ? @"MID" : @"SIDE", c.x, c.y + r + 2, 9, rgb(kTxt), 2, NSFontWeightHeavy);
    CGFloat tagY = c.y - r - (b.solo ? 19 : 13);
    if (b.dyn && hasGain(b.type) && b.range != 0) text(@"DYN", c.x, tagY, 9, rgb(kTxt), 2, NSFontWeightHeavy);
    if (b.track && b.on) text(@"TRACK", c.x, tagY - (b.dyn && b.range != 0 ? 11 : 0), 9, rgb(kTxt), 2, NSFontWeightHeavy);
}
// what solo plays: everything else in the graph goes dark, the slices you hear stay lit and are bracketed
- (void)drawSolo:(const Settings &)s banner:(BOOL)banner {
    float mix = _link ? _link->engine->shared.soloMix.load() : 0;
    std::vector<std::pair<double, double>> lit; std::vector<int> bands;
    auto sliceOf = [&](int type, double f, double q) {
        if (type == LowCut || type == LowShelf) return std::make_pair(FLO, f);
        if (type == HighCut || type == HighShelf) return std::make_pair(f, FHI);
        double a = 1 / (2 * q), r = std::sqrt(1 + a * a); return std::make_pair(f * (r - a), f * (r + a));
    };
    for (int b = 0; b < kMaxBands; b++) if (s.band[b].used && (s.band[b].solo || (_audMode == 1 && _audBand == b))) { lit.push_back(sliceOf(s.band[b].type, s.band[b].freq, s.band[b].q)); bands.push_back(b); }
    if (_audMode == 2) lit.push_back(sliceOf(Bell, _audFreq, _audQ));
    if (lit.empty() || mix < 0.02) return;
    if (!banner) {
        NSBezierPath *dark = [NSBezierPath bezierPathWithRect:NSMakeRect(GX, GY, GW, GH)];
        for (auto &l : lit) [dark appendBezierPath:[NSBezierPath bezierPathWithRect:NSMakeRect(fToX(l.first), GY, fToX(l.second) - fToX(l.first), GH)]];
        dark.windingRule = NSWindingRuleEvenOdd; [rgb(0x000000, 0.62 * mix) setFill]; [dark fill];
        for (auto &l : lit) { CGFloat x0 = fToX(l.first), x1 = fToX(l.second);
            [rgb(kTxt) setFill]; fill(NSMakeRect(x0, GY, 2, GH)); fill(NSMakeRect(x1 - 2, GY, 2, GH)); fill(NSMakeRect(x0, GY, x1 - x0, 2)); fill(NSMakeRect(x0, GY + GH - 2, x1 - x0, 2)); }
        return;
    }
    bool change = s.listen == ListenChange && _audMode != 2;
    NSString *what;
    if (_audMode == 2) what = [NSString stringWithFormat:@"SEARCHLIGHT · HEARING ONLY %@ – %@ · SCROLL FOR WIDTH", hzShort(lit.back().first), hzShort(lit.back().second)];
    else if (change) what = bands.size() == 1 ? [NSString stringWithFormat:@"HEARING WHAT BAND %d CHANGES", bands[0] + 1] : @"HEARING WHAT THE SOLOED BANDS CHANGE";
    else if (lit.size() == 1) what = [NSString stringWithFormat:@"HEARING ONLY %@ – %@ (BAND %d)", hzShort(lit[0].first), hzShort(lit[0].second), bands[0] + 1];
    else what = [NSString stringWithFormat:@"HEARING ONLY THE %zu LIT SLICES", lit.size()];
    CGFloat tw = textW(what, 13, NSFontWeightHeavy);
    rrect(NSMakeRect(GX + GW / 2 - tw / 2 - 10, GY + 6, tw + 20, 22), 5, rgb(kInk, 0.92));
    text(what, GX + GW / 2, GY + 9, 13, rgb(kTxt), 2, NSFontWeightHeavy);
}

// the button row: a button per band in a fixed order (notch, low cut, the numbered bands, high cut, AIR), and + for another band
- (std::vector<int>)rowOrder:(const Settings &)s {
    std::vector<int> v; for (int b = 0; b < kMaxBands; b++) if (s.band[b].used) v.push_back(b);
    auto key = [&](int b) { const BandSet &x = s.band[b]; int g = x.type == Notch ? 0 : x.type == LowCut ? 1 : x.type == HighCut ? 3 : isAir(x) ? 4 : 2; return g * 100 + b; };
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return key(a) < key(b); });
    return v;
}
- (NSRect)rowRect:(int)k of:(int)n {      // n buttons plus the + (when there is room for another band)
    CGFloat gap = n > 14 ? 3 : 8, w = std::min<CGFloat>(64, (GW - gap * n - 22) / n), total = n * (w + gap) + 22;
    CGFloat x0 = GX + (GW - total) / 2;
    return k < n ? NSMakeRect(x0 + k * (w + gap), BY, w, 20) : NSMakeRect(x0 + n * (w + gap), BY, 22, 20);
}
- (void)drawButtonRow:(const Settings &)s {
    auto order = [self rowOrder:s]; int n = (int)order.size();
    for (int k = 0; k < n; k++) {
        int b = order[k]; const BandSet &x = s.band[b]; NSRect r = [self rowRect:k of:n]; bool chosen = b == _sel; int col = bandColour(b, x);
        if (chosen) rrect(r, 3, rgb(col)); else {
            NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 0.75, 0.75) xRadius:3 yRadius:3]; p.lineWidth = 1.5;
            if (!x.on) { CGFloat dash[2] = {3, 2}; [p setLineDash:dash count:2 phase:0]; }
            [rgb(col, x.on ? 1 : 0.5) setStroke]; [p stroke];
        }
        NSColor *ink = chosen ? rgb(kInk) : rgb(x.on ? kTxt : kDim);
        NSString *sg = isAir(x) ? @"Air" : bandSign(b, x);
        if (sg.length) text(sg, NSMidX(r), r.origin.y + 2, 12, ink, 2, NSFontWeightSemibold);
        else signGlyph(x.type, NSMakePoint(NSMidX(r), NSMidY(r)), 12, ink);
    }
    bool room = false; for (auto &b : s.band) room |= !b.used;
    if (room) { NSRect r = [self rowRect:n of:n]; rrect(r, 3, nil, rgb(0x5a5e68)); text(@"+", NSMidX(r), r.origin.y, 15, rgb(kTxt), 2, NSFontWeightBold); }
}

// ---------------------------------------------------------------- knobs and sliders
- (unsigned)knobId:(int)k {
    switch (k) { case kMixK: return gMix; case kColourK: return gColour; default: break; }
    int p = k == kFreqK ? pFreq : k == kQK ? pQ : k == kAttK ? pAttack : pRelease;
    return bandId(std::max(0, _sel), p);
}
- (void)knobRange:(int)k lo:(double *)lo hi:(double *)hi { const ParamSpec &p = spec([self knobId:k]); *lo = k == kFreqK ? 18 : p.min; *hi = k == kFreqK ? 21000 : p.max; }
- (bool)knobLog:(int)k { Unit u = spec([self knobId:k]).unit; return u == uHz || u == uQ || u == uMs; }
- (float)knobNorm:(int)k {
    double lo, hi; [self knobRange:k lo:&lo hi:&hi]; float v = [self get:[self knobId:k]];
    if ([self knobLog:k]) return std::clamp(std::log(std::max((double)v, lo) / lo) / std::log(hi / lo), 0.0, 1.0);
    return std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
}
- (float)knobValue:(int)k at:(float)n {
    double lo, hi; [self knobRange:k lo:&lo hi:&hi]; n = std::fmin(1, std::fmax(0, n));
    return [self knobLog:k] ? lo * std::pow(hi / lo, n) : lo + (hi - lo) * n;
}
- (void)drawKnob:(int)k dim:(bool)dim {
    NSPoint c = knobAt(k); CGFloat r = knobR(k); float n = [self knobNorm:k];
    double a0 = 225, a1 = -45, a = a0 + (a1 - a0) * n;              // flipped view: angles run clockwise on screen
    NSBezierPath *track = [NSBezierPath bezierPath]; [track appendBezierPathWithArcWithCenter:c radius:r + 5 startAngle:-a0 endAngle:-a1 clockwise:NO];
    track.lineWidth = 2; [rgb(0x55585f, dim ? 0.4 : 1) setStroke]; [track stroke];
    if (!dim) { NSBezierPath *val = [NSBezierPath bezierPath]; [val appendBezierPathWithArcWithCenter:c radius:r + 5 startAngle:-a0 endAngle:-a clockwise:NO]; val.lineWidth = 2.5; [rgb(0xc9ccd3) setStroke]; [val stroke]; }
    for (double e : {a0, a1}) { double rad = -e * M_PI / 180; line(c.x + (r + 2) * std::cos(rad), c.y + (r + 2) * std::sin(rad), c.x + (r + 9) * std::cos(rad), c.y + (r + 9) * std::sin(rad), rgb(kDim), 1.5); }
    NSGradient *g = [[NSGradient alloc] initWithStartingColor:rgb(0x484b52) endingColor:rgb(0x1b1c20)];
    NSBezierPath *body = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x - r, c.y - r, 2 * r, 2 * r)];
    [g drawInBezierPath:body relativeCenterPosition:NSMakePoint(-0.2, 0.5)]; [rgb(0x0e0f12) setStroke]; body.lineWidth = 1.5; [body stroke];
    double rad = -a * M_PI / 180;
    line(c.x + r * 0.45 * std::cos(rad), c.y + r * 0.45 * std::sin(rad), c.x + r * 0.88 * std::cos(rad), c.y + r * 0.88 * std::sin(rad), rgb(kTxt, dim ? 0.35 : 1), k == kFreqK ? 3 : 2.2);
}
// a slider: lo / hi of its control, what 0 means for filling
- (void)slider:(int)s id:(unsigned *)id lo:(double *)lo hi:(double *)hi {
    int b = std::max(0, _sel);
    switch (s) {
        case sGain: *id = bandId(b, pGain); *lo = -18; *hi = 18; break;
        case sThr: *id = bandId(b, pThr); *lo = -60; *hi = 0; break;
        case sRange: *id = bandId(b, pRange); *lo = -18; *hi = 18; break;
        case sIn: *id = gInTrim; *lo = -24; *hi = 24; break;
        default: *id = gOutput; *lo = -24; *hi = 24; break;
    }
}
- (void)drawSlider:(int)s dim:(bool)dim {
    CGFloat x, y0, y1; sliderAt(s, x, y0, y1); unsigned id; double lo, hi; [self slider:s id:&id lo:&lo hi:&hi];
    double v = std::clamp((double)[self get:id], lo, hi); CGFloat hy = y1 - (y1 - y0) * (v - lo) / (hi - lo), zy = y1 - (y1 - y0) * (std::clamp(0.0, lo, hi) - lo) / (hi - lo);
    rrect(NSMakeRect(x - 1.5, y0, 3, y1 - y0), 1.5, rgb(0x15161a));
    if (!dim) { [rgb(s == sGain || s == sRange ? kVal : 0xc9ccd3) setFill]; fill(NSMakeRect(x - 1.5, std::min(hy, zy), 3, std::fabs(hy - zy))); }
    NSString *top = s == sThr ? @"0" : @"+18", *bot = s == sThr ? @"-60" : @"-18";
    bool left = s == sThr;
    CGFloat tx = left ? x - 8 : x + 8;
    line(left ? x - 6 : x + 4, y0 + 1, left ? x - 3 : x + 7, y0 + 1, rgb(kDim), 1); line(left ? x - 6 : x + 4, y1 - 1, left ? x - 3 : x + 7, y1 - 1, rgb(kDim), 1);
    text(top, left ? tx - 2 : tx + 4, y0 - 7, 11, rgb(kDim, dim ? 0.5 : 1), left ? 1 : 0, NSFontWeightMedium);
    text(bot, left ? tx - 2 : tx + 4, y1 - 7, 11, rgb(kDim, dim ? 0.5 : 1), left ? 1 : 0, NSFontWeightMedium);
    if (s != sThr) { line(x + 4, (y0 + y1) / 2, x + 7, (y0 + y1) / 2, rgb(kDim), 1); text(@"0", x + 12, (y0 + y1) / 2 - 7, 11, rgb(kDim, dim ? 0.5 : 1), 0, NSFontWeightMedium); }
    NSRect hd = NSMakeRect(x - 8, hy - 8, 16, 16);
    [rgb(0x1b1c20) setFill]; [[NSBezierPath bezierPathWithOvalInRect:hd] fill];
    NSBezierPath *ring = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(hd, 1, 1)]; ring.lineWidth = 1.5; [rgb(0xc9ccd3, dim ? 0.4 : 1) setStroke]; [ring stroke];
    [rgb(kTxt, dim ? 0.4 : 1) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSInsetRect(hd, 5, 5)] fill];
}
static void shapeIcon(int type, NSRect r, NSColor *c) {
    static const CGFloat P[6][5][2] = {{{2, 16}, {7, 6}, {11, 4}, {20, 4}, {20, 4}}, {{2, 14}, {8, 14}, {13, 6}, {20, 6}, {20, 6}}, {{2, 13}, {7, 13}, {11, 3}, {15, 13}, {20, 13}},
                                       {{2, 5}, {8, 5}, {11, 16}, {14, 5}, {20, 5}}, {{2, 6}, {9, 6}, {14, 14}, {20, 14}, {20, 14}}, {{2, 4}, {11, 4}, {15, 6}, {20, 16}, {20, 16}}};
    NSBezierPath *p = [NSBezierPath bezierPath]; CGFloat ox = NSMidX(r) - 11, oy = r.origin.y + 1;
    for (int i = 0; i < 5; i++) { NSPoint q = NSMakePoint(ox + P[type][i][0], oy + P[type][i][1]); if (i) [p lineToPoint:q]; else [p moveToPoint:q]; }
    p.lineWidth = 2; p.lineCapStyle = NSLineCapStyleRound; p.lineJoinStyle = NSLineJoinStyleRound; [c setStroke]; [p stroke];
}
- (void)drawStrip:(const Settings &)s {
    rrect(NSMakeRect(6, PY, W - 12, H - PY - 6), 6, rgb(kPanel), rgb(kLine), 1);
    bool has = _sel >= 0 && s.band[_sel].used;
    const BandSet &b = has ? s.band[_sel] : s.band[0];
    bool gain = has && hasGain(b.type), dyn = gain && b.range != 0, cut = has && isCut(b.type);
    auto label = [&](NSString *t, CGFloat x, CGFloat y, bool dim) { text(t, x, y, 13, rgb(kTxt, dim ? 0.4 : 1), 2, NSFontWeightSemibold); };
    auto value = [&](NSString *t, CGFloat x, CGFloat y, bool dim) { text(t, x, y, 13, rgb(kVal, dim ? 0.4 : 1), 2, NSFontWeightSemibold); };
    // which band: its sign and its colour, top left
    if (has) {
        NSRect tag = NSMakeRect(14, PY + 8, 30, 18); rrect(tag, 3, rgb(bandColour(_sel, b)));
        NSString *sg = isAir(b) ? @"Air" : bandSign(_sel, b);
        if (sg.length) text(sg, NSMidX(tag), tag.origin.y + 1, 12, rgb(kInk), 2, NSFontWeightBold); else signGlyph(b.type, NSMakePoint(NSMidX(tag), NSMidY(tag)), 11, rgb(kInk));
    } else text(@"NO BAND", 14, PY + 10, 11, rgb(kDim), 0, NSFontWeightHeavy);
    // Frequency + TRACK
    label(@"Frequency", 100, PY + 10, !has);
    [self drawKnob:kFreqK dim:!has];
    text(@"18", 56, 528, 11, rgb(kDim), 2, NSFontWeightMedium); text(@"21 k", 146, 528, 11, rgb(kDim), 2, NSFontWeightMedium);
    float shownHz = has ? b.freq : 1000;
    if (has && b.track && b.on && _link) { float t = _link->engine->shared.trackHz[_sel].load(); if (t > 10) shownHz = t; }
    value(has ? hzLong(shownHz) : @"—", 100, 546, !has);
    if (has && b.track) text(@"(FOLLOWING THE NOTE)", 100, 563, 9, rgb(kVal), 2, NSFontWeightHeavy);
    button(trackRect(), b.track && has ? @"Track ●" : @"Track", has && b.track, 12, !has);
    { int tm = 1; for (int i = 0; i < 5; i++) if (std::fabs(kTrackMul[i] - b.trackMul) < 1e-6) tm = i;
      static NSString *const mul[] = {@"OCT DOWN ▸", @"THE NOTE ▸", @"OCT UP ▸", @"× 3 ▸", @"2 OCT UP ▸"};
      text(has && b.track ? mul[tm] : @"", NSMidX(trackMulRect()), trackMulRect().origin.y + 2, 11, rgb(kTxt), 2, NSFontWeightSemibold); }
    // Q, Shape
    label(@"Q", 262, PY + 10, !has); [self drawKnob:kQK dim:!has || cut]; value(has ? [NSString stringWithFormat:@"%.1f", b.q] : @"—", 262, 482, !has || cut);
    label(@"Shape", 262, 500, !has);
    for (int t = 0; t < kNumTypes; t++) {
        NSRect r = shapeRect(t); bool on = has && b.type == t;
        if (on) rrect(r, 4, rgb(kVal));
        shapeIcon(t, r, on ? rgb(kInk) : rgb(kTxt, has ? 0.85 : 0.35));
    }
    for (int i = 0; i < 3; i++) button(slopeRect(i), @[@"12 dB", @"24 dB", @"48 dB"][i], cut && b.slope == i, 10, !cut);
    // Gain
    label(@"Gain", 372, PY + 10, !gain); [self drawSlider:sGain dim:!gain]; value(gain ? [NSString stringWithFormat:@"%.1f dB", b.gain] : @"—", 372, 560, !gain);
    [rgb(kLine) setFill]; fill(NSMakeRect(420, PY + 14, 1, H - PY - 34));
    // Threshold + its meters, Range
    label(@"Threshold", 474, PY + 10, !dyn); [self drawSlider:sThr dim:!dyn]; value(gain ? [NSString stringWithFormat:@"%.1f dB", b.thr] : @"—", 470, 560, !dyn);
    {   // IN: the level coming in against the threshold; CUT: how far the band is moving right now
        CGFloat x0 = 486, y0 = 434, y1 = 546; float in = std::max(_inDb[0], _inDb[1]), mv = has && _link ? _link->engine->shared.dynDb[_sel].load() : 0;
        rrect(NSMakeRect(x0, y0, 6, y1 - y0), 1, rgb(0x15161a)); rrect(NSMakeRect(x0 + 16, y0, 6, y1 - y0), 1, rgb(0x15161a));
        CGFloat iy = y0 + (y1 - y0) * std::clamp(-in / 60.0, 0.0, 1.0); [rgb(0xb9c7d8) setFill]; fill(NSMakeRect(x0, iy, 6, y1 - iy));
        CGFloat my = y0 + (y1 - y0) * std::clamp(std::fabs(mv) / 18.0, 0.0, 1.0); [rgb(kTxt) setFill]; fill(NSMakeRect(x0 + 16, y0, 6, my - y0));
        text(@"IN", x0 + 3, y1 + 2, 8, rgb(kDim), 2, NSFontWeightHeavy); text(@"CUT", x0 + 20, y1 + 2, 8, rgb(kDim), 2, NSFontWeightHeavy);
    }
    label(@"Range", 572, PY + 10, !gain); [self drawSlider:sRange dim:!gain]; value(gain ? (b.range == 0 ? @"0 (still)" : [NSString stringWithFormat:@"%.1f dB", b.range]) : @"—", 572, 560, !gain);
    // Attack, Release, Side chain
    label(@"Attack", 652, PY + 10, !dyn); [self drawKnob:kAttK dim:!dyn]; value(has ? [NSString stringWithFormat:@"%.1f ms", b.att] : @"—", 652, 482, !dyn);
    label(@"Release", 734, PY + 10, !dyn); [self drawKnob:kRelK dim:!dyn]; value(has ? [NSString stringWithFormat:@"%.1f ms", b.rel] : @"—", 734, 482, !dyn);
    label(@"Side Chain", 700, 502, !dyn);
    radio(sideRect(0), @"Internal", has && !b.sideExt, kVal); radio(sideRect(1), @"External", has && b.sideExt, kVal);
    if (has && b.sideExt) { bool live = _link && _link->engine->shared.scLive.load();
        text(live ? @"HEARING THE SIDE CHAIN" : @"NOTHING PLUGGED IN YET", 700, 552, 9, rgb(live ? kVal : kDim), 2, NSFontWeightHeavy);
        if (!live) text(@"(FL: route a track into it)", 700, 565, 9, rgb(kDim), 2, NSFontWeightMedium); }
    else if (!dyn && gain) text(@"(move RANGE to make it move)", 700, 556, 9, rgb(kDim), 2, NSFontWeightMedium);
    [rgb(kLine) setFill]; fill(NSMakeRect(792, PY + 14, 1, H - PY - 34));
    // On, Solo
    bool on = has && b.on, solo = has && b.solo;
    if (on) rrect(onRect(), 5, rgb(kVal)); else rrect(onRect(), 5, rgb(0x34373d), rgb(0x5a5e68));
    text(on ? @"On" : @"Off", NSMidX(onRect()), onRect().origin.y + 7, 14, on ? rgb(kInk) : rgb(kTxt, has ? 1 : 0.35), 2, NSFontWeightBold);
    if (solo) rrect(soloRect(), 5, rgb(kVal)); else rrect(soloRect(), 5, rgb(0x34373d), rgb(0x5a5e68));
    text(solo ? @"Solo ●" : @"Solo", NSMidX(soloRect()), soloRect().origin.y + 7, 14, solo ? rgb(kInk) : rgb(kTxt, has ? 1 : 0.35), 2, NSFontWeightBold);
}

// a switch in the drawer: the lever's side and the word say on or off
static void toggle(NSRect r, NSString *label, bool on) {
    text(label, r.origin.x + 2, NSMidY(r) - 8, 12, rgb(kTxt), 0, NSFontWeightBold, 1);
    NSRect track = NSMakeRect(NSMaxX(r) - 88, NSMidY(r) - 11, 48, 22);
    rrect(track, 11, on ? rgb(kTxt) : rgb(0x1b1c20), rgb(0x6a6e78), 1.5);
    CGFloat kx = on ? NSMaxX(track) - 20 : track.origin.x + 2;
    rrect(NSMakeRect(kx, track.origin.y + 2, 18, 18), 9, on ? rgb(kInk) : rgb(kDim));
    text(on ? @"ON" : @"OFF", NSMaxX(r) - 34, NSMidY(r) - 8, 12, rgb(kTxt), 0, NSFontWeightHeavy);
}
- (void)drawDrawer:(const Settings &)s {
    NSRect d = drawerRect();
    rrect(d, 8, rgb(0x202227), rgb(0x6a6e78), 1.5);
    snowflake(NSMakePoint(d.origin.x + 22, d.origin.y + 20), 9, rgb(kIce));
    text(@"FROST", d.origin.x + 38, d.origin.y + 11, 15, rgb(kTxt), 0, NSFontWeightHeavy, 3);
    text(@"the extras", d.origin.x + 118, d.origin.y + 14, 12, rgb(kDim), 0, NSFontWeightMedium);
    text(@"IN THE GRAPH: double-click adds a band · hold a marker to hear only it · press empty graph for the searchlight", d.origin.x + d.size.width / 2, NSMaxY(d) - 34, 10, rgb(kDim), 2, NSFontWeightMedium);
    text(@"scroll for width · option-click deletes · double-click a marker switches it off and on · right-click for its menu", d.origin.x + d.size.width / 2, NSMaxY(d) - 20, 10, rgb(kDim), 2, NSFontWeightMedium);
    button(drawerClose(), @"✕", false, 13);
    [rgb(kLine) setFill]; fill(NSMakeRect(306, 124, 1, 210)); fill(NSMakeRect(546, 124, 1, 210));
    // the chosen band
    bool has = _sel >= 0 && s.band[_sel].used; const BandSet &b = has ? s.band[_sel] : s.band[0];
    text(has ? [NSString stringWithFormat:@"BAND %@ WORKS ON", isAir(b) ? @"AIR" : [NSString stringWithFormat:@"%d", _sel + 1]] : @"NO BAND CHOSEN", 126, 124, 11, rgb(kDim), 0, NSFontWeightHeavy, 1);
    for (int i = 0; i < 3; i++) button(chanRect(i), @[@"STEREO", @"MID", @"SIDE"][i], has && b.chan == i, 11, !has);
    button(deleteRect(), @"DELETE THIS BAND", false, 11, !has);
    text(@"COLOUR", 214, 226, 11, rgb(kDim), 2, NSFontWeightHeavy, 1);
    [self drawKnob:kColourK dim:false];
    text([NSString stringWithFormat:@"%.0f%%", s.colour * 100], 214, 304, 12, rgb(kVal), 2, NSFontWeightSemibold);
    // the whole plugin
    text(@"WHOLE PLUGIN", 318, 124, 11, rgb(kDim), 0, NSFontWeightHeavy, 1);
    toggle(toggleRow(0), @"AUTO LEVEL", s.autoLevel);
    toggle(toggleRow(1), @"CLEAN MASTER", s.clean);
    toggle(toggleRow(2), @"HOLD TO HEAR", [self isOn:gSoloHold]);
    text(@"SOLO PLAYS", 318, 248, 11, rgb(kDim), 0, NSFontWeightHeavy, 1);
    button(listenRect(0), @"THE SLICE", s.listen == ListenSlice, 11); button(listenRect(1), @"WHAT IT CHANGES", s.listen == ListenChange, 10);
    if (_link) {
        int lat = _link->engine->latency(); double sr = [self rate];
        text(lat ? [NSString stringWithFormat:@"%.0f ms late · FL lines it up", 1000.0 * lat / sr] : @"no delay", 318, 304, 11, rgb(kDim), 0, NSFontWeightMedium);
        if (s.autoLevel) text([NSString stringWithFormat:@"auto level %+.1f dB", _link->engine->autoLevel()], 318, 320, 11, rgb(kDim), 0, NSFontWeightMedium);
    }
    // the 808 / kick helper
    text(@"808 / KICK HELPER", 556, 124, 11, rgb(kDim), 0, NSFontWeightHeavy, 1);
    int me = (int)std::lround([self get:gThisIs]);
    text(@"THIS TRACK IS", 556, 140, 11, rgb(kTxt), 0, NSFontWeightBold);
    button(arrowRect(0, false), @"◀", false); button(arrowRect(0, true), @"▶", false);
    rrect(nameBox(0), 5, rgb(kTxt)); text(@(kLabels[std::clamp(me, 0, kNumLabels - 1)]), NSMidX(nameBox(0)), nameBox(0).origin.y + 5, 11, rgb(kInk), 2, NSFontWeightHeavy);
    text(@"COMPARE WITH", 556, 196, 11, rgb(kTxt), 0, NSFontWeightBold);
    button(arrowRect(1, false), @"◀", false); button(arrowRect(1, true), @"▶", false);
    rrect(nameBox(1), 5, _peerLive ? rgb(kTxt) : rgb(0x34373d), rgb(0x5a5e68));
    text(_peerLive ? @(_peerName) : @"NOBODY", NSMidX(nameBox(1)), nameBox(1).origin.y + 5, 11, _peerLive ? rgb(kInk) : rgb(kTxt, 0.6), 2, NSFontWeightHeavy);
    Clash c = [self clash];
    NSString *st = !_link ? @"" : _peerLive ? (c.found ? [NSString stringWithFormat:@"THEY FIGHT AT %@ – %@", hzShort(c.lo), hzShort(c.hi)] : @"NO FIGHT IN THE LOW END RIGHT NOW") :
                   ([self peers].empty() ? @"NO OTHER FROST EQ PLAYING YET" : @"PRESS ▶ TO PICK THE OTHER TRACK");
    text(st, 556, 252, 10, rgb(kTxt), 0, NSFontWeightHeavy);
    if (_peerLive && !c.found) text(@"(play both tracks together to see it)", 556, 268, 10, rgb(kDim), 0, NSFontWeightMedium);
    button(carveRect(), c.found ? [NSString stringWithFormat:@"CARVE ROOM AT %@", hzShort(c.centre)] : @"CARVE ROOM", false, 12, !c.found);
}

// ---------------------------------------------------------------- where everything is (also asked by the checker)
- (NSRect)rectNamed:(NSString *)n {
    NSArray *p = [n componentsSeparatedByString:@":"]; NSString *k = p[0]; int i = p.count > 1 ? [p[1] intValue] : 0;
    auto knob = [](int kk) { NSPoint c = knobAt(kk); CGFloat r = knobR(kk); return NSMakeRect(c.x - r, c.y - r, 2 * r, 2 * r); };
    auto sl = [](int ss) { CGFloat x, y0, y1; sliderAt(ss, x, y0, y1); return NSMakeRect(x - 10, y0 - 8, 20, y1 - y0 + 16); };
    if ([k isEqual:@"graph"]) return NSMakeRect(GX, GY, GW, GH);
    if ([k isEqual:@"undo"]) return undoRect(); if ([k isEqual:@"redo"]) return redoRect();
    if ([k isEqual:@"drawer"]) return drawerBtn(); if ([k isEqual:@"power"]) return powerRect();
    if ([k isEqual:@"voice"]) return voiceRect(); if ([k isEqual:@"learn"]) return learnRect();
    if ([k isEqual:@"startL"]) return startArrow(false); if ([k isEqual:@"startR"]) return startArrow(true); if ([k isEqual:@"start"]) return startName();
    if ([k isEqual:@"spec"]) return specRect(i);
    if ([k isEqual:@"band"]) { Settings s = [self settings]; auto o = [self rowOrder:s]; for (size_t j = 0; j < o.size(); j++) if (o[j] == i) return [self rowRect:(int)j of:(int)o.size()]; return NSZeroRect; }
    if ([k isEqual:@"add"]) { Settings s = [self settings]; int nn = (int)[self rowOrder:s].size(); return [self rowRect:nn of:nn]; }
    if ([k isEqual:@"track"]) return trackRect(); if ([k isEqual:@"trackmul"]) return trackMulRect();
    if ([k isEqual:@"shape"]) return shapeRect(i); if ([k isEqual:@"slope"]) return slopeRect(i); if ([k isEqual:@"side"]) return sideRect(i);
    if ([k isEqual:@"on"]) return onRect(); if ([k isEqual:@"solo"]) return soloRect();
    if ([k isEqual:@"freq"]) return knob(kFreqK); if ([k isEqual:@"q"]) return knob(kQK); if ([k isEqual:@"attack"]) return knob(kAttK);
    if ([k isEqual:@"release"]) return knob(kRelK); if ([k isEqual:@"mix"]) return knob(kMixK); if ([k isEqual:@"colour"]) return knob(kColourK);
    if ([k isEqual:@"gain"]) return sl(sGain); if ([k isEqual:@"thr"]) return sl(sThr); if ([k isEqual:@"range"]) return sl(sRange);
    if ([k isEqual:@"intrim"]) return sl(sIn); if ([k isEqual:@"outtrim"]) return sl(sOut);
    if ([k isEqual:@"close"]) return drawerClose(); if ([k isEqual:@"chan"]) return chanRect(i); if ([k isEqual:@"delete"]) return deleteRect();
    if ([k isEqual:@"auto"]) return toggleRow(0); if ([k isEqual:@"clean"]) return toggleRow(1); if ([k isEqual:@"hold"]) return toggleRow(2);
    if ([k isEqual:@"listen"]) return listenRect(i);
    if ([k isEqual:@"thisL"]) return arrowRect(0, false); if ([k isEqual:@"thisR"]) return arrowRect(0, true);
    if ([k isEqual:@"cmpL"]) return arrowRect(1, false); if ([k isEqual:@"cmpR"]) return arrowRect(1, true);
    if ([k isEqual:@"carve"]) return carveRect();
    return NSZeroRect;
}
- (CGFloat)xForHz:(double)f { return fToX(f); }
- (CGFloat)yForDb:(double)d { return dbToY(d); }

// ---------------------------------------------------------------- the mouse
- (int)markerNear:(NSPoint)p {
    Settings s = [self settings]; int best = -1; CGFloat bd = 14 * 14;
    for (int b = 0; b < kMaxBands; b++) if (s.band[b].used) {
        float d = _link ? _link->engine->shared.dynDb[b].load() : 0;
        BandSet x = s.band[b]; if (x.track && x.on && _link) { float t = _link->engine->shared.trackHz[b].load(); if (t > 10) x.freq = t; }
        NSPoint c = [self markerAt:x dyn:d]; CGFloat dd = (c.x - p.x) * (c.x - p.x) + (c.y - p.y) * (c.y - p.y);
        if (dd < bd || (dd == bd && b == _sel)) { bd = dd; best = b; }
    }
    return best;
}
- (int)freeBand { for (int b = 0; b < kMaxBands; b++) if ([self get:bandId(b, pUsed)] < 0.5f) return b; return -1; }
- (void)addBand:(const BandSet &)x {
    int b = [self freeBand]; if (b < 0) return;
    BandSet y = x; y.used = true; y.on = true;
    settingsTo(&y, 1, [&](unsigned id, float v) { int bb, p; splitId(id, bb, p); if (bb == 0) [self change:bandId(b, p) to:p == pUsed ? 0 : v]; });
    [self change:bandId(b, pUsed) to:1];
    _sel = b;
}
- (void)deleteBand:(int)b { if (b < 0) return; for (int p : {pSolo, pDyn, pTrack, pUsed}) [self change:bandId(b, p) to:0]; if (_sel == b) [self pickFirst]; if (_audBand == b) [self hear:0 band:-1]; }
- (void)setKind:(int)t {
    if (_sel < 0) return; float g = [self get:bandId(_sel, pGain)]; int was = (int)[self get:bandId(_sel, pType)];
    [self change:bandId(_sel, pType) to:t];
    if (isCut(t) || t == Notch) [self change:bandId(_sel, pQ) to:t == Notch ? 8.0f : 0.70710678f];
    else if (isCut(was) || was == Notch) [self change:bandId(_sel, pQ) to:t == Bell ? 1.0f : 0.70710678f];   // out of a notch or cut: a normal width again
    if (!hasGain(t) && g != 0) [self change:bandId(_sel, pGain) to:0];
    if (!hasGain(t)) { [self change:bandId(_sel, pRange) to:0]; [self change:bandId(_sel, pDyn) to:0]; }
}
- (Hot)hotAt:(NSPoint)p index:(int *)idx {
    if (NSPointInRect(p, undoRect())) return hUndo; if (NSPointInRect(p, redoRect())) return hRedo;
    if (NSPointInRect(p, drawerBtn())) return hDrawer; if (NSPointInRect(p, powerRect())) return hPower;
    if (NSPointInRect(p, voiceRect())) return hVoice; if (NSPointInRect(p, learnRect())) return hLearn;
    if (NSPointInRect(p, startArrow(false))) return hStartL; if (NSPointInRect(p, startArrow(true))) return hStartR; if (NSPointInRect(p, startName())) return hStartMenu;
    for (int i = 0; i < 4; i++) if (NSPointInRect(p, specRect(i))) { *idx = i; return hSpec; }
    if (_drawer) {
        if (NSPointInRect(p, drawerClose())) return hDrawerClose;
        for (int i = 0; i < 3; i++) if (NSPointInRect(p, chanRect(i))) { *idx = i; return hChan; }
        if (NSPointInRect(p, deleteRect())) return hDelete;
        { NSPoint c = knobAt(kColourK); if (std::hypot(p.x - c.x, p.y - c.y) < knobR(kColourK) + 8) { *idx = kColourK; return hKnob; } }
        if (NSPointInRect(p, toggleRow(0))) return hAuto; if (NSPointInRect(p, toggleRow(1))) return hClean; if (NSPointInRect(p, toggleRow(2))) return hHold;
        for (int i = 0; i < 2; i++) if (NSPointInRect(p, listenRect(i))) { *idx = i; return hListen; }
        if (NSPointInRect(p, arrowRect(0, false))) return hThisL; if (NSPointInRect(p, arrowRect(0, true))) return hThisR;
        if (NSPointInRect(p, arrowRect(1, false))) return hCmpL; if (NSPointInRect(p, arrowRect(1, true))) return hCmpR;
        if (NSPointInRect(p, carveRect())) return hCarve;
        if (NSPointInRect(p, drawerRect())) return hNone;           // the drawer covers the graph
    }
    { Settings s = [self settings]; auto o = [self rowOrder:s]; int n = (int)o.size();
      for (int k = 0; k < n; k++) if (NSPointInRect(p, [self rowRect:k of:n])) { *idx = o[k]; return hBandBtn; }
      bool room = false; for (auto &b : s.band) room |= !b.used;
      if (room && NSPointInRect(p, [self rowRect:n of:n])) return hAdd; }
    if (NSPointInRect(p, trackRect())) return hTrack; if (NSPointInRect(p, trackMulRect())) return hTrackMul;
    for (int t = 0; t < kNumTypes; t++) if (NSPointInRect(p, shapeRect(t))) { *idx = t; return hShape; }
    for (int i = 0; i < 3; i++) if (NSPointInRect(p, slopeRect(i))) { *idx = i; return hSlope; }
    for (int i = 0; i < 2; i++) if (NSPointInRect(p, sideRect(i))) { *idx = i; return hSideRad; }
    if (NSPointInRect(p, onRect())) return hOn; if (NSPointInRect(p, soloRect())) return hSolo;
    for (int k = 0; k < kNumKnobs; k++) { if (k == kColourK) continue; NSPoint c = knobAt(k); if (std::hypot(p.x - c.x, p.y - c.y) < knobR(k) + 6) { *idx = k; return hKnob; } }
    for (int s = 0; s < kNumSliders; s++) { CGFloat x, y0, y1; sliderAt(s, x, y0, y1); if (std::fabs(p.x - x) < (s >= sIn ? 16 : 11) && p.y > y0 - 9 && p.y < y1 + 9) { *idx = s; return hSlider; } }
    return hNone;
}
- (void)mouseDown:(NSEvent *)e {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    NSEventModifierFlags mods = e.modifierFlags;
    _from = p; _drag = 0; _turnedOn = NO;
    [self beginEdit];
    int idx = 0; Hot h = [self hotAt:p index:&idx];
    if (h == hNone && !(_drawer && NSPointInRect(p, drawerRect())) && NSPointInRect(p, NSMakeRect(GX, GY, GW, GH))) {
        int m = [self markerNear:p];
        bool holdHears = [self isOn:gSoloHold] && !(mods & NSEventModifierFlagCommand);
        if (m >= 0) {
            if (mods & NSEventModifierFlagOption) { [self deleteBand:m]; [self endEdit]; return; }
            _sel = m;
            if (e.clickCount == 2) { [self flip:bandId(m, pOn)]; [self endEdit]; return; }
            _drag = 1; _fromA = [self get:bandId(m, pFreq)]; _fromB = [self get:bandId(m, pGain)];
            [self gesture:bandId(m, pFreq) begin:YES]; [self gesture:bandId(m, pGain) begin:YES];
            if (holdHears) [self hear:1 band:m];
        } else if (e.clickCount == 2) {
            double f = xToF(p.x), g = std::clamp(yToDb(p.y), (double)-kDbRange, (double)kDbRange);
            BandSet x = f < 35 ? B(LowCut, f, 0, 0.70710678, 1) : f > 15000 ? B(HighCut, f, 0, 0.70710678, 1) : B(Bell, f, std::round(g * 2) / 2, 1.0);
            x.range = 0; [self hear:0 band:-1]; [self addBand:x];
        } else if (holdHears) { _drag = 2; _audFreq = xToF(p.x); [self hear:2 band:-1]; }
        [self setNeedsDisplay:YES]; return;
    }
    bool has = _sel >= 0 && [self isOn:bandId(_sel, pUsed)];
    int type = has ? (int)[self get:bandId(_sel, pType)] : Bell;
    switch (h) {
        case hUndo: [self undo]; _before.clear(); break;
        case hRedo: [self redo]; _before.clear(); break;
        case hDrawer: _drawer = !_drawer; break;
        case hDrawerClose: _drawer = NO; break;
        case hPower: [self flip:gPower]; break;
        case hVoice: {
            NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Voice"];
            for (int v = 0; v < 7; v++) { NSMenuItem *it = [menu addItemWithTitle:@(kVoiceNames[v]) action:@selector(menuVoice:) keyEquivalent:@""]; it.tag = v; it.target = self; it.state = (int)std::lround([self get:gVoice]) == v; }
            [menu addItem:[NSMenuItem separatorItem]];
            NSMenuItem *lr = [menu addItemWithTitle:@"Learn it from the singer (4 seconds)" action:@selector(menuLearn:) keyEquivalent:@""]; lr.target = self;
            [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(voiceRect().origin.x, NSMaxY(voiceRect())) inView:self];
            break;
        }
        case hLearn: [self startLearn]; break;
        case hStartL: [self loadStart:_start - 1]; _before.clear(); break;
        case hStartR: [self loadStart:_start + 1]; _before.clear(); break;
        case hStartMenu: {
            NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Starting points"];
            for (int i = 0; i < kNumStarts; i++) { NSMenuItem *it = [menu addItemWithTitle:[NSString stringWithFormat:@"%s — %s", kStarts[i].name, kStarts[i].what] action:@selector(menuStart:) keyEquivalent:@""]; it.tag = i; it.target = self; it.state = i == _start; }
            [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(startName().origin.x, NSMaxY(startName())) inView:self];
            break;
        }
        case hSpec: [self change:gSpectrum to:idx]; break;
        case hBandBtn: _sel = idx; if (e.clickCount == 2) [self flip:bandId(idx, pOn)]; break;
        case hAdd: { BandSet x = B(Bell, 1000, 0, 1.0); x.range = 0; [self addBand:x]; break; }
        case hTrack: if (has) [self flip:bandId(_sel, pTrack)]; break;
        case hTrackMul: if (has && [self isOn:bandId(_sel, pTrack)]) [self change:bandId(_sel, pTrackMul) to:((int)std::lround([self get:bandId(_sel, pTrackMul)]) + 1) % 5]; break;
        case hShape: if (has) [self setKind:idx]; break;
        case hSlope: if (has && isCut(type)) [self change:bandId(_sel, pSlope) to:idx]; break;
        case hSideRad: if (has) [self change:bandId(_sel, pSideExt) to:idx]; break;
        case hOn: if (has) [self flip:bandId(_sel, pOn)]; break;
        case hSolo: if (has) [self flip:bandId(_sel, pSolo)]; break;
        case hChan: if (has) [self change:bandId(_sel, pChan) to:idx]; break;
        case hDelete: if (has) [self deleteBand:_sel]; break;
        case hAuto: [self flip:gAutoLevel]; break;
        case hClean: [self flip:gClean]; break;
        case hHold: [self flip:gSoloHold]; break;
        case hListen: [self change:gListen to:idx]; break;
        case hThisL: case hThisR: { int v = (int)std::lround([self get:gThisIs]) + (h == hThisR ? 1 : -1); [self change:gThisIs to:(v + kNumLabels) % kNumLabels]; break; }
        case hCmpL: case hCmpR: {
            auto ps = [self peers]; int n = (int)ps.size(), at = -1;
            for (int i = 0; i < n; i++) if (ps[i].id == _peerId && _peerLive) at = i;
            at += h == hCmpR ? 1 : -1; if (at < -1) at = n - 1; if (at >= n) at = -1;
            if (at < 0) { _peerId = 0; _peerLive = NO; [self change:gCompare to:0]; }
            else { _peerId = ps[at].id; [self change:gCompare to:ps[at].label]; [self tick]; }
            break;
        }
        case hCarve: { Clash c = [self clash]; if (c.found) { BandSet x = carveBand(c); x.range = 0; [self addBand:x]; } break; }
        case hKnob: {
            bool band = idx != kMixK && idx != kColourK; if (band && !has) break;
            unsigned id = [self knobId:idx];
            if (e.clickCount == 2) { [self change:id to:spec(id).def]; break; }
            _drag = 3; _dragIdx = idx; _fromA = [self knobNorm:idx]; [self gesture:id begin:YES]; break;
        }
        case hSlider: {
            bool band = idx < sIn; if (band && !has) break;
            if (band && !hasGain(type)) break;
            unsigned id; double lo, hi; [self slider:idx id:&id lo:&lo hi:&hi];
            if (e.clickCount == 2) { [self change:id to:idx == sThr ? -30 : 0]; if (idx == sRange) [self change:bandId(_sel, pDyn) to:0]; break; }
            _drag = 4; _dragIdx = idx; _fromA = [self get:id]; [self gesture:id begin:YES]; break;
        }
        default: break;
    }
    if (_drag == 0) [self endEdit];
    [self setNeedsDisplay:YES];
}
- (void)mouseDragged:(NSEvent *)e {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    bool fine = e.modifierFlags & NSEventModifierFlagShift;
    if (_drag == 1 && _sel >= 0) {
        if (!_turnedOn && ![self isOn:bandId(_sel, pOn)]) { [self change:bandId(_sel, pOn) to:1]; }   // dragging a band that is off switches it on
        _turnedOn = YES;
        double f = fine ? _fromA * std::pow(FHI / FLO, (p.x - _from.x) / GW * 0.2) : xToF(p.x);
        [self set:bandId(_sel, pFreq) to:(float)f];
        if (hasGain((int)[self get:bandId(_sel, pType)])) [self set:bandId(_sel, pGain) to:(float)(fine ? _fromB + (yToDb(p.y) - yToDb(_from.y)) * 0.2 : std::round(yToDb(p.y) * 10) / 10)];
    } else if (_drag == 2) { _audFreq = xToF(p.x); [self hear:2 band:-1]; }
    else if (_drag == 3) { float n = _fromA + (_from.y - p.y) / (fine ? 600.0f : 150.0f); [self set:[self knobId:_dragIdx] to:[self knobValue:_dragIdx at:n]]; }
    else if (_drag == 4) {
        CGFloat x, y0, y1; sliderAt(_dragIdx, x, y0, y1); unsigned id; double lo, hi; [self slider:_dragIdx id:&id lo:&lo hi:&hi];
        double v = std::clamp(_fromA + (_from.y - p.y) / (y1 - y0) * (hi - lo) * (fine ? 0.2 : 1), lo, hi);
        if (_dragIdx == sRange && std::fabs(v) < 0.25) v = 0;
        [self set:id to:(float)v];
        if (_dragIdx == sRange) [self set:bandId(_sel, pDyn) to:v != 0 ? 1 : 0];      // RANGE away from 0 makes the band move with the sound
    }
}
- (void)mouseUp:(NSEvent *)e {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) { _drag = 0; return; }
    if (_drag == 1 && _sel >= 0) { [self gesture:bandId(_sel, pFreq) begin:NO]; [self gesture:bandId(_sel, pGain) begin:NO]; }
    if (_drag == 3) [self gesture:[self knobId:_dragIdx] begin:NO];
    if (_drag == 4) { unsigned id; double lo, hi; [self slider:_dragIdx id:&id lo:&lo hi:&hi]; [self gesture:id begin:NO]; }
    if (_drag == 1 || _drag == 2) [self hear:0 band:-1];
    if (_drag) [self endEdit];
    _drag = 0; [self setNeedsDisplay:YES];
}
- (void)scrollWheel:(NSEvent *)e {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    double step = std::pow(1.04, e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.25 : 1));
    if (_audMode == 2) { _audQ = std::clamp(_audQ * step, 0.3, 18.0); [self hear:2 band:-1]; return; }
    if (!_drawer && NSPointInRect(p, NSMakeRect(GX, GY, GW, GH))) {
        int m = [self markerNear:p]; if (m < 0) m = _sel; if (m < 0) return;
        _sel = m; [self set:bandId(m, pQ) to:[self get:bandId(m, pQ)] * step];
    }
}
- (void)rightMouseDown:(NSEvent *)e {
    std::lock_guard<std::recursive_mutex> g(frost::live::lock()); if ([self gone]) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    int m = [self markerNear:p]; if (m < 0) return; _sel = m;
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Band"];
    for (int t = 0; t < kNumTypes; t++) { NSMenuItem *i = [menu addItemWithTitle:@(kTypeNames[t]) action:@selector(menuKind:) keyEquivalent:@""]; i.tag = t; i.target = self; i.state = (int)[self get:bandId(m, pType)] == t; }
    [menu addItem:[NSMenuItem separatorItem]];
    for (int c = 0; c < 3; c++) { NSMenuItem *i = [menu addItemWithTitle:@(kChanNames[c]) action:@selector(menuChan:) keyEquivalent:@""]; i.tag = c; i.target = self; i.state = (int)[self get:bandId(m, pChan)] == c; }
    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *on = [menu addItemWithTitle:@"On" action:@selector(menuOn:) keyEquivalent:@""]; on.target = self; on.state = [self isOn:bandId(m, pOn)];
    NSMenuItem *so = [menu addItemWithTitle:@"Solo (stays on)" action:@selector(menuSolo:) keyEquivalent:@""]; so.target = self; so.state = [self isOn:bandId(m, pSolo)];
    NSMenuItem *tr = [menu addItemWithTitle:@"Track the note" action:@selector(menuTrack:) keyEquivalent:@""]; tr.target = self; tr.state = [self isOn:bandId(m, pTrack)];
    NSMenuItem *de = [menu addItemWithTitle:@"Delete band" action:@selector(menuDelete:) keyEquivalent:@""]; de.target = self;
    [NSMenu popUpContextMenu:menu withEvent:e forView:self];
}
- (void)menuKind:(NSMenuItem *)i { [self beginEdit]; [self setKind:(int)i.tag]; [self endEdit]; }
- (void)menuChan:(NSMenuItem *)i { if (_sel >= 0) { [self beginEdit]; [self change:bandId(_sel, pChan) to:i.tag]; [self endEdit]; } }
- (void)menuOn:(NSMenuItem *)i { if (_sel >= 0) { [self beginEdit]; [self flip:bandId(_sel, pOn)]; [self endEdit]; } }
- (void)menuSolo:(NSMenuItem *)i { if (_sel >= 0) { [self beginEdit]; [self flip:bandId(_sel, pSolo)]; [self endEdit]; } }
- (void)menuTrack:(NSMenuItem *)i { if (_sel >= 0) { [self beginEdit]; [self flip:bandId(_sel, pTrack)]; [self endEdit]; } }
- (void)menuDelete:(NSMenuItem *)i { [self beginEdit]; [self deleteBand:_sel]; [self endEdit]; }
- (void)menuVoice:(NSMenuItem *)i { [self pickVoice:(int)i.tag]; }
- (void)menuLearn:(NSMenuItem *)i { [self startLearn]; }
- (void)menuStart:(NSMenuItem *)i { [self loadStart:(int)i.tag]; }
- (void)pickVoice:(int)v {
    [self beginEdit]; [self change:gVoice to:v];
    if (v > 0 && v < 7) { [self change:gVoiceLo to:kVoiceLo[v]]; [self change:gVoiceHi to:kVoiceHi[v]]; }
    [self endEdit];
}
- (void)startLearn { _learnUntil = [NSDate timeIntervalSinceReferenceDate] + 4; _learnLo = 1e9f; _learnHi = 0; _learnHits = 0; _learnMsgUntil = 0; }
// (for the checker: what the window is showing)
- (int)chosenBand { return _sel; }
- (int)hearing { return _audMode; }
- (BOOL)drawerOpen { return _drawer; }
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost EQ"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
