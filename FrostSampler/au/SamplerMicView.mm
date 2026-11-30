// FROST SAMPLER MIC's window: the recording window, drawn in code from plan/recording-window-mockup.png (his pick of
// 2026-11-24: grown out of Frost Booth Sheet, the note list white with a checkerboard strip across its top).
//
// Top: the name, the RECORDING pill (a click pauses and resumes), the instrument's name (a click renames it) and its list
// (a click changes it, while nothing is counted: an arrow in its box says so). Left: NOW PLAY, the note big, where it is,
// how loud. Middle: the neck with a ring on the string and fret (a drawing until the instrument has its 3D model; for a
// line with no fret, the neck bare and what to do with the instrument). Under it a box a pluck (soft, medium, hard), the
// last two things it said, and the mic's level. Right: the list. Bottom: the buttons.
//
// He is colour-blind: nothing is told by hue. A counted pluck is a WHITE box with a tick, the next one a dashed box, a
// refused one a DARK box with a cross and the reason in words; a done line is struck through with a tick, the line he
// is on is framed with an arrow. Every word is 13 pt or more and shrunk to fit, never cut (kit/view_ink.h's sweeps;
// tools/hosttest.mm reads them).
//
// 2026-11-29: a take FL lost (it closed or crashed while a Mic was recording; src/take_file.hpp) is a card over the neck
// with KEEP IT and NOT NOW, and the big ALL DONE POPS when this window sees the list finish: the checkered frame springs
// in, the tick pops, the words grow in and two rings ripple out from the tick, about 0.9 s, then it is the still frame
// exactly. A window opened on a list already done shows it still, and so does a Mac set to Reduce motion.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "fs_params.h"
#include "fs_view.h"                             // what the two windows share
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"     // the window clock, keep-with-FL, the live-view list (SUITE.md rule 1)
#include "../../FrostSuite/kit/view_ink.h"      // rgb, line, wrapped, the word sweeps
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized
#include <cmath>
#include <string>

#define VIEW_CLASS FrostSamplerMicView_1
#define FACTORY_CLASS FrostSamplerMicViewFactory_1

using namespace frostsampler;

namespace mic {
constexpr CGFloat kW = 1200, kH = 760;
constexpr int kBg = 0x101217, kInk = 0xE8EAF0, kDim = 0xA9AFBD, kRule = 0x2A2E38, kEdge = 0x5B6170, kDarkBox = 0x2B2F39, kPaper = 0xFFFFFF, kPaperInk = 0x16181D,
              kPaperDim = 0x4A4D57, kPaperDone = 0x8B8E98, kPaperRule = 0xD6D8DF, kPaperCur = 0xEEF0F6, kNeck = 0x05070C, kBarFill = 0xD6D9E0;
static CGRect pill() { return CGRectMake(282, 11, 168, 30); }
static CGRect nameBox() { return CGRectMake(700, 8, 230, 36); }
static CGRect listBox() { return CGRectMake(942, 8, 242, 36); }
static CGRect neck() { return CGRectMake(232, 112, 640, 301); }
static CGRect script() { return CGRectMake(890, 64, 294, 618); }
constexpr CGFloat kRowH = 46, kHeadH = 30, kStrip = 16, kListTop = 64;   // the list's rows, section heads, its checkerboard strip
struct Btn { const char *word; CGRect r; Button press; bool white; };
static const Btn kButtons[] = {
    {"◀ BACK", CGRectMake(18, 707, 104, 40), Button::Back, false},
    {"UNDO TAKE", CGRectMake(134, 707, 132, 40), Button::Undo, false},
    {"+1 TAKE", CGRectMake(278, 707, 104, 40), Button::PlusTake, false},
    {"REDO LINE", CGRectMake(394, 707, 126, 40), Button::RedoLine, false},
    {"NEXT ▶", CGRectMake(532, 707, 100, 40), Button::Next, false},
    {"PLAY IT", CGRectMake(644, 707, 100, 40), Button::Save, true},
    {"START OVER", CGRectMake(756, 707, 136, 40), Button::StartOver, false},
};
// A font is NEVER nil here: a nil font throws inside the drawing and takes the host down with it. AppKit's
// monospacedSystemFontOfSize:weight: did return nil, 77 times in one run of tools/hosttest (2026-11-25, sizes 13 and 14,
// on the main thread), so the list's figures are Menlo by name (the mock-up's own font) and every font has a fallback.
static NSFont *sans(CGFloat size, bool bold) { return [NSFont systemFontOfSize:size weight:bold ? NSFontWeightHeavy : NSFontWeightMedium] ?: [NSFont systemFontOfSize:size] ?: [NSFont userFontOfSize:size]; }
static NSFont *mono(CGFloat size, bool bold) { return [NSFont fontWithName:bold ? @"Menlo-Bold" : @"Menlo-Regular" size:size] ?: [NSFont userFixedPitchFontOfSize:size] ?: sans(size, bold); }
static NSString *ns(const std::string &s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }
static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }
// a tick or a cross drawn as strokes, so it never depends on a font having the glyph
static void mark(CGRect r, bool tick, NSColor *c, CGFloat w) {
    NSBezierPath *p = [NSBezierPath bezierPath]; p.lineWidth = w; p.lineCapStyle = NSLineCapStyleRound; p.lineJoinStyle = NSLineJoinStyleRound;
    const CGFloat x = r.origin.x, y = r.origin.y, s = r.size.width;
    if (tick) { [p moveToPoint:NSMakePoint(x + s * 0.24, y + s * 0.54)]; [p lineToPoint:NSMakePoint(x + s * 0.43, y + s * 0.72)]; [p lineToPoint:NSMakePoint(x + s * 0.76, y + s * 0.30)]; }
    else { [p moveToPoint:NSMakePoint(x + s * 0.28, y + s * 0.28)]; [p lineToPoint:NSMakePoint(x + s * 0.72, y + s * 0.72)]; [p moveToPoint:NSMakePoint(x + s * 0.72, y + s * 0.28)]; [p lineToPoint:NSMakePoint(x + s * 0.28, y + s * 0.72)]; }
    [c setStroke]; [p stroke];
}
constexpr double kPopS = 0.9;   // the ALL DONE pop's length
static double clamp01(double t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static double outBack(double t) { const double c1 = 1.70158, c3 = c1 + 1, u = t - 1; return 1 + c3 * u * u * u + c1 * u * u; }   // overshoots a little, then settles
static double outCubic(double t) { const double u = 1 - t; return 1 - u * u * u; }
// scale the drawing about a point (the pop's springs); undone by restoreGraphicsState
static void scaleAbout(CGPoint c, CGFloat k) { NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:c.x yBy:c.y]; [t scaleBy:k]; [t translateXBy:-c.x yBy:-c.y]; [t concat]; }
static void checker(CGRect r, CGFloat sq) {
    [rgb(0xFFFFFF) setFill]; NSRectFill(r);
    [rgb(0x000000) setFill];
    for (int row = 0; row * sq < r.size.height; row++) for (int col = (row & 1); col * sq < r.size.width; col += 2)
        NSRectFill(CGRectIntersection(r, CGRectMake(r.origin.x + col * sq, r.origin.y + row * sq, sq, sq)));
}
}  // namespace mic

