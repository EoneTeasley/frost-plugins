// FROST CAB's own window: a stage (one of three painted walls, his picks 2026-11-22: HENDRIX, BLUES HALL, OASIS) with
// the chosen amp head standing on the chosen cabinet, and the pedals that are on the board standing on the floor in
// front, in signal order, each a 3D render (art/build_cab.py). His ask, 2026-11-22: "lots of the cab has unreadable
// text and stuff i also wanted the ui to be more like frost room where you actually switch out the cab head and pedals";
// his picks: 3D like Frost Room; the floor shows only the pedals you put down (they always run in the board's order);
// click a thing and its knobs show big along the bottom.
//
// Every name and knob drawn here comes from the plugin's parameter table (src/frostcab.hpp), which is the pedals' and
// amps' own kInfo and kParams: this file types no pedal's name and no knob's name.
//
// Mouse: click the head, the cabinet or a pedal to bring its knobs up in the strip at the bottom. The arrows beside the
// head and the cabinet (and in the strip) swap them; in the strip the arrows swap the chosen pedal for one not on the
// floor. The empty spot on the floor puts the next pedal down; TAKE IT OFF lifts the chosen one. A pedal on the floor
// is on: the board's On switch is the floor (so FL's saved songs keep every setting). Knobs: drag up/down (Shift =
// fine), double-click for the default, scroll to nudge. A choice: its arrows, or click it to step.
// Never by colour alone (he is colour-blind): the chosen piece has white corner brackets, a switch that is on is a
// filled white lamp and one that is off a hollow ring, the chosen theme is bright and the others dim (no underline).
// Words are never smaller than kCabMinTextPt and never cut off: each is fitted to its room, and the window keeps a
// record of what it drew (textReport) that tools/cab_check.mm reads for every piece.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#include "cab_ui.h"
#include "CabLayout.h"
#include "../src/frostcab.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/host_window.h"
#include "../../FrostSuite/kit/plain_words.hpp"   // plainName: the suite's one list of plain words
#include <map>
#include <string>
#include <vector>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

namespace {
constexpr CGFloat kW = 1280, kH = 800;
constexpr CGFloat kBarH = 52;          // the top bar
constexpr CGFloat kStripY = 650;       // the knob strip
constexpr CGFloat kPedalY = 594;       // the pedals' front edge on the floor
constexpr CGFloat kKnobY = kStripY + 44, kKnobD = 46;
static_assert(kArtW == kW && kArtH == kH, "the art is rendered for this window");
static_assert(kCabArtCount == cabinet::kModelCount + 2, "a picture per cabinet, then the rotary speaker as a 122 and a Vibratone");
static_assert(kSeatCount == kCabArtCount + 1, "a head on each cabinet, and on the floor");
static_assert(sizeof(kHeadCrop) / sizeof(kHeadCrop[0]) == frostcab::kAmpCount, "a head picture per amp");

struct Theme { const char *key, *label, *art; };
const Theme kThemes[] = {{"hendrix", "HENDRIX", "wall-hendrix"}, {"blues", "BLUES HALL", "wall-blues"}, {"oasis", "OASIS", "wall-oasis"}};
constexpr int kThemeCount = 3;

struct Hot { NSRect r; CabHotKind kind; unsigned id; int dir; };
struct TextLog { std::string s; CGFloat size; bool fits; NSRect r; };

NSHashTable *liveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
NSUserDefaults *prefs() { return [[NSUserDefaults alloc] initWithSuiteName:@"com.frostmilano.plugins"]; }
NSRect rectOf(const CGFloat *r) { return NSMakeRect(r[0], r[1], r[2] - r[0], r[3] - r[1]); }

NSFont *inkFont(CGFloat size) { return [NSFont fontWithName:@"AvenirNextCondensed-Heavy" size:size] ?: [NSFont boldSystemFontOfSize:size]; }
// Plain words on the window (owner, 2026-11-27: "Plain knobs, keep amp names"): each pedal keeps its real plugin's names (the suite's
// one-source rule: FL shows "Frost: Fuzz Face circuit" for the pedal on its own), and only the window says them as a player reads them,
// from the suite's one list (FrostSuite/kit/plain_words.hpp). The website's window (FrostMilano js/frost-cab-window.js PLAIN) mirrors it.
static NSString *plainName(const char *raw) {
    char plain[128];
    return frost::plainWord(raw, plain, sizeof plain) ? @(plain) : @(raw);
}
}  // namespace

@interface CAB_VIEW_CLASS : NSView {
    AudioUnit _au;
    std::vector<frostcab::ParamDesc> _table;
    std::map<unsigned, const frostcab::ParamDesc *> _byId;
    std::map<unsigned, float> _val;
    std::vector<Hot> _hots;
    std::vector<TextLog> _texts;
    std::map<std::string, CGImageRef> _img;
    int _theme;
    int _sel;               // kPieceHead, kPieceCab, or a board pedal's index
    NSTimer *_timer;
    long _drag;             // the id being dragged, -1 none
    CGFloat _lastY;
    float _level;
    int _presetCount, _preset;
    std::vector<std::string> _presetNames;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)u;
@end

static void cabViewsAUGone(void *u) {
    void (^stop)(void) = ^{ for (CAB_VIEW_CLASS *v in liveViews().allObjects) [v auGone:u]; };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}