@interface VIEW_CLASS : FrostSamplerBaseView_1 <NSTextFieldDelegate> {
    Snapshot _s;
    NoteList _list;            // the lines of _s.listId
    CGFloat _scroll;           // the list's scroll, in points from its top
    CGFloat _shown;            // the scroll as drawn: snapped back to the top of a heading or a row, so no row is cut in half
    bool _userScrolled; double _userScrollT;
    float _level;              // the meter, smoothed
    NSTextField *_rename;
    NSString *_note; double _noteT;   // a word from the window itself (why a click did nothing)
    double _startOverT;        // when START OVER was last clicked (a second click within a second does it)
    uint32_t _noteSeen; double _recNoteT;   // the recorder's own words: the last one shown, and since when
    std::vector<std::pair<int, int>> _pos;  // per line: the string and fret it is played on (-1 none), from the list or its words
    int _strings, _short;                   // how many strings the neck has; the short one (a banjo's 5th), or -1
    int _lonelyHeads;   // headings drawn with no row under them in the last drawing (the host test reads it; must be 0)
    NSString *_markKind; CGFloat _markX, _wireX, _gapX, _pegX;   // what the neck drew last (the host test reads it)
    int _xs;                                                      // how many muted-string Xs the neck drew last
    CGRect _bigPlay;                                              // the finish's own PLAY IT (zero when not drawn)
    CGRect _keep, _notNow;                                        // the left-over card's buttons (zero when not drawn)
    double _popT;                                                 // when the ALL DONE pop began (0: none)
    bool _wasFinish, _sawWork;                                    // the finish was drawn last time; this window saw the list not done
}
- (instancetype)initWithAU:(AudioUnit)au;
FROST_INK_SWEEP_ASKS
- (NSString *)said;            // the newest words on the window (the host test reads them)
- (NSString *)note;            // the window's own word, why a click did nothing (the host test reads it)
- (void)showLine:(int)line;    // scroll the list to a line (the host test photographs each)
- (NSString *)drawnWords;      // every word the last drawing put on the window, joined by " | " (the host test reads them)
- (int)lonelyHeads;            // list headings drawn with no row under them (must be 0)
- (NSArray *)markInfo;         // the neck's mark: @[kind ("ring", "diamond", "x" for muted strings, "finish" for the big
                               // ALL DONE, "none"), its x, the fret wire's x, the middle of the fret's space, the short
                               // string's peg x (-1 none), how many muted-string Xs]
- (CGRect)bigPlay;             // the finish's own PLAY IT, in the window's points (zero when not drawn)
- (bool)deadButton:(frostsampler::Button)b;   // a button drawn dark because it can do nothing now
- (NSArray *)leftoverButtons;  // @[KEEP IT, NOT NOW or OK] as NSValue rects (zero when the card is not drawn)
- (double)popAge;              // seconds since the ALL DONE pop began (-1: no pop began; past 0.9 it is over)
- (void)popAt:(double)age;     // draw the pop as it is `age` seconds in (the host test films it)
@end

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithAU:au size:NSMakeSize(mic::kW, mic::kH)])) return nil;
    _level = -120; _note = @""; _noteSeen = 0; _recNoteT = -100; _strings = 0; _short = -1;
    [self pull];
    return self;
}
FROST_INK_SWEEP_ANSWERS
- (NSString *)said { return mic::ns(_s.said[0]); }
- (NSString *)note { return _note ?: @""; }
- (NSString *)drawnWords { return gInkWords ? [gInkWords componentsJoinedByString:@" | "] : @""; }
- (int)lonelyHeads { return _lonelyHeads; }
- (NSArray *)markInfo { return @[_markKind ?: @"none", @(_markX), @(_wireX), @(_gapX), @(_pegX), @(_xs)]; }
- (CGRect)bigPlay { return _bigPlay; }
- (NSArray *)leftoverButtons { return @[[NSValue valueWithRect:_keep], [NSValue valueWithRect:_notNow]]; }
- (double)popAge { return _popT > 0 ? CACurrentMediaTime() - _popT : -1; }
- (void)popAt:(double)age { _popT = CACurrentMediaTime() - age; _wasFinish = true; }
// past the last line, +1 TAKE and REDO LINE have no line to act on, and NEXT has nowhere to go once nothing is owed
// (with lines owed, NEXT goes to the first of them). PLAY IT with everything already saved has nothing new to file.
- (bool)deadButton:(Button)b {
    if (!_s.ready) return false;
    const bool past = _s.finished || _s.line >= _list.size();
    if (b == Button::PlusTake || b == Button::RedoLine) {
        if (past) return true;
        // +1 TAKE has nothing to add on a line that has all its plucks (REDO LINE is how it is recorded again)
        return b == Button::PlusTake && (_s.line < (int)_s.counts.size() ? _s.counts[_s.line] : 0) >= _list.lines[_s.line].takes;
    }
    if (b == Button::Next) return past && [self firstOwed] < 0;
    if (b == Button::Save) return [self finishBig] && !_s.unsaved && _s.saving != 1;
    if (b == Button::Undo) return _s.plucksCounted == 0 && !_s.keeping;   // nothing counted, nothing ringing: nothing to take back
    return false;
}
// lines that still need plucks (this sitting's and the folder's count), and the first of them (-1 none)
- (int)firstOwed { for (int i = 0; i < _list.size(); i++) if ((i < (int)_s.counts.size() ? _s.counts[i] : 0) < _list.lines[i].takes) return i; return -1; }
- (int)owedLines { int o = 0; for (int i = 0; i < _list.size(); i++) if ((i < (int)_s.counts.size() ? _s.counts[i] : 0) < _list.lines[i].takes) o++; return o; }
// every line has its plucks: the neck gives way to the big finish. Not merely past the last line: stepping past it with
// lines still owed is THE END, with how many are owed.
- (bool)finishBig { const bool haveLine = _s.ready && !_s.finished && _s.line < _list.size(); return _s.ready && !haveLine && [self owedLines] == 0 && (_s.plucksCounted || _s.plucksHave); }

// the plugin's recorder, only while the plugin is alive
- (bool)recorder:(void (^)(Recorder *))f {
    AudioUnit u = _au;
    return frost::live::with(u, [&] {
        Recorder *r = nullptr; UInt32 sz = sizeof r;
        if (AudioUnitGetProperty(u, kMicRecorderProperty, kAudioUnitScope_Global, 0, &r, &sz) == noErr && r) f(r);
    });
}
- (void)pull {
    __block Snapshot s; __block bool got = false;
    [self recorder:^(Recorder *r) { s = r->snapshot(); got = true; }];
    if (!got) return;
    if (s.listId != _list.id) { NoteList l; if (findList(s.listId, l)) _list = l; _scroll = 0; _userScrolled = false; [self placeLines]; }
    // newer words push older ones down: the recorder's own, a save's or a new pluck's take the place of what was there
    const bool newer = (s.saving && s.saving != _s.saving) || s.said[0] != _s.said[0];
    if (s.noteSerial != _noteSeen) { _noteSeen = s.noteSerial; _recNoteT = CACurrentMediaTime(); _note = @""; }
    else if (newer) { _note = @""; _recNoteT = -100; }
    _s = s;
}
- (void)press:(Button)b arg:(int)a { [self recorder:^(Recorder *r) { r->press(b, a); }]; _userScrolled = false; }
- (void)tick {
    [super tick];
    _level = _s.levelDb > _level ? _s.levelDb : _level + (_s.levelDb - _level) * 0.25f;
    if (_userScrolled && CACurrentMediaTime() - _userScrollT > 6) _userScrolled = false;
}