@implementation CAB_VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kW, kH)])) return nil;
    _au = au; _drag = -1; _level = 0; _preset = -1; _sel = kPieceHead;
    _table = frostcab::buildParams();
    for (auto &d : _table) { _byId[d.id] = &d; _val[d.id] = d.p.def; }
    NSString *saved = [prefs() stringForKey:@"frostCabTheme"];
    _theme = 1;
    for (int t = 0; t < kThemeCount; t++) if ([saved isEqualToString:@(kThemes[t].key)]) _theme = t;
    frost::live::onGone(cabViewsAUGone);
    [liveViews() addObject:self];
    [self readPresets];
    [self readAll];
    return self;
}
- (void)auGone:(void *)u {
    if (!_au || u != (void *)_au) return;
    [_timer invalidate]; _timer = nil;
    _au = nullptr;
    [self setNeedsDisplay:YES];
}
- (void)dealloc {
    [_timer invalidate];
    for (auto &kv : _img) if (kv.second) CGImageRelease(kv.second);
}
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---------------------------------------------------------------- pictures, from the bundle, loaded once
- (CGImageRef)image:(NSString *)name {
    std::string key = name.UTF8String;
    auto it = _img.find(key);
    if (it != _img.end()) return it->second;
    NSBundle *b = [NSBundle bundleForClass:[self class]];
    NSURL *u = [b URLForResource:name withExtension:@"png"] ?: [b URLForResource:name withExtension:@"jpg"];
    CGImageRef img = nullptr;
    if (u) {
        CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)u, nullptr);
        if (src) { img = CGImageSourceCreateImageAtIndex(src, 0, nullptr); CFRelease(src); }
    }
    _img[key] = img;
    return img;
}
static void drawImage(CGContextRef c, CGImageRef img, NSRect r) {   // into a flipped view, upright
    if (!img) return;
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, r.origin.x, NSMaxY(r)); CGContextScaleCTM(c, 1, -1);
    CGContextDrawImage(c, CGRectMake(0, 0, r.size.width, r.size.height), img);
    CGContextRestoreGState(c);
}