// Where each line is played, for the neck. A list made from an instrument's strings says it (LineInfo); a Booth Sheet line
// says it in words ("low E string, 3rd fret", "high E string, touch over the 12th fret", "low E open, palm ..."), read here.
- (void)placeLines {
    static const char *kGuitar[] = {"low E", "A", "D", "G", "B", "high E"};
    _pos.assign(_list.size(), {-1, -1}); _strings = 0; _short = -1;
    for (const Instrument &in : kInstruments) if (_list.id == in.id) for (int k = 0; k < in.strings; k++) if (!strncmp(in.string[k].name, "short", 5)) _short = k;
    for (int i = 0; i < _list.size(); i++) {
        const LineInfo &li = _list.info[i];
        if (li.string >= 0) { _pos[i] = {li.string, li.fret}; _strings = std::max(_strings, li.string + 1); continue; }
        const std::string w = _list.lines[i].where;
        int st = -1;
        for (int k = 5; k >= 0 && st < 0; k--) {
            const std::string n = kGuitar[k];
            if (!w.compare(0, n.size() + 7, n + " string") || !w.compare(0, n.size() + 5, n + " open")) st = k;
        }
        if (st < 0) continue;
        int fret = -1; const size_t f = w.find(" fret");
        if (w.find("open") != std::string::npos && w.find("open") < (f == std::string::npos ? w.size() : f)) fret = 0;
        else if (f != std::string::npos) { size_t a = f; while (a > 0 && !isdigit((unsigned char)w[a - 1])) a--; size_t b = a; while (b > 0 && isdigit((unsigned char)w[b - 1])) b--; if (b < a) fret = atoi(w.substr(b, a - b).c_str()); }
        if (fret < 0) continue;
        _pos[i] = {st, fret}; _strings = 6;
    }
}

// ---------------------------------------------------------------- the list's geometry
// what a row says under its cue: the fret for a fretted note, else where to play it
- (NSString *)whereOf:(int)i {
    const LineInfo &li = _list.info[i];
    return mic::ns(li.string >= 0 ? (li.fret ? ordinal(li.fret) + " fret" : std::string("open")) : std::string(_list.lines[i].where));
}
// a row is taller when its "where" needs two lines at 13 pt
- (CGFloat)rowHeight:(int)i {
    const CGFloat w = mic::script().size.width - 20 - 54 - 10;
    return [[self whereOf:i] sizeWithAttributes:@{NSFontAttributeName: mic::sans(13, false)}].width > w ? mic::kRowH + 17 : mic::kRowH;
}
- (CGFloat)rowTop:(int)line {   // from the top of the list's lines
    CGFloat y = 0; const char *sec = "";
    for (int i = 0; i < _list.size(); i++) {
        if (strcmp(sec, _list.lines[i].section)) { y += mic::kHeadH; sec = _list.lines[i].section; }
        if (i == line) return y;
        y += [self rowHeight:i];
    }
    return y;
}
- (CGFloat)snapped:(CGFloat)v {   // the first heading or row top at or below v (forward, so the last line can always be seen)
    CGFloat y = 0; const char *sec = "";
    for (int i = 0; i < _list.size(); i++) {
        if (strcmp(sec, _list.lines[i].section)) { if (y >= v - 0.5) return y; y += mic::kHeadH; sec = _list.lines[i].section; }
        if (y >= v - 0.5) return y;
        y += [self rowHeight:i];
    }
    return v;
}
- (CGRect)listBody { CGRect s = mic::script(); return CGRectMake(s.origin.x, s.origin.y + mic::kStrip + 50, s.size.width, s.size.height - mic::kStrip - 56); }
- (void)showLine:(int)line { _scroll = [self rowTop:line] - 60; _userScrolled = true; _userScrollT = CACurrentMediaTime() + 3600; [self setNeedsDisplay:YES]; }