// ---------------------------------------------------------------- talking to the plugin (only while it is alive)
- (BOOL)withAU:(void (^)(AudioUnit u))f {
    AudioUnit u = _au;
    if (!u) return NO;
    if (!frost::live::with(u, [&] { f(u); })) { [self auGone:u]; return NO; }
    return YES;
}
- (BOOL)readAll {
    __block BOOL changed = NO;
    [self withAU:^(AudioUnit u) {
        for (auto &d : _table) {
            AudioUnitParameterValue v = d.p.def;
            if (AudioUnitGetParameter(u, d.id, kAudioUnitScope_Global, 0, &v) == noErr && v != _val[d.id]) { _val[d.id] = v; changed = YES; }
        }
        Float32 lv = 0; UInt32 sz = sizeof lv;
        if (AudioUnitGetProperty(u, kCabLevelProperty, kAudioUnitScope_Global, 0, &lv, &sz) == noErr && std::fabs(lv - _level) > 0.01f) { _level = lv; changed = YES; }
        AUPreset p{}; UInt32 psz = sizeof p;
        if (AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, &psz) == noErr) {
            if (p.presetName) CFRelease(p.presetName);
            int n = p.presetNumber >= 0 ? (int)p.presetNumber : -1;
            if (n != _preset) { _preset = n; changed = YES; }
        }
    }];
    return changed;
}
- (void)readPresets {
    [self withAU:^(AudioUnit u) {
        CFArrayRef list = nullptr; UInt32 sz = sizeof list;
        if (AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &sz) != noErr || !list) return;
        _presetNames.clear();
        for (CFIndex i = 0; i < CFArrayGetCount(list); i++) {
            const AUPreset *p = (const AUPreset *)CFArrayGetValueAtIndex(list, i);
            char buf[160] = "";
            if (p->presetName) CFStringGetCString(p->presetName, buf, sizeof buf, kCFStringEncodingUTF8);
            _presetNames.push_back(buf);
        }
        _presetCount = (int)_presetNames.size();
        CFRelease(list);
    }];
}
- (void)gesture:(unsigned)id begin:(BOOL)b {
    [self withAU:^(AudioUnit u) {
        AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
        e.mArgument.mParameter = {u, id, kAudioUnitScope_Global, 0};
        AUEventListenerNotify(nullptr, nullptr, &e);
    }];
}
- (void)set:(unsigned)id to:(float)v {
    auto it = _byId.find(id);
    if (it == _byId.end()) return;
    const frost::Param &p = it->second->p;
    v = std::clamp(v, p.min, p.max);
    if (p.unit == frost::Unit::Indexed || p.unit == frost::Unit::Switch) v = std::round(v);
    _val[id] = v;
    [self withAU:^(AudioUnit u) {
        AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, v, 0);
        AudioUnitParameter ap{u, id, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &ap);
    }];
    [self setNeedsDisplay:YES];
}
- (void)setOnce:(unsigned)id to:(float)v { [self gesture:id begin:YES]; [self set:id to:v]; [self gesture:id begin:NO]; }
- (void)choosePreset:(int)n {
    if (_presetCount <= 0) return;
    n = (n % _presetCount + _presetCount) % _presetCount;
    [self withAU:^(AudioUnit u) {
        AUPreset p{(SInt32)n, CFStringCreateWithCString(nullptr, _presetNames[n].c_str(), kCFStringEncodingUTF8)};
        AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p);
        CFRelease(p.presetName);
    }];
    _preset = n;
    [self readAll];
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- the clock: ~15 reads a second, a redraw only on change
- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) { [_timer invalidate]; _timer = nil; } }
- (void)viewDidMoveToWindow {
    [_timer invalidate]; _timer = nil;
    if (!self.window) return;
    __weak NSView *weakView = self;   // FL places its frame (the bar with the X) just after it adds the picture
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weakView.window) frostKeepWithFL(weakView); });
    if (!_au) return;
    __weak CAB_VIEW_CLASS *weakSelf = self;
    _timer = [NSTimer timerWithTimeInterval:1.0 / 15 repeats:YES block:^(NSTimer *) { [weakSelf tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)tick { if ([self readAll]) [self setNeedsDisplay:YES]; }

// ---------------------------------------------------------------- the rig's state, as the window sees it
- (int)amp { return (int)std::lround(_val[frostcab::kAmp]); }                 // 0 = no amp, j+1 = kAmps[j]
- (int)cab { return (int)std::lround(_val[frostcab::kCab]); }                 // the rig's Cabinet choice
- (unsigned)onId:(int)b { return frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId; }
- (BOOL)placed:(int)b { return _val[[self onId:b]] >= 0.5f; }
- (BOOL)pedalChosen { return _sel >= 0 && _sel < frostcab::kBoardCount; }
- (std::vector<const frostcab::ParamDesc *>)knobsOf:(int)owner {
    std::vector<const frostcab::ParamDesc *> ks;
    for (auto &d : _table) if (d.owner == owner && d.index >= 0) ks.push_back(&d);
    return ks;
}
// which cabinet picture: the rig's five, then the rotary speaker as its own Cabinet choice shows it
- (int)cabArt {
    int c = [self cab];
    if (c < frostcab::kCabRotary) return c;
    if (c == frostcab::kCabNone) return -1;
    for (auto &d : _table)
        if (d.owner == 200 && d.index == 0 && d.p.unit == frost::Unit::Indexed && d.p.choices) {
            std::string ch = d.p.choices[(int)std::lround(_val[d.id] - d.p.min)];
            return ch.find("122") != std::string::npos ? frostcab::kCabRotary : frostcab::kCabRotary + 1;
        }
    return frostcab::kCabRotary;
}
- (int)seat { int a = [self cabArt]; return a < 0 ? kSeatCount - 1 : a; }
- (NSString *)valueText:(const frostcab::ParamDesc &)d {
    float v = _val[d.id];
    switch (d.p.unit) {
        case frost::Unit::Indexed: { int i = (int)std::lround(v - d.p.min); return d.p.choices ? plainName(d.p.choices[i]) : [NSString stringWithFormat:@"%d", i]; }
        case frost::Unit::Switch: return v >= 0.5f ? @"ON" : @"OFF";
        case frost::Unit::Percent: return [NSString stringWithFormat:@"%.0f%%", v];
        case frost::Unit::Decibels: return [NSString stringWithFormat:@"%+.1f dB", v];
        default: { char t[32]; if (frost::plainValue(d.p.name, v, t, sizeof t)) return @(t); }   // inches, °F (kPlainUnits)
            return std::fabs(v) >= 100 ? [NSString stringWithFormat:@"%.0f", v] : [NSString stringWithFormat:@"%.1f", v];
    }
}

// ---------------------------------------------------------------- lettering: a light fill over a heavy dark outline
// Fitted to its room: the biggest size from `size` down to kCabMinTextPt at which it fits in `maxLines` lines inside
// r's width; drawn centred in r (align 1), from r's left (0) or to its right (2), from r's top. Logged for the check.
static NSDictionary *inkAttrs(CGFloat size, NSTextAlignment al, NSColor *fill, BOOL stroke) {
    NSMutableParagraphStyle *ps = [NSMutableParagraphStyle new]; ps.alignment = al; ps.lineBreakMode = NSLineBreakByWordWrapping;
    ps.lineHeightMultiple = 0.92;
    if (stroke)
        return @{NSFontAttributeName: inkFont(size), NSParagraphStyleAttributeName: ps, NSStrokeColorAttributeName: [NSColor colorWithWhite:0.03 alpha:1],
                 NSStrokeWidthAttributeName: @(std::max<CGFloat>(2.4, size * 0.09) / size * 200)};
    return @{NSFontAttributeName: inkFont(size), NSParagraphStyleAttributeName: ps, NSForegroundColorAttributeName: fill};
}
- (NSRect)ink:(NSString *)s in:(NSRect)r size:(CGFloat)size lines:(int)maxLines align:(int)align fill:(NSColor *)fill {
    NSTextAlignment al = align == 0 ? NSTextAlignmentLeft : align == 2 ? NSTextAlignmentRight : NSTextAlignmentCenter;
#ifdef CAB_TEXT_CONTROL   // the check's control: every word gets half its room, so tools/cab_check.mm must go red
    r.size.width *= 0.5;
#endif
    CGFloat sz = size; NSRect b = NSZeroRect; bool fits = false;
    for (;; sz -= 0.5) {
        NSDictionary *a = inkAttrs(sz, al, fill, NO);
        b = [s boundingRectWithSize:NSMakeSize(r.size.width, 1e4) options:NSStringDrawingUsesLineFragmentOrigin attributes:a];
        CGFloat lineH = inkFont(sz).ascender - inkFont(sz).descender + inkFont(sz).leading;
        int lines = (int)std::lround(b.size.height / (lineH * 0.92));
        // a single word wider than the room would be broken mid-word: that does not fit either
        bool wordsFit = true;
        for (NSString *w in [s componentsSeparatedByString:@" "])
            if ([w sizeWithAttributes:@{NSFontAttributeName: inkFont(sz)}].width > r.size.width + 0.5) wordsFit = false;
        fits = lines <= maxLines && wordsFit;
        if (fits || sz - 0.5 < kCabMinTextPt) break;
    }
    NSRect dr = NSMakeRect(r.origin.x, r.origin.y, r.size.width, b.size.height + 4);
    _texts.push_back({s.UTF8String, sz, fits, dr});
    NSShadow *sh = [NSShadow new]; sh.shadowColor = [NSColor colorWithWhite:0 alpha:0.75 * fill.alphaComponent]; sh.shadowOffset = NSMakeSize(0, -2); sh.shadowBlurRadius = 0;
    NSMutableDictionary *st = [inkAttrs(sz, al, fill, YES) mutableCopy]; st[NSShadowAttributeName] = sh;
    [s drawWithRect:dr options:NSStringDrawingUsesLineFragmentOrigin attributes:st];
    [s drawWithRect:dr options:NSStringDrawingUsesLineFragmentOrigin attributes:inkAttrs(sz, al, fill, NO)];
    return dr;
}
static NSColor *white(CGFloat a = 1) { return [NSColor colorWithWhite:1 alpha:a]; }
static NSColor *soft() { return [NSColor colorWithSRGBRed:0.86 green:0.84 blue:0.80 alpha:1]; }
// a solid triangle pointing left (dir -1) or right (+1), white with a dark rim: the arrows are shapes, not letters
static void arrow(CGContextRef c, NSPoint ctr, CGFloat s, int dir, CGFloat alpha = 1) {
    CGContextSaveGState(c);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, ctr.x + dir * s * 0.5, ctr.y);
    CGContextAddLineToPoint(c, ctr.x - dir * s * 0.45, ctr.y - s * 0.55);
    CGContextAddLineToPoint(c, ctr.x - dir * s * 0.45, ctr.y + s * 0.55);
    CGContextClosePath(c);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGContextSetRGBStrokeColor(c, 0.03, 0.03, 0.03, alpha); CGContextSetLineWidth(c, 4);
    CGContextSetRGBFillColor(c, 1, 1, 1, alpha);
    CGContextDrawPath(c, kCGPathFillStroke);
    CGContextRestoreGState(c);
}
// the chosen piece: white corner brackets over a dark rim (shape and lightness)
static void brackets(CGContextRef c, NSRect r) {
    CGFloat L = std::min<CGFloat>(22, std::min(r.size.width, r.size.height) * 0.3);
    for (int pass = 0; pass < 2; pass++) {
        CGContextSetLineWidth(c, pass ? 3 : 6.5); CGContextSetLineCap(c, kCGLineCapRound);
        if (pass) CGContextSetRGBStrokeColor(c, 1, 1, 1, 1); else CGContextSetRGBStrokeColor(c, 0, 0, 0, 0.85);
        CGFloat x0 = r.origin.x, y0 = r.origin.y, x1 = NSMaxX(r), y1 = NSMaxY(r);
        CGPoint seg[8][2] = {{{x0, y0 + L}, {x0, y0}}, {{x0, y0}, {x0 + L, y0}}, {{x1 - L, y0}, {x1, y0}}, {{x1, y0}, {x1, y0 + L}},
                             {{x0, y1 - L}, {x0, y1}}, {{x0, y1}, {x0 + L, y1}}, {{x1 - L, y1}, {x1, y1}}, {{x1, y1}, {x1, y1 - L}}};
        for (auto &s : seg) { CGContextMoveToPoint(c, s[0].x, s[0].y); CGContextAddLineToPoint(c, s[1].x, s[1].y); }
        CGContextStrokePath(c);
    }
}
// "◀ words ▶": two arrow shapes and the words between them; the arrows are click areas of `kind`
- (void)stepper:(NSString *)title in:(NSRect)r size:(CGFloat)fs lines:(int)lines kind:(CabHotKind)k id:(unsigned)id ctx:(CGContextRef)c {
    CGFloat aw = r.size.width < 140 ? 20 : 26;
    NSRect tr = NSMakeRect(r.origin.x + aw, r.origin.y, r.size.width - 2 * aw, r.size.height);
    NSRect drawn = [self ink:title in:tr size:fs lines:lines align:1 fill:white()];
    CGFloat my = drawn.origin.y + std::min(drawn.size.height, r.size.height) / 2;
    CGFloat as = aw < 26 ? 16 : 21;
    arrow(c, NSMakePoint(r.origin.x + aw / 2, my), as, -1); arrow(c, NSMakePoint(NSMaxX(r) - aw / 2, my), as, 1);
    _hots.push_back({NSMakeRect(r.origin.x - 4, my - 18, aw + 6, 36), k, id, -1});
    _hots.push_back({NSMakeRect(NSMaxX(r) - aw - 2, my - 18, aw + 6, 36), k, id, 1});
}

// ---------------------------------------------------------------- the strip's controls
// How wide a control needs to be for its words at full size: its name in two lines, and a choice's longest value
- (CGFloat)needOf:(const frostcab::ParamDesc &)d {
    NSDictionary *a = @{NSFontAttributeName: inkFont(15)};
    NSString *name = plainName(d.p.name);
    CGFloat longestWord = 0;
    for (NSString *w in [name componentsSeparatedByString:@" "]) longestWord = std::max(longestWord, [w sizeWithAttributes:a].width);
    CGFloat need = std::max<CGFloat>({70, longestWord + 10, [name sizeWithAttributes:a].width / 1.7 + 12});
    if (d.p.unit == frost::Unit::Indexed && d.p.choices) {
        CGFloat ch = 0;
        for (int i = 0; i <= (int)std::lround(d.p.max - d.p.min); i++)
            ch = std::max(ch, [plainName(d.p.choices[i]) sizeWithAttributes:@{NSFontAttributeName: inkFont(15)}].width);
        need = std::max(need, std::min<CGFloat>(ch + 50, 236));
    }
    return need;
}
- (void)control:(const frostcab::ParamDesc &)d cell:(NSRect)cell ctx:(CGContextRef)c {
    CGFloat cx = NSMidX(cell);
    NSRect labelR = NSMakeRect(cell.origin.x + 3, kKnobY + kKnobD / 2 + 8, cell.size.width - 6, 40);
    if (d.p.unit == frost::Unit::Indexed) {
        [self stepper:[self valueText:d] in:NSMakeRect(cell.origin.x + 2, kKnobY - 19, cell.size.width - 4, 38) size:15 lines:2 kind:kHotStep id:d.id ctx:c];
        _hots.push_back({NSMakeRect(cell.origin.x + 24, kKnobY - 20, cell.size.width - 48, 40), kHotStep, d.id, 1});
        [self ink:plainName(d.p.name) in:labelR size:14 lines:2 align:1 fill:soft()];
        return;
    }
    if (d.p.unit == frost::Unit::Switch) {   // a lamp: filled white = on, a hollow ring = off
        BOOL on = _val[d.id] >= 0.5f;
        NSRect lr = NSMakeRect(cx - 15, kKnobY - 15, 30, 30);
        CGContextSetRGBFillColor(c, 0, 0, 0, 0.9); CGContextFillEllipseInRect(c, NSInsetRect(lr, -3, -3));
        if (on) { CGContextSetRGBFillColor(c, 1, 1, 1, 1); CGContextFillEllipseInRect(c, lr); }
        else { CGContextSetRGBStrokeColor(c, 0.85, 0.85, 0.85, 1); CGContextSetLineWidth(c, 3); CGContextStrokeEllipseInRect(c, NSInsetRect(lr, 2, 2)); }
        _hots.push_back({NSInsetRect(lr, -12, -10), kHotToggle, d.id, 0});
        NSRect lab = [self ink:plainName(d.p.name) in:labelR size:14 lines:2 align:1 fill:soft()];
        [self ink:on ? @"ON" : @"OFF" in:NSMakeRect(cell.origin.x, NSMaxY(lab) - 2, cell.size.width, 20) size:14 lines:1 align:1 fill:white()];
        return;
    }
    CGFloat t = (_val[d.id] - d.p.min) / std::max(1e-6f, d.p.max - d.p.min);
    CGFloat a0 = M_PI * 0.75, a1 = M_PI * 2.25, a = a0 + t * (a1 - a0), rad = kKnobD / 2;
    NSRect kr = NSMakeRect(cx - rad, kKnobY - rad, kKnobD, kKnobD);
    CGContextSetRGBFillColor(c, 0, 0, 0, 0.5); CGContextFillEllipseInRect(c, NSOffsetRect(kr, 1.5, 2.5));
    CGContextSetRGBFillColor(c, 0.13, 0.12, 0.12, 1); CGContextFillEllipseInRect(c, kr);
    CGContextSetRGBStrokeColor(c, 0, 0, 0, 0.8); CGContextSetLineWidth(c, 1.5); CGContextStrokeEllipseInRect(c, kr);
    // the travel: a ring of the knob's range, lit up to the value (lightness, not hue)
    CGContextSetLineWidth(c, 4); CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.16); CGContextAddArc(c, cx, kKnobY, rad + 5, a0, a1, 0); CGContextStrokePath(c);
    CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.95); CGContextAddArc(c, cx, kKnobY, rad + 5, a0, a, 0); CGContextStrokePath(c);
    CGContextSetLineWidth(c, 3.5); CGContextSetRGBStrokeColor(c, 1, 1, 1, 1);
    CGContextMoveToPoint(c, cx + cos(a) * rad * 0.2, kKnobY + sin(a) * rad * 0.2);
    CGContextAddLineToPoint(c, cx + cos(a) * rad * 0.82, kKnobY + sin(a) * rad * 0.82); CGContextStrokePath(c);
    _hots.push_back({NSInsetRect(kr, -8, -8), kHotKnob, d.id, 0});
    NSRect lab = [self ink:plainName(d.p.name) in:labelR size:14 lines:2 align:1 fill:soft()];
    [self ink:[self valueText:d] in:NSMakeRect(cell.origin.x, NSMaxY(lab) - 2, cell.size.width, 20) size:14 lines:1 align:1 fill:white()];
}
// a row of controls across [x0, x1], each as wide as its words need (squeezed evenly when they cannot all have it)
- (void)controls:(const std::vector<const frostcab::ParamDesc *> &)ks from:(CGFloat)x0 to:(CGFloat)x1 ctx:(CGContextRef)c {
    if (ks.empty()) return;
    std::vector<CGFloat> need; CGFloat total = 0;
    for (auto *d : ks) { need.push_back([self needOf:*d]); total += need.back(); }
    CGFloat span = x1 - x0, k = std::min<CGFloat>(1, span / total), used = total * k, x = x0 + (span - used) / 2;
    for (size_t i = 0; i < ks.size(); i++) { CGFloat w = need[i] * k; [self control:*ks[i] cell:NSMakeRect(x, kStripY, w, kH - kStripY) ctx:c]; x += w; }
}