// ---------------------------------------------------------------- drawing
- (void)drawRect:(NSRect)dirty {
    using namespace mic;
    inkBeginPass();
    [rgb(kBg) setFill]; NSRectFill(self.bounds);
    const Snapshot &s = _s;
    const bool haveLine = s.ready && !s.finished && s.line < _list.size();
    const int owed = [self owedLines];
    const bool finishBig = [self finishBig];
    _bigPlay = CGRectZero; _keep = _notNow = CGRectZero;
    // the pop, once, when a pluck counted in this sitting finishes the list in THIS window (not on opening one already done, nor
    // on naming a folder that holds it all; never with Reduce motion)
    if (finishBig && !_wasFinish && _sawWork && s.plucksCounted > 0 && !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion) _popT = CACurrentMediaTime();
#ifdef FS_POP_CONTROL   // the host test's control: no pop at all
    _popT = 0;
#endif
    if (!finishBig) _popT = 0;
    _wasFinish = finishBig; if (s.ready && !finishBig) _sawWork = true;

    // ---- the top bar
    checker(CGRectMake(18, 13, 26, 26), 6.5); strokeRound(CGRectMake(18, 13, 26, 26), 0, rgb(0xFFFFFF), 2);
    line(@"FROST SAMPLER", CGPointMake(58, 26), sans(22, true), rgb(kInk), 216, -1);
    {
        const CGRect p = pill();
        const bool rec = s.ready && s.keeping;
        if (rec) strokeRound(p, 6, rgb(0xFFFFFF), 2); else fillRound(p, 6, rgb(0xFFFFFF));
        NSString *w = !s.ready ? @"WAITING FOR FL" : s.rateChanged ? @"RATE CHANGED" : s.full ? (s.fullWhy == 2 ? @"DISK FULL" : @"FULL") : s.paused ? @"PAUSED" : rec ? @"RECORDING" : @"NOT RECORDING";
        NSColor *c = rec ? rgb(0xFFFFFF) : rgb(kBg);
        if (rec) { [c setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(p.origin.x + 14, p.origin.y + 10, 10, 10)] fill]; }
        else if (s.paused) { [c setFill]; NSRectFill(CGRectMake(p.origin.x + 14, p.origin.y + 9, 4, 12)); NSRectFill(CGRectMake(p.origin.x + 21, p.origin.y + 9, 4, 12)); }
        line(w, CGPointMake(p.origin.x + (rec || s.paused ? 34 : 12), CGRectGetMidY(p)), sans(15, true), c, p.size.width - (rec || s.paused ? 42 : 20), -1);
    }
    if (!_rename) {
        strokeRound(nameBox(), 6, rgb(kRule), 1.5);
        line([mic::ns(s.instrument) uppercaseString], CGPointMake(nameBox().origin.x + 12, 26), sans(16, true), rgb(kInk), nameBox().size.width - 24, -1);
    }
    strokeRound(listBox(), 6, rgb(kRule), 1.5);
    const bool canSwitch = s.ready && s.plucksCounted == 0;   // a click steps to the next list (an arrow says so)
    line(mic::ns(s.listName), CGPointMake(listBox().origin.x + 10, 26), sans(14, false), rgb(kDim), listBox().size.width - (canSwitch ? 40 : 20), -1);
    if (canSwitch) {
        const CGRect b = listBox(); NSBezierPath *a = [NSBezierPath bezierPath]; const CGFloat cx = CGRectGetMaxX(b) - 16, cy = CGRectGetMidY(b);
        [a moveToPoint:NSMakePoint(cx - 4, cy - 6)]; [a lineToPoint:NSMakePoint(cx + 4, cy)]; [a lineToPoint:NSMakePoint(cx - 4, cy + 6)]; [a closePath];
        [rgb(kInk) setFill]; [a fill];
    }
    [rgb(kRule) setFill]; NSRectFill(CGRectMake(0, 52, kW, 1));

    // ---- NOW PLAY
    const bool lineFull = haveLine && (s.line < (int)s.counts.size() ? s.counts[s.line] : 0) >= _list.lines[s.line].takes;
    line(s.ready && !haveLine ? @"WHAT NOW" : lineFull ? @"THIS LINE IS DONE" : @"NOW PLAY", CGPointMake(18, 76), sans(13, true), rgb(kDim), 200, -1);
    if (haveLine) {
        const boothsheet::Line &ln = _list.lines[s.line];
        const int count = s.counts.empty() ? 0 : s.counts[s.line];
        NSString *cue = mic::ns(ln.cue);
#ifdef FS_TEXT_CONTROL   // the host test's control: a word given too little room must be caught
        line(@"A WORD WITH TOO LITTLE ROOM", CGPointMake(18, 96), sans(13, true), rgb(kDim), 60, -1);
#endif
        const bool words = [cue containsString:@" "];   // "PALM MUTE E" wraps; a note's name is one big word
        if (words) wrapped(cue, CGRectMake(18, 88, 204, 78), sans(30, true), rgb(kInk)); else line(cue, CGPointMake(18, 112), sans(46, true), rgb(kInk), 204, -1);
        const CGFloat under = words ? 172 : 142;
        wrapped(mic::ns(ln.where), CGRectMake(18, under, 204, 74), sans(20, true), rgb(0xD6D9E0));
        NSString *loud = s.loud == 0 ? @"PLAY SOFT" : s.loud == 1 ? @"PLAY MEDIUM" : s.loud == 2 ? @"PLAY HARD" : @"PLAY IT ANY WAY";
        const Kind kind = _list.info[s.line].kind;   // a palm mute, a chk, a body hit or a noise does not ring
        const bool rings = kind == Kind::Note || kind == Kind::Harmonic;
        // "take 1 of 5" is held together (no-break spaces), so a narrow line never leaves "5." alone
        if (count >= ln.takes)   // a full line he clicked: nothing to play here, and the pill says NOT RECORDING
            wrapped([NSString stringWithFormat:@"Line %d has its %d plucks. REDO LINE records it again.", s.line + 1, ln.takes], CGRectMake(18, under + 84, 204, 84), sans(15, true), rgb(kInk));
        else wrapped([NSString stringWithFormat:rings ? @"%@, take\u00A0%d\u00A0of\u00A0%d. Let each one ring out." : @"%@, take\u00A0%d\u00A0of\u00A0%d.", loud, std::min(count + 1, ln.takes), ln.takes], CGRectMake(18, under + 84, 204, 84), sans(15, true), rgb(kDim));
    } else if (s.ready && finishBig) {   // the big ALL DONE is on the neck; here, only what to do next
        // not the frame's words again: what comes after
        wrapped(s.unsaved ? @"After that, Frost Sampler on an instrument channel plays them."
                : @"Play it with Frost Sampler on an instrument channel: it finds this instrument by its name.",
                CGRectMake(18, 96, 204, 150), sans(18, true), rgb(0xD6D9E0));
    } else if (s.ready) {
        // how many lines are left, on two lines ("18 LINES" / "LEFT") so it stays big in the 204 pt column
        if (owed) { line([NSString stringWithFormat:@"%d LINE%s", owed, owed == 1 ? "" : "S"], CGPointMake(18, 106), sans(34, true), rgb(kInk), 204, -1);
                    line(@"LEFT", CGPointMake(18, 144), sans(34, true), rgb(kInk), 204, -1); }
        else line(@"THE END", CGPointMake(18, 112), sans(34, true), rgb(kInk), 204, -1);
        const int first = [self firstOwed];
        NSString *owes = owed && first >= 0
            ? [NSString stringWithFormat:@"Past the last line, and they still need plucks. NEXT goes to the first: line %d, %@.", first + 1, mic::ns(_list.lines[first].cue)]
            : @"The list is past its last line. BACK, or click a line.";
        wrapped(owes, CGRectMake(18, owed ? 172 : 142, 204, 170), sans(15, true), rgb(kDim));
    } else wrapped(@"Waiting for FL to start this plugin.", CGRectMake(18, 100, 204, 80), sans(15, true), rgb(kDim));

    // ---- the neck: a ring on the string and fret
    {
        const CGRect n = neck(); fillRound(n, 4, rgb(kNeck));
        const int strings = _strings, at = haveLine ? s.line : -1;
        const int st = at >= 0 && at < (int)_pos.size() ? _pos[at].first : -1, fr = at >= 0 && at < (int)_pos.size() ? _pos[at].second : -1;
        _markKind = @"none"; _markX = _wireX = _gapX = _pegX = -1; _xs = 0;
        if (s.leftover.size()) {   // the left-over card stands here (drawn below): nothing of the neck under its words
        } else if (finishBig) {   // his pick 2026-11-27 ("Big finish"): a checkered-flag frame, a big tick and ALL DONE
            // whole 16 pt squares only: the frame is 40 x 18 of them (640 x 288), centred where the neck was, so no edge
            // ends in a sliver of a square
            [rgb(kBg) setFill]; NSRectFill(n);
            // the pop: how far in it is (1 = over, the still frame exactly)
            const double age = _popT > 0 ? CACurrentMediaTime() - _popT : kPopS;
            const bool popping = age < kPopS;
            [NSGraphicsContext saveGraphicsState]; [NSBezierPath clipRect:n];
            const CGFloat sq = 16, fw = std::floor(n.size.width / (2 * sq)) * 2 * sq, fh = std::floor(n.size.height / (2 * sq)) * 2 * sq;
            const CGRect f = CGRectMake(std::round(CGRectGetMidX(n) - fw / 2), std::round(CGRectGetMidY(n) - fh / 2), fw, fh);
            const CGRect inner = CGRectInset(f, sq, sq);
            const CGRect tick = CGRectMake(inner.origin.x + 36, CGRectGetMidY(inner) - 50, 100, 100);
            const CGPoint mid = CGPointMake(CGRectGetMidX(f), CGRectGetMidY(f)), tc = CGPointMake(CGRectGetMidX(tick), CGRectGetMidY(tick));
            [NSGraphicsContext saveGraphicsState];   // the frame springs in from 80% (0 to 0.45 s)
            if (popping) scaleAbout(mid, (CGFloat)(0.8 + 0.2 * outBack(clamp01(age / 0.45))));
            checker(f, sq); [rgb(kNeck) setFill]; NSRectFill(inner);
            [NSGraphicsContext restoreGraphicsState];
            if (popping) {   // two white rings ripple out from the tick, inside the frame, and thin and fade (0 to 0.72 s): they pass the
                             // words while those are still fading in, so nothing sits inside a letter (squares did, round 1)
                [NSGraphicsContext saveGraphicsState]; [NSBezierPath clipRect:inner];
                for (int k = 0; k < 2; k++) {
                    const double p = clamp01((age - 0.12 * k) / 0.6);
                    if (p <= 0 || p >= 1) continue;
                    const double g = outCubic(p);
                    const CGRect ring = CGRectInset(tick, -(CGFloat)(10 + 520 * g), -(CGFloat)(6 + 58 * g));
                    NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:ring xRadius:16 yRadius:16];
                    o.lineWidth = (CGFloat)(1.5 + 7 * (1 - p)); [[rgb(0xFFFFFF) colorWithAlphaComponent:(CGFloat)((1 - p) * (k ? 0.55 : 0.9))] setStroke]; [o stroke];
                }
                [NSGraphicsContext restoreGraphicsState];
            }
            [NSGraphicsContext saveGraphicsState];   // the tick pops: 0 to a little over full size and back (0.12 to 0.52 s)
            const double tk = popping ? outBack(clamp01((age - 0.12) / 0.4)) : 1;
            if (tk > 0.01) { if (popping) scaleAbout(tc, (CGFloat)tk); fillRound(tick, 12, rgb(0xFFFFFF)); mark(tick, true, rgb(kBg), 11); }
            [NSGraphicsContext restoreGraphicsState];
            const CGFloat tx = CGRectGetMaxX(tick) + 32, tw = CGRectGetMaxX(inner) - 28 - tx;
            [NSGraphicsContext saveGraphicsState];   // the words grow in from their left edge and fade up (0.22 to 0.6 s)
            const double tw0 = popping ? clamp01((age - 0.22) / 0.38) : 1;
            if (popping) { scaleAbout(CGPointMake(tx, CGRectGetMidY(inner)), (CGFloat)(0.7 + 0.3 * outBack(tw0))); CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext, (CGFloat)tw0); }
            const int got = std::min(s.plucksWanted, s.plucksCounted + s.plucksHave);
            line(@"ALL DONE", CGPointMake(tx, inner.origin.y + 64), sans(64, true), rgb(kInk), tw, -1);
            line([mic::ns(s.instrument) uppercaseString], CGPointMake(tx, inner.origin.y + 122), sans(24, true), rgb(0xD6D9E0), tw, -1);
            const bool askSave = s.unsaved && s.saving != 1;
            wrapped(s.saving == 1 ? [NSString stringWithFormat:@"Saving %d new plucks…", s.plucksCounted]
                    : askSave ? [NSString stringWithFormat:@"%d new pluck%s recorded, not saved yet.", s.plucksCounted, s.plucksCounted == 1 ? "" : "s"]
                    : [NSString stringWithFormat:@"All %d plucks are saved in its folder.", got],
                    CGRectMake(tx, inner.origin.y + 142, tw, askSave ? 34 : 76), sans(19, true), rgb(kDim));
            if (askSave) {   // his pick named PLAY IT as part of the finish: a big one here, the same press as the bar's
                _bigPlay = CGRectMake(tx, inner.origin.y + 186, std::min<CGFloat>(tw, 280), 50);
                fillRound(_bigPlay, 8, rgb(0xFFFFFF));
                line(@"PLAY IT", CGPointMake(CGRectGetMidX(_bigPlay), CGRectGetMidY(_bigPlay)), sans(20, true), rgb(kBg), _bigPlay.size.width - 24, 0);
            }
            [NSGraphicsContext restoreGraphicsState];
            [NSGraphicsContext restoreGraphicsState];   // the neck's clip
            _markKind = @"finish";
        } else if (strings > 0) {
            const CGFloat x0 = n.origin.x + 70, x1 = CGRectGetMaxX(n) - 26, top = n.origin.y + 62, gap = (n.size.height - 124) / std::max(1, strings - 1);
            auto fretX = [&](int f) { return x0 + (x1 - x0) * (1 - std::pow(2.0, -f / 12.0)) / (1 - std::pow(2.0, -20 / 12.0)); };
            // as he sees his own neck: the lowest string at the bottom, and a banjo's short 5th string under its 4th
            auto row = [&](int k) { return _short < 0 ? k : k == _short ? 0 : k < _short ? k + 1 : k; };
            auto yOf = [&](int k) { return top + gap * (strings - 1 - row(k)); };
            [rgb(0x2A2014) setFill]; NSRectFill(CGRectMake(x0, top - 12, x1 - x0, gap * (strings - 1) + 24));
            for (int f = 0; f <= 20; f++) { [rgb(f == 0 ? 0xE8EAF0 : 0x8A90A0) setFill]; NSRectFill(CGRectMake(fretX(f) - (f == 0 ? 2.5 : 1), top - 12, f == 0 ? 5 : 2, gap * (strings - 1) + 24)); }
            // the dots players find frets by: a banjo's are at 10, not 9; centred across the LONG strings, so with a banjo's
            // four they sit between strings, never on one (a dot on a string reads as a second place to press)
            const std::vector<int> dots = _short >= 0 ? std::vector<int>{3, 5, 7, 10, 12, 15, 17, 19} : std::vector<int>{3, 5, 7, 9, 12, 15, 17, 19};
            const int longs = _short >= 0 ? strings - 1 : strings;
            for (int f : dots) {
                [rgb(0x8A90A0) setFill]; const CGFloat cx = (fretX(f - 1) + fretX(f)) / 2, cy = top + gap * (longs - 1) / 2.0;
                if (f == 12) { [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(cx - 4, cy - gap - 4, 8, 8)] fill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(cx - 4, cy + gap - 4, 8, 8)] fill]; }
                else [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(cx - 4, cy - 4, 8, 8)] fill];
                line([NSString stringWithFormat:@"%d", f], CGPointMake(cx, top + gap * (strings - 1) + 30), mono(13, false), rgb(kDim), 30, 0);
            }
            for (int k = 0; k < strings; k++) {   // a short string starts at its own nut, the 5th fret
                const CGFloat y = yOf(k), w = k == st ? 4 : 1.5, from = k == _short ? fretX(5) : x0 - 44;
                [rgb(k == st ? 0xFFFFFF : 0x9AA0AE) setFill]; NSRectFill(CGRectMake(from, y - w / 2, x1 - from, w));
                if (k == _short) { [rgb(0xE8EAF0) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(from - 6, y - 6, 12, 12)] fill]; }
            }
            // a muted sound played on the strings (a palm mute, a chk; not a body hit): an X at the nut on each muted
            // string, as a chord chart marks one (his pick 2026-11-27). A palm mute names its string; a chk mutes them all.
            const bool muted = haveLine && _list.info[at].kind == Kind::Muted && strcmp(_list.lines[at].section, "BODY HITS");
            if (muted) {
                const CGFloat xx = x0 - 24;
                for (int k = 0; k < strings; k++) {
                    if (st >= 0 && k != st) continue;
                    if (k == _short) continue;   // a banjo's short string has no nut here (no banjo list mutes yet)
                    const CGFloat y = yOf(k), r = 11;
                    NSBezierPath *x = [NSBezierPath bezierPath]; x.lineCapStyle = NSLineCapStyleRound;
                    [x moveToPoint:NSMakePoint(xx - r, y - r)]; [x lineToPoint:NSMakePoint(xx + r, y + r)];
                    [x moveToPoint:NSMakePoint(xx + r, y - r)]; [x lineToPoint:NSMakePoint(xx - r, y + r)];
                    x.lineWidth = 9; [rgb(0x000000) setStroke]; [x stroke]; x.lineWidth = 5; [rgb(0xFFFFFF) setStroke]; [x stroke];
                    _xs++;
                }
                _markKind = @"x"; _markX = xx;
                line(st >= 0 ? @"X = THE MUTED STRING" : @"X = MUTED STRINGS, ALL OF THEM", CGPointMake(n.origin.x + 16, n.origin.y + 22), sans(15, true), rgb(kInk), 400, -1);
            } else if (st >= 0) {
                const int open = st == _short ? 5 : 0;   // the short string's "open" is at its peg, the 5th fret
                const bool touch = haveLine && _list.info[at].kind == Kind::Harmonic;
                // a fretted note: a ring between the wires, where the finger presses. A harmonic: a diamond right OVER the
                // wire, where the finger only touches (told apart by shape, and by the words above the neck)
                const CGFloat rx = fr <= open ? (st == _short ? fretX(5) : x0 - 24) : touch ? fretX(fr) : (fretX(fr - 1) + fretX(fr)) / 2, ry = yOf(st);
                NSBezierPath *ring;
                if (touch) { ring = [NSBezierPath bezierPath]; [ring moveToPoint:NSMakePoint(rx, ry - 19)]; [ring lineToPoint:NSMakePoint(rx + 19, ry)]; [ring lineToPoint:NSMakePoint(rx, ry + 19)]; [ring lineToPoint:NSMakePoint(rx - 19, ry)]; [ring closePath]; ring.lineJoinStyle = NSLineJoinStyleMiter; }
                else ring = [NSBezierPath bezierPathWithOvalInRect:CGRectMake(rx - 15, ry - 15, 30, 30)];
                ring.lineWidth = 9; [rgb(0x000000) setStroke]; [ring stroke]; ring.lineWidth = 5; [rgb(0xFFFFFF) setStroke]; [ring stroke];
                _markKind = touch ? @"diamond" : @"ring"; _markX = rx; _wireX = fr > 0 ? fretX(fr) : -1; _gapX = fr > 0 ? (fretX(fr - 1) + fretX(fr)) / 2 : -1;
                _pegX = _short >= 0 ? fretX(5) : -1;
                line(touch ? [NSString stringWithFormat:@"TOUCH OVER FRET %d", fr] : fr == 0 ? @"OPEN STRING" : [NSString stringWithFormat:@"FRET %d", fr], CGPointMake(n.origin.x + 16, n.origin.y + 22), sans(15, true), rgb(kInk), 300, -1);
            } else if (haveLine) {   // a line with no fret: what kind of sound, once (the cue and where are on the left)
                const Kind k = _list.info[at].kind;
                // the section first: a body hit is filed as a muted sound, but it is not played on the strings
                line(!strcmp(_list.lines[at].section, "BODY HITS") ? @"ON THE BODY, NOT THE STRINGS" : k == Kind::Noise ? @"A NOISE, NOT A NOTE" : @"NO FRET FOR THIS ONE",
                     CGPointMake(n.origin.x + 16, n.origin.y + 22), sans(15, true), rgb(kInk), 400, -1);
            }
        } else if (haveLine) {
            line(mic::ns(_list.lines[s.line].cue), CGPointMake(CGRectGetMidX(n), CGRectGetMidY(n) - 26), sans(40, true), rgb(kInk), n.size.width - 60, 0);
            line(mic::ns(_list.lines[s.line].where), CGPointMake(CGRectGetMidX(n), CGRectGetMidY(n) + 30), sans(18, false), rgb(kDim), n.size.width - 80, 0);
        }
    }

    // ---- a take FL lost: a card over the neck until he answers (KEEP IT / NOT NOW), then what was kept (OK)
    if (s.leftover.size()) {
        const CGRect n = neck(), c = CGRectInset(n, 0, 0);
        fillRound(c, 8, rgb(kBg)); strokeRound(CGRectInset(c, 1.5, 1.5), 8, rgb(0xFFFFFF), 3);
        const bool asking = s.leftovers > 0;
        line(asking ? @"FOUND: A TAKE FL LOST" : @"KEPT", CGPointMake(c.origin.x + 24, c.origin.y + 36), sans(26, true), rgb(kInk), c.size.width - 48, -1);
        wrapped(mic::ns(s.leftover), CGRectMake(c.origin.x + 24, c.origin.y + 62, c.size.width - 48, 150), sans(17, true), rgb(0xD6D9E0));
        const CGFloat by = CGRectGetMaxY(c) - 70;
        if (asking) {
            _keep = CGRectMake(c.origin.x + 24, by, 180, 46); _notNow = CGRectMake(c.origin.x + 220, by, 150, 46);
            fillRound(_keep, 8, rgb(0xFFFFFF)); line(@"KEEP IT", CGPointMake(CGRectGetMidX(_keep), CGRectGetMidY(_keep)), sans(18, true), rgb(kBg), 160, 0);
            strokeRound(CGRectInset(_notNow, 1, 1), 8, rgb(0x8A90A0), 2); line(@"NOT NOW", CGPointMake(CGRectGetMidX(_notNow), CGRectGetMidY(_notNow)), sans(16, true), rgb(kInk), 130, 0);
            wrapped(@"NOT NOW leaves it where it is: the next Frost Sampler Mic asks again.", CGRectMake(c.origin.x + 24, by - 40, c.size.width - 48, 30), sans(15, false), rgb(kDim));
        } else {
            _notNow = CGRectMake(c.origin.x + 24, by, 120, 46);
            fillRound(_notNow, 8, rgb(0xFFFFFF)); line(@"OK", CGPointMake(CGRectGetMidX(_notNow), CGRectGetMidY(_notNow)), sans(18, true), rgb(kBg), 100, 0);
        }
        _markKind = @"leftover";
    }

    // ---- a box a pluck
    if (haveLine) {
        const boothsheet::Line &ln = _list.lines[s.line];
        const int n = ln.takes, count = std::min(n, s.counts.empty() ? 0 : s.counts[s.line]);
        const bool thirds = ln.dynamics && n % 3 == 0 && n <= 9;
        const CGFloat room = 500, size = std::min<CGFloat>(40, (room - (thirds ? 56 : 0)) / n - 8);
        const int per = thirds ? n / 3 : n;                                        // boxes under one word
        const CGFloat group = std::max<CGFloat>((size + 8) * per, thirds ? 74 : 0);   // a group is at least as wide as its word
        for (int t = 0; t < n; t++) {
            const CGFloat gx = 18 + (thirds ? (t / per) * (group + 16) : 0), x = gx + (t % per) * (size + 8);
            if (t % per == 0) line(!thirds ? (n == 1 ? @"TAKE" : @"TAKES") : t == 0 ? @"SOFT" : t == per ? @"MEDIUM" : @"HARD", CGPointMake(gx, 528), sans(13, true), rgb(kDim), std::max<CGFloat>(group, 74), -1);
            const CGRect b = CGRectMake(x, 542, size, size);
            if (t < count) { fillRound(b, 6, rgb(0xFFFFFF)); mark(b, true, rgb(kBg), std::max<CGFloat>(2.5, size / 9)); }
            else if (t == count) { NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:CGRectInset(b, 1.5, 1.5) xRadius:6 yRadius:6]; CGFloat d[2] = {6, 5}; [p setLineDash:d count:2 phase:0]; p.lineWidth = 3; [rgb(0xFFFFFF) setStroke]; [p stroke]; }
            else strokeRound(CGRectInset(b, 1, 1), 6, rgb(kEdge), 2);
        }
    }
    // ---- the last two things it said
    {
        // where each line comes from: 0 a pluck's words, 1 the window's reply to a click, 2 the recorder's own note, 3 a save's
        NSString *words[2] = {mic::ns(s.said[0]), mic::ns(s.said[1])}; int kind[2] = {s.saidKind[0], s.saidKind[1]}, from[2] = {0, 0};
        if (_note.length && CACurrentMediaTime() - _noteT < 5) { words[1] = words[0]; kind[1] = kind[0]; from[1] = from[0]; words[0] = _note; kind[0] = 3; from[0] = 1; }
        else if (s.note.size() && (s.full || CACurrentMediaTime() - _recNoteT < 10)) {   // the recorder's own words, for 10 s (a full take: until it is not)
            words[1] = words[0]; kind[1] = kind[0]; from[1] = from[0]; words[0] = mic::ns(s.note); kind[0] = has(s.note, "another") || has(s.note, "did not make") || s.full ? 2 : 3; from[0] = has(s.note, "carries on") ? 2 : 1;
        }
        else if (s.saving && s.saveWords.size()) { words[1] = words[0]; kind[1] = kind[0]; from[1] = from[0]; words[0] = mic::ns(s.saveWords); kind[0] = s.saving == 3 ? 2 : s.saving == 2 ? 1 : 3; from[0] = 3; }
        for (int i = 0; i < 2; i++) {
            if (!words[i].length) continue;
            // the finish says the plucks and the save once, in the frame. A reply to a click and any problem are still said here
            if (finishBig && from[i] != 1 && kind[i] != 2) continue;
#ifdef FS_SWALLOW_CONTROL   // the host test's control: round 2's regression (every click's reply hidden on the finish)
            if (finishBig && kind[i] != 2) continue;
#endif
            const CGFloat y = 600 + i * 44; const CGRect b = CGRectMake(18, y, 24, 24);
            if (kind[i] == 1) { fillRound(b, 4, rgb(0xFFFFFF)); mark(b, true, rgb(kBg), 3); }
            else if (kind[i] == 2) { fillRound(b, 4, rgb(kDarkBox)); strokeRound(b, 4, rgb(0x8A90A0), 2); mark(b, false, rgb(0xFFFFFF), 2.5); }
            else { strokeRound(b, 4, rgb(0x8A90A0), 2); [rgb(0xFFFFFF) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectInset(b, 8, 8)] fill]; }
            wrapped(words[i], CGRectMake(52, y - 6, 820, 40), sans(i == 0 ? 17 : 15, true), rgb(i == 0 ? kInk : kDim));
        }
    }
    // ---- the mic's level (not under ALL DONE: nothing is being recorded there, and it only floated in an empty band)
    if (!finishBig) {
        const CGRect bar = CGRectMake(540, 542, 320, 22);
        line(@"MIC LEVEL", CGPointMake(540, 528), sans(13, true), rgb(kDim), 200, -1);
        const CGFloat f = std::min<CGFloat>(1, std::max<CGFloat>(0, (_level + 50) / 50));   // -50 dB at the left, 0 dB (clipping) at the right
        [rgb(kBarFill) setFill]; NSRectFill(CGRectMake(bar.origin.x, bar.origin.y, bar.size.width * f, bar.size.height));
        strokeRound(bar, 4, rgb(kEdge), 2);
        // the line at -6 dB (where the mock-up has it, 88% along): a hard pluck past it is close to clipping, and his
        // 11-23 take did clip there (0.0 dBFS, the body hits)
        [rgb(0xFFFFFF) setFill]; NSRectFill(CGRectMake(bar.origin.x + bar.size.width * (44.0 / 50) - 1.5, bar.origin.y - 3, 3, bar.size.height + 6));
        const bool loudNow = _level > -6;
        NSString *under = !s.ready ? @"" : s.sinceAudio > 1.5 ? @"NO SOUND IS COMING FROM FL (is its audio on?)" : loudNow ? @"TOO LOUD: turn the mic down" : @"Past the line = too loud";
        line(under, CGPointMake(540, 580), sans(13, s.sinceAudio > 1.5 || loudNow), rgb(s.sinceAudio > 1.5 || loudNow ? kInk : kDim), 330, -1);
    }

    // ---- the list (white, a checkerboard strip across its top)
    {
        const CGRect sc = script();
        NSBezierPath *paper = [NSBezierPath bezierPathWithRoundedRect:sc xRadius:6 yRadius:6];
        [NSGraphicsContext saveGraphicsState]; [paper addClip];
        [rgb(kPaper) setFill]; NSRectFill(sc);
        checker(CGRectMake(sc.origin.x, sc.origin.y, sc.size.width, kStrip), 8);
        [NSGraphicsContext restoreGraphicsState];
        int notes = 0, notesDone = 0, lineNotes = 0;
        for (int i = 0; i < _list.size(); i++) if (_list.info[i].kind == Kind::Note) { notes++; if (i < (int)s.counts.size() && s.counts[i] >= _list.lines[i].takes) notesDone++; if (i <= s.line) lineNotes++; }
        line(@"SCRIPT", CGPointMake(sc.origin.x + 14, sc.origin.y + kStrip + 22), mono(14, true), rgb(kPaperInk), 90, -1);
        int linesDone = 0; for (int i = 0; i < _list.size(); i++) if (i < (int)s.counts.size() && s.counts[i] >= _list.lines[i].takes) linesDone++;
        line(s.ready && !haveLine ? [NSString stringWithFormat:@"%d of %d done", linesDone, _list.size()] : notes == _list.size() ? [NSString stringWithFormat:@"%d of %d notes", std::min(lineNotes, notes), notes] : [NSString stringWithFormat:@"%d of %d lines", std::min(s.line + 1, _list.size()), _list.size()],
             CGPointMake(CGRectGetMaxX(sc) - 14, sc.origin.y + kStrip + 22), mono(13, false), rgb(kPaperDim), 170, 1);
        [rgb(kPaperInk) setFill]; NSRectFill(CGRectMake(sc.origin.x + 14, sc.origin.y + kStrip + 40, sc.size.width - 28, 2));

        const CGRect body = [self listBody];
        const CGFloat all = [self rowTop:_list.size()], most = std::max<CGFloat>(0, all - body.size.height);
        if (!_userScrolled && s.ready) _scroll = [self rowTop:std::min(s.line, std::max(0, _list.size() - 1))] - body.size.height / 3;
        _scroll = std::min(most, std::max<CGFloat>(0, _scroll));
        _shown = [self snapped:_scroll];
        [NSGraphicsContext saveGraphicsState]; [NSBezierPath clipRect:body];
        CGFloat y = body.origin.y - _shown; const char *sec = ""; _lonelyHeads = 0;
        for (int i = 0; i < _list.size(); i++) {
            const boothsheet::Line &ln = _list.lines[i];
            bool headDrawn = false;
            if (strcmp(sec, ln.section)) {
                sec = ln.section;
                // a heading only with its first row whole under it: never a heading alone at the bottom
                headDrawn = y >= body.origin.y - 0.5 && y + kHeadH + [self rowHeight:i] <= CGRectGetMaxY(body) + 0.5;
                if (headDrawn) line(mic::ns(sec), CGPointMake(sc.origin.x + 14, y + kHeadH - 11), mono(13, true), rgb(kPaperDim), sc.size.width - 28, -1);
                y += kHeadH;
            }
            const CGFloat rowH = [self rowHeight:i];
            const bool rowDrawn = y >= body.origin.y - 0.5 && y + rowH <= CGRectGetMaxY(body) + 0.5;
            if (headDrawn && !rowDrawn) _lonelyHeads++;
            if (rowDrawn) {   // whole rows only: none cut at an edge
                const int count = i < (int)s.counts.size() ? s.counts[i] : 0; const bool done = count >= ln.takes, cur = haveLine && i == s.line;
                const CGRect row = CGRectMake(sc.origin.x + 10, y, sc.size.width - 20, rowH);
                if (cur) { fillRound(CGRectInset(row, 1, 2), 4, rgb(kPaperCur)); strokeRound(CGRectInset(row, 1.5, 2.5), 4, rgb(kPaperInk), 3); }
                else { [rgb(kPaperRule) setFill]; NSRectFill(CGRectMake(row.origin.x + 4, CGRectGetMaxY(row) - 1, row.size.width - 8, 1)); }
                if (cur) { NSBezierPath *a = [NSBezierPath bezierPath]; [a moveToPoint:NSMakePoint(row.origin.x + 8, y + 13)]; [a lineToPoint:NSMakePoint(row.origin.x + 16, y + 18)]; [a lineToPoint:NSMakePoint(row.origin.x + 8, y + 23)]; [a closePath]; [rgb(kPaperInk) setFill]; [a fill]; }
                NSColor *ink = rgb(done && !cur ? kPaperDone : kPaperInk), *sub = rgb(done && !cur ? kPaperDone : kPaperDim);
                line([NSString stringWithFormat:@"%02d", i + 1], CGPointMake(row.origin.x + 20, y + 18), mono(13, false), sub, 26, -1);
                const CGFloat tx = row.origin.x + 54, tw = row.size.width - 54 - 70;
                NSString *cue = mic::ns(ln.cue);
                line(cue, CGPointMake(tx, y + 15), sans(15, true), ink, tw, -1);
                if (done && !cur) { const CGFloat w = std::min(tw, [cue sizeWithAttributes:@{NSFontAttributeName: sans(15, true)}].width); [ink setFill]; NSRectFill(CGRectMake(tx, y + 15, w, 1.5)); }
                if (rowH > kRowH) wrapped([self whereOf:i], CGRectMake(tx, y + 24, row.size.width - 54 - 10, 36), sans(13, false), sub);
                else line([self whereOf:i], CGPointMake(tx, y + 33), sans(13, false), sub, row.size.width - 54 - 10, -1);
                NSString *tally = count ? [NSString stringWithFormat:@"%d/%d", count, ln.takes] : [NSString stringWithFormat:@"%d", ln.takes];
                line(tally, CGPointMake(CGRectGetMaxX(row) - (done ? 26 : 8), y + 15), mono(13, true), sub, 44, 1);
                if (done) mark(CGRectMake(CGRectGetMaxX(row) - 24, y + 6, 18, 18), true, sub, 2);
            }
            y += rowH;
        }
        [NSGraphicsContext restoreGraphicsState];
    }

    // ---- the buttons and how far along
    [rgb(kRule) setFill]; NSRectFill(CGRectMake(0, 696, kW, 1));
    for (const Btn &b : kButtons) {
        const bool white = b.white && s.unsaved && s.saving != 1 && CGRectIsEmpty(_bigPlay);   // one white PLAY IT at a time
        // a button that can do nothing now is drawn dark (by lightness, never by hue): its words grey, its edge faint
        const bool dead = [self deadButton:b.press];
        if (white) fillRound(b.r, 8, rgb(0xFFFFFF)); else strokeRound(CGRectInset(b.r, 1, 1), 8, rgb(dead ? 0x22252D : b.white ? 0x8A90A0 : 0x3A3F4B), 2);
        line([NSString stringWithUTF8String:b.word], CGPointMake(CGRectGetMidX(b.r), CGRectGetMidY(b.r)), sans(14, true), rgb(white ? kBg : dead ? 0x6A707E : kInk), b.r.size.width - 16, 0);
    }
    if (s.ready) {
        const double per = s.plucksCounted >= 5 && s.seconds > 0 ? s.seconds / s.plucksCounted : 7.0;   // seconds a counted pluck, so far (7 until five are in)
        const int have = s.plucksCounted + s.plucksHave;   // this sitting's and the folder's
        const int left = std::max(0, s.plucksWanted - have), minutes = (int)std::ceil(left * per / 60.0);
        line([NSString stringWithFormat:@"%d of %d plucks", have, s.plucksWanted], CGPointMake(1182, 714), sans(16, true), rgb(kInk), 270, 1);
        line(left == 0 ? @"nothing left to record" : s.rateChanged ? @"waiting for START OVER" : s.full ? (s.fullWhy == 2 ? @"the disk is nearly full" : @"this take is full") : [NSString stringWithFormat:@"about %d minute%s left", minutes, minutes == 1 ? "" : "s"], CGPointMake(1182, 734), sans(13, false), rgb(kDim), 270, 1);
        fillRound(CGRectMake(922, 746, 260, 8), 4, rgb(kDarkBox));
        if (s.plucksWanted > 0) fillRound(CGRectMake(922, 746, std::max<CGFloat>(8, 260.0 * have / s.plucksWanted), 8), 4, rgb(0xFFFFFF));
    }
    inkEndPass();
}