// ---------------------------------------------------------------- the picture
- (void)drawRect:(NSRect)dirty {
    CGContextRef c = NSGraphicsContext.currentContext.CGContext;
    _hots.clear(); _texts.clear();
    int amp = [self amp], cabArt = [self cabArt], seat = [self seat];
    if ([self pedalChosen] && ![self placed:_sel]) _sel = kPieceHead;

    // ---- the wall (16:9, as wide as the window; the strip covers what it does not reach)
    CGContextSetRGBFillColor(c, 0.04, 0.035, 0.04, 1); CGContextFillRect(c, self.bounds);
    drawImage(c, [self image:@(kThemes[_theme].art)], NSMakeRect(0, 0, kW, kW * 9 / 16));

    // ---- the cabinet, the head on it
    NSRect cabHit = NSZeroRect, headHit = NSZeroRect;
    if (cabArt >= 0) {
        drawImage(c, [self image:[NSString stringWithFormat:@"cab-%d", cabArt]], rectOf(kCabCrop[cabArt]));
        cabHit = rectOf(kCabHit[cabArt]);
    }
    if (amp > 0) {
        drawImage(c, [self image:[NSString stringWithFormat:@"head-%d-%d", amp - 1, seat]], rectOf(kHeadCrop[amp - 1][seat]));
        headHit = rectOf(kHeadHit[amp - 1][seat]);
    }
    // an empty place still answers a click: a dashed outline where the head (or the cabinet) would stand
    NSRect headPlace = amp > 0 ? headHit : rectOf(kHeadHit[0][seat]);
    // with no cabinet the head stands on the floor, and the cabinet is reached by its name and arrows alone
    NSRect cabPlace = cabArt >= 0 ? cabHit : NSZeroRect;
    for (NSRect r : {amp > 0 ? NSZeroRect : headPlace}) {
        if (NSIsEmptyRect(r)) continue;
        CGFloat dash[2] = {9, 7};
        CGContextSetLineDash(c, 0, dash, 2); CGContextSetLineWidth(c, 2.5); CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.75);
        CGPathRef p = CGPathCreateWithRoundedRect(NSInsetRect(r, 4, 4), 8, 8, nullptr); CGContextAddPath(c, p); CGContextStrokePath(c); CGPathRelease(p);
        CGContextSetLineDash(c, 0, nullptr, 0);
    }
    if (!NSIsEmptyRect(cabPlace)) _hots.push_back({cabPlace, kHotSelect, kPieceCab, 0});
    _hots.push_back({headPlace, kHotSelect, kPieceHead, 0});

    // the names beside them, with their arrows: the head's on its left, the cabinet's on its right
    {
        CGFloat w = 300, x1 = (NSIsEmptyRect(cabPlace) ? headPlace.origin.x : std::min(headPlace.origin.x, cabPlace.origin.x)) - 18;
        NSRect r = NSMakeRect(x1 - w, NSMidY(headPlace) - 34, w, 30);
        [self ink:@"AMP HEAD" in:r size:15 lines:1 align:1 fill:soft()];
        [self stepper:@(frostcab::kAmpChoices[amp]) in:NSMakeRect(r.origin.x, r.origin.y + 22, w, 50) size:22 lines:2 kind:kHotStep id:frostcab::kAmp ctx:c];
        _hots.push_back({NSMakeRect(r.origin.x + 26, r.origin.y, w - 52, 70), kHotSelect, kPieceHead, 0});
    }
    {
        CGFloat w = 300, x0 = std::max(NSMaxX(headPlace), NSIsEmptyRect(cabPlace) ? 0 : NSMaxX(cabPlace)) + 18;
        CGFloat my = cabArt >= 0 ? NSMidY(cabPlace) : NSMidY(headPlace);
        NSRect r = NSMakeRect(x0, my - 34, w, 30);
        [self ink:@"CABINET" in:r size:15 lines:1 align:1 fill:soft()];
        [self stepper:@(frostcab::kCabChoices[[self cab]]) in:NSMakeRect(x0, r.origin.y + 22, w, 50) size:22 lines:2 kind:kHotStep id:frostcab::kCab ctx:c];
        _hots.push_back({NSMakeRect(x0 + 26, r.origin.y, w - 52, 70), kHotSelect, kPieceCab, 0});
    }

    // ---- the pedals on the floor, in the board's order, then the empty spot
    std::vector<int> on;
    for (int b = 0; b < frostcab::kBoardCount; b++) if ([self placed:b]) on.push_back(b);
    int spots = (int)on.size() + ((int)on.size() < frostcab::kBoardCount ? 1 : 0);
    CGFloat slot = std::min<CGFloat>(122, (kW - 30) / std::max(spots, 1));
    std::vector<NSRect> pedalHit(frostcab::kBoardCount, NSZeroRect);
    for (int i = 0; i < spots; i++) {
        CGFloat cx = kW / 2 + (i - (spots - 1) / 2.0) * slot;
        NSRect labelR = NSMakeRect(cx - slot / 2 + 3, kPedalY + 6, slot - 6, 44);
        if (i < (int)on.size()) {
            int b = on[i];
            const char *code = frostcab::kBoard[b].info.subtype;
            int art = -1;
            for (int k = 0; k < kPedalArtCount; k++) if (!strcmp(kPedalArtCode[k], code)) art = k;
            CGFloat dx = cx - kPedalAnchor[0], dy = kPedalY - kPedalAnchor[1];
            if (art >= 0) {
                drawImage(c, [self image:[NSString stringWithFormat:@"pedal-%s", code]], NSOffsetRect(rectOf(kPedalCrop[art]), dx, dy));
                pedalHit[b] = NSOffsetRect(rectOf(kPedalHit[art]), dx, dy);
            } else {
                pedalHit[b] = NSMakeRect(cx - 36, kPedalY - 60, 72, 60);
            }
            [self ink:plainName(frostcab::kBoard[b].info.name) in:labelR size:15 lines:2 align:1 fill:b == _sel ? white() : soft()];
            _hots.push_back({NSUnionRect(pedalHit[b], labelR), kHotSelect, (unsigned)b, 0});
        } else {   // the empty spot: a dashed pedal outline with a plus
            NSRect r = NSMakeRect(cx - 34, kPedalY - 58, 68, 54);
            CGFloat dash[2] = {7, 6};
            CGContextSetLineDash(c, 0, dash, 2); CGContextSetLineWidth(c, 2.5); CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.85);
            CGPathRef p = CGPathCreateWithRoundedRect(r, 8, 8, nullptr); CGContextAddPath(c, p); CGContextStrokePath(c); CGPathRelease(p);
            CGContextSetLineDash(c, 0, nullptr, 0);
            CGContextSetLineWidth(c, 4); CGContextSetLineCap(c, kCGLineCapRound); CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.95);
            CGContextMoveToPoint(c, NSMidX(r) - 12, NSMidY(r)); CGContextAddLineToPoint(c, NSMidX(r) + 12, NSMidY(r));
            CGContextMoveToPoint(c, NSMidX(r), NSMidY(r) - 12); CGContextAddLineToPoint(c, NSMidX(r), NSMidY(r) + 12); CGContextStrokePath(c);
            [self ink:@"ADD A PEDAL" in:labelR size:15 lines:2 align:1 fill:white()];
            _hots.push_back({NSUnionRect(r, labelR), kHotAdd, 0, 0});
        }
    }

    // ---- the chosen piece's brackets
    NSRect selR = _sel == kPieceHead ? headPlace : _sel == kPieceCab ? cabPlace : [self pedalChosen] ? pedalHit[_sel] : NSZeroRect;
    if (!NSIsEmptyRect(selR)) brackets(c, NSInsetRect(selR, -7, -7));

    // ---- the top bar: the name, the output lamp, the presets, the themes
    {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat g[8] = {0, 0, 0, 0.72, 0, 0, 0, 0.0}; CGFloat at[2] = {0, 1};
        CGGradientRef gr = CGGradientCreateWithColorComponents(cs, g, at, 2);
        CGContextDrawLinearGradient(c, gr, CGPointMake(0, 0), CGPointMake(0, kBarH + 18), 0);
        CGGradientRelease(gr); CGColorSpaceRelease(cs);
    }
    NSRect title = [self ink:@"FROST CAB" in:NSMakeRect(18, 8, 170, 40) size:30 lines:1 align:0 fill:white()];
    {   // the output lamp: a ring that fills from the bottom with the level (shape and lightness), solid white at full scale
        NSRect lr = NSMakeRect(title.origin.x + 150, 16, 20, 20);
        CGContextSetRGBStrokeColor(c, 0, 0, 0, 0.9); CGContextSetLineWidth(c, 5); CGContextStrokeEllipseInRect(c, lr);
        CGContextSetRGBStrokeColor(c, 1, 1, 1, 0.9); CGContextSetLineWidth(c, 2); CGContextStrokeEllipseInRect(c, lr);
        CGFloat lv = std::min(1.f, _level);
        CGContextSaveGState(c); CGContextAddEllipseInRect(c, NSInsetRect(lr, 3, 3)); CGContextClip(c);
        CGContextSetRGBFillColor(c, 1, 1, 1, lv >= 0.99f ? 1 : 0.8);
        CGContextFillRect(c, NSMakeRect(lr.origin.x, NSMaxY(lr) - lv * lr.size.height, lr.size.width, lv * lr.size.height));
        CGContextRestoreGState(c);
    }
    NSString *pname = _preset >= 0 && _preset < _presetCount ? @(_presetNames[_preset].c_str()) : @"Presets";
    [self stepper:pname in:NSMakeRect(320, 12, 480, 30) size:18 lines:1 kind:kHotPreset id:0 ctx:c];
    for (int t = 0, x = (int)kW - 16; t < kThemeCount; t++) {
        int k = kThemeCount - 1 - t;
        NSString *s = @(kThemes[k].label);
        CGFloat w = [s sizeWithAttributes:@{NSFontAttributeName: inkFont(16)}].width + 8;
        NSRect r = NSMakeRect(x - w, 13, w, 26);
        BOOL chosen = k == _theme;
        [self ink:s in:r size:16 lines:1 align:1 fill:chosen ? white() : white(0.62)];   // the chosen wall bright, the others dim: no underline (his pick 2026-11-27, "Remove it"; FrostMilano docs/rulings/ui.md)
        _hots.push_back({NSInsetRect(r, -4, -6), kHotTheme, (unsigned)k, 0});
        x -= (int)w + 18;
    }

    // ---- the strip: the chosen piece's name and its knobs, big; the rig's input and output always at the right
    CGContextSetRGBFillColor(c, 0.055, 0.05, 0.055, 0.97); CGContextFillRect(c, NSMakeRect(0, kStripY, kW, kH - kStripY));
    CGContextSetRGBFillColor(c, 1, 1, 1, 0.22); CGContextFillRect(c, NSMakeRect(0, kStripY, kW, 1.5));
    const CGFloat leftW = 232, ioX = kW - 168;
    NSString *kind = nil, *name = nil; std::vector<const frostcab::ParamDesc *> ks;
    CabHotKind swapKind = kHotStep; unsigned swapId = 0;
    if (_sel == kPieceHead) {
        kind = @"AMP HEAD"; name = @(frostcab::kAmpChoices[amp]); swapId = frostcab::kAmp;
        if (amp > 0) ks = [self knobsOf:100 + amp - 1];
    } else if (_sel == kPieceCab) {
        kind = @"CABINET"; name = @(frostcab::kCabChoices[[self cab]]); swapId = frostcab::kCab;
        if ([self cab] == frostcab::kCabRotary) ks = [self knobsOf:200];
        else if ([self cab] != frostcab::kCabNone) for (int i : {frostcab::kMicPos, frostcab::kMicDist, frostcab::kRoom}) ks.push_back(_byId[(unsigned)i]);
    } else {
        int pos = 1, n = 0;
        for (int b = 0; b < frostcab::kBoardCount; b++) if ([self placed:b]) { n++; if (b < _sel) pos++; }
        kind = [NSString stringWithFormat:@"PEDAL %d OF %d", pos, n]; name = plainName(frostcab::kBoard[_sel].info.name);
        swapKind = kHotSwap; ks = [self knobsOf:_sel];
    }
    [self ink:kind in:NSMakeRect(16, kStripY + 12, leftW - 16, 22) size:15 lines:1 align:1 fill:soft()];
    [self stepper:name in:NSMakeRect(12, kStripY + 34, leftW - 8, 58) size:22 lines:2 kind:swapKind id:swapId ctx:c];
    if ([self pedalChosen]) {
        NSRect r = [self ink:@"TAKE IT OFF THE BOARD" in:NSMakeRect(16, kStripY + 104, leftW - 16, 24) size:15 lines:1 align:1 fill:white()];
        // no bar under it: no underline anywhere in his UI (FrostMilano docs/rulings/ui.md, 2026-10-09; the website window never had one)
        _hots.push_back({NSInsetRect(r, 0, -6), kHotTakeOff, 0, 0});
    }
    if (ks.empty()) {
        NSString *why = _sel == kPieceHead ? @"No amp: the pedals go straight to the cabinet." : @"No cabinet: you hear the amp's own output.";
        [self ink:why in:NSMakeRect(leftW + 20, kStripY + 56, ioX - leftW - 40, 30) size:17 lines:1 align:1 fill:soft()];
    }
    [self controls:ks from:leftW + 14 to:ioX - 14 ctx:c];
    CGContextSetRGBFillColor(c, 1, 1, 1, 0.22); CGContextFillRect(c, NSMakeRect(ioX, kStripY + 14, 1.5, kH - kStripY - 28));
    [self controls:{_byId[(unsigned)frostcab::kInputDb], _byId[(unsigned)frostcab::kOutputDb]} from:ioX + 8 to:kW - 6 ctx:c];

    if (!_au) {
        CGContextSetRGBFillColor(c, 0, 0, 0, 0.6); CGContextFillRect(c, self.bounds);
        [self ink:@"this plugin has been closed" in:NSMakeRect(0, kH / 2 - 16, kW, 34) size:22 lines:1 align:1 fill:white()];
    }
}