// ---------------------------------------------------------------- the mouse
- (void)say:(NSString *)w { _note = w; _noteT = CACurrentMediaTime(); [self setNeedsDisplay:YES]; }
- (void)mouseDown:(NSEvent *)e {
    using namespace mic;
    const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_rename) [self endRename:YES];
    if (!CGRectIsEmpty(_keep) && CGRectContainsPoint(_keep, p)) { [self press:Button::KeepLeftover arg:0]; return; }
    if (!CGRectIsEmpty(_notNow) && CGRectContainsPoint(_notNow, p)) { [self press:Button::LeaveLeftover arg:0]; return; }
    if (CGRectContainsPoint(pill(), p)) { if (_s.paused) [self press:Button::Resume arg:0]; else if (_s.keeping) [self press:Button::Pause arg:0]; else [self say:[self finishBig] ? @"Every line has its plucks, so it is not recording. Click a line, then REDO LINE, to record it again." : @"Nothing is owed here, so it is not recording. Click a line that needs plucks, or REDO LINE, to start again."]; return; }
    if (CGRectContainsPoint(nameBox(), p)) { [self beginRename]; return; }
    if (CGRectContainsPoint(listBox(), p)) {
        if (_s.plucksCounted > 0) { [self say:@"START OVER first: another list would throw this sitting's plucks away."]; return; }
        const std::vector<NoteList> all = allLists(); size_t at = 0;
        for (size_t i = 0; i < all.size(); i++) if (all[i].id == _s.listId) at = i;
        const std::string next = all[(at + 1) % all.size()].id;
        [self recorder:^(Recorder *r) { r->chooseList(next); }];
        return;
    }
    if (!CGRectIsEmpty(_bigPlay) && CGRectContainsPoint(_bigPlay, p)) { [self press:Button::Save arg:0]; return; }
    for (const Btn &b : kButtons) if (CGRectContainsPoint(b.r, p)) {
        const bool past = _s.ready && (_s.finished || _s.line >= _list.size());
        if (b.press == Button::Save && [self deadButton:b.press]) [self say:@"Everything is saved already. Play it with Frost Sampler on an instrument channel."];
        else if (b.press == Button::Undo && [self deadButton:b.press]) [self say:@"Nothing to take back: no pluck was counted this sitting."];
        else if (b.press == Button::PlusTake && !past && [self deadButton:b.press]) [self say:@"This line has all its plucks: nothing to add. REDO LINE records it again."];
        else if ((b.press == Button::PlusTake || b.press == Button::RedoLine) && past) [self say:@"The list is past its last line: there is no line for that. BACK, or click a line."];
        else if (b.press == Button::Next && past) {
            const int first = [self firstOwed];
            if (first >= 0) [self press:Button::GoTo arg:first];
            else [self say:@"Every line has its plucks: there is no next line."];
        } else if (b.press == Button::StartOver) {   // twice within a second: it throws the whole take away
            const double now = CACurrentMediaTime();
            if (e.clickCount >= 2 || now - _startOverT < 1.0) { [self press:Button::StartOver arg:0]; _startOverT = 0; [self say:@"Started over: nothing is kept."]; }
            else { _startOverT = now; [self say:@"Click START OVER twice to throw the whole take away."]; }
        } else if (b.press == Button::Save && _s.plucksCounted == 0) [self say:@"Nothing is counted yet, so there is nothing to play."];
        else [self press:b.press arg:0];
        return;
    }
    const CGRect body = [self listBody];
    if (CGRectContainsPoint(body, p)) {
        const CGFloat at = p.y - body.origin.y + _shown;
        for (int i = 0; i < _list.size(); i++) { const CGFloat top = [self rowTop:i]; if (at >= top && at < top + [self rowHeight:i]) { [self press:Button::GoTo arg:i]; return; } }
    }
}
- (void)scrollWheel:(NSEvent *)e {
    const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (!CGRectContainsPoint(mic::script(), p)) return;
    _scroll -= e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 1 : 12);
    _userScrolled = true; _userScrollT = CACurrentMediaTime();
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- the instrument's name
- (void)beginRename {
    _rename = [[NSTextField alloc] initWithFrame:CGRectInset(mic::nameBox(), 2, 4)];
    _rename.stringValue = mic::ns(_s.instrument); _rename.font = mic::sans(15, true); _rename.delegate = self;
    _rename.bezeled = YES; _rename.focusRingType = NSFocusRingTypeNone;
    [self addSubview:_rename]; [self.window makeFirstResponder:_rename];
}
- (void)endRename:(BOOL)keep {
    NSTextField *f = _rename; _rename = nil;
    if (!f) return;
    const std::string name = folderName(f.stringValue.UTF8String ?: "");
    [f removeFromSuperview];
    if (keep && !name.empty()) [self recorder:^(Recorder *r) { r->rename(name); }];
    else if (keep) [self say:@"A name needs letters in it."];
    [self.window makeFirstResponder:self];
}
- (void)controlTextDidEndEditing:(NSNotification *)n { if (_rename) [self endRename:YES]; }
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Sampler Mic"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