// ---------------------------------------------------------------- the mouse
- (const Hot *)hotAt:(NSPoint)p { for (auto it = _hots.rbegin(); it != _hots.rend(); ++it) if (NSPointInRect(p, it->r)) return &*it; return nullptr; }
// the next pedal not on the floor, from b in direction dir (wrapping), or -1 when every pedal is down
- (int)freePedalFrom:(int)b dir:(int)dir {
    int n = frostcab::kBoardCount;
    for (int k = 1; k < n; k++) { int c = ((b + dir * k) % n + n) % n; if (![self placed:c]) return c; }
    return -1;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const Hot *h = [self hotAt:p];
    if (!h) return;
    BOOL back = (e.modifierFlags & NSEventModifierFlagOption) != 0;
    switch (h->kind) {
        case kHotKnob:
            if (e.clickCount == 2) { [self setOnce:h->id to:_byId[h->id]->p.def]; return; }
            _drag = h->id; _lastY = p.y; [self gesture:h->id begin:YES]; [self setNeedsDisplay:YES]; return;
        case kHotStep: {
            const frost::Param &q = _byId[h->id]->p;
            int n = (int)(q.max - q.min + 1), dir = back ? -h->dir : h->dir;
            int v = (int)std::lround(_val[h->id] - q.min);
            if (h->id == frostcab::kAmp) _sel = kPieceHead;
            if (h->id == frostcab::kCab) _sel = kPieceCab;
            [self setOnce:h->id to:q.min + ((v + dir) % n + n) % n];
            return;
        }
        case kHotToggle: [self setOnce:h->id to:_val[h->id] >= 0.5f ? 0 : 1]; return;
        case kHotPreset: [self choosePreset:(_preset < 0 ? (h->dir > 0 ? 0 : -1) : _preset + h->dir)]; return;
        case kHotTheme: [self setTheme:(int)h->id]; return;
        case kHotSelect: _sel = (int)h->id; [self setNeedsDisplay:YES]; return;
        case kHotAdd: {
            int b = [self freePedalFrom:-1 dir:1];
            if (b >= 0) { [self setOnce:[self onId:b] to:1]; _sel = b; }
            return;
        }
        case kHotSwap: {
            if (![self pedalChosen]) return;
            int b = [self freePedalFrom:_sel dir:h->dir];
            if (b < 0) return;   // every pedal is already down
            [self setOnce:[self onId:_sel] to:0]; [self setOnce:[self onId:b] to:1]; _sel = b;
            return;
        }
        case kHotTakeOff: {
            if (![self pedalChosen]) return;
            int was = _sel;
            [self setOnce:[self onId:was] to:0];
            _sel = kPieceHead;
            for (int k = 1; k < frostcab::kBoardCount; k++) {   // the nearest pedal still down, else the head
                if (was + k < frostcab::kBoardCount && [self placed:was + k]) { _sel = was + k; break; }
                if (was - k >= 0 && [self placed:was - k]) { _sel = was - k; break; }
            }
            [self setNeedsDisplay:YES];
            return;
        }
    }
}
- (void)mouseDragged:(NSEvent *)e {
    if (_drag < 0) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const frost::Param &q = _byId[(unsigned)_drag]->p;
    CGFloat per = (e.modifierFlags & NSEventModifierFlagShift) ? 1200 : 220;   // pixels for the full range
    [self set:(unsigned)_drag to:_val[(unsigned)_drag] + (_lastY - p.y) / per * (q.max - q.min)];
    _lastY = p.y;
}
- (void)mouseUp:(NSEvent *)e { if (_drag >= 0) { [self gesture:(unsigned)_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; } }
- (void)scrollWheel:(NSEvent *)e {
    const Hot *h = [self hotAt:[self convertPoint:e.locationInWindow fromView:nil]];
    if (!h || h->kind != kHotKnob) return;
    const frost::Param &q = _byId[h->id]->p;
    [self set:h->id to:_val[h->id] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) * (q.max - q.min)];
}
- (void)setTheme:(int)t {
    _theme = std::clamp(t, 0, kThemeCount - 1);
    [prefs() setObject:@(kThemes[_theme].key) forKey:@"frostCabTheme"];
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- what the check asks (tools/cab_check.mm)
// The click areas and the words' record are made by drawing: the check draws a fresh frame first
// (frost::hostcheck::cachedSnapshot; a window nobody can see does not draw on -display).
- (int)themeIndex { return _theme; }
- (int)selectedPiece { return _sel; }
- (void)selectPiece:(int)s { _sel = s; [self setNeedsDisplay:YES]; }
// the n-th click area of this kind (and id, when id >= 0) in the last frame drawn; NSZeroRect when there is none
- (NSRect)rectForKind:(int)k id:(long)id nth:(int)n {
    for (auto &h : _hots) if (h.kind == k && (id < 0 || h.id == (unsigned)id) && n-- == 0) return h.r;
    return NSZeroRect;
}
// every word drawn in the last frame: {text, size, fits}
- (NSArray *)textReport {
    NSMutableArray *a = [NSMutableArray new];
    for (auto &t : _texts) [a addObject:@{@"text": @(t.s.c_str()), @"size": @(t.size), @"fits": @(t.fits)}];
    return a;
}
- (BOOL)pluginGone { return _au == nullptr; }
@end

@interface CAB_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation CAB_FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @(frostcab::kName); }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[CAB_VIEW_CLASS alloc] initWithAU:au]); }
@end
