// FROST TRAP's window. Top: the title and the song controls. Left: the styles and their rhythms. Middle: the chosen
// rhythm drawn as a grid (a row per drum, the 808's notes as bars), the playhead riding it while FL plays, and the drag
// SEND TO FL button (it asks MIDI or WAVEFORM, lists each instrument to drag out by itself, and SENDS ALL to the
// playlist, a track per instrument: src/flp_send.hpp). Bottom: a strip per drum (click its name to hear it; TUNE, DECAY, LEVEL,
// PAN, DRIVE; its SOUND box: ◀ ▶ step through the drum's made-in-code sounds and then FL Studio's own samples of that
// drum, the name opens a menu of all of them, and you can drop your own file on it). Above the grid: the rhythm's best
// tempo beside your song's. Behind it all, the picture in the bundle's Resources/background.jpg.
// Colour-blind safe: nothing is told apart by hue alone -- on/off and loud/soft are lightness, size and shape.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "../src/trap_player.hpp"
#include "trap_params.h"
#include "host_window.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../src/flp_send.hpp"
#include <vector>
#include <string>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

static const CGFloat W = 1200, H = 780;
static NSColor *ink() { return [NSColor colorWithWhite:0.02 alpha:1]; }
static NSColor *gold() { return [NSColor colorWithRed:1.0 green:0.84 blue:0.38 alpha:1]; }
static NSColor *lean() { return [NSColor colorWithRed:0.78 green:0.55 blue:1.0 alpha:1]; }   // the purple drank -- never the only cue
static NSColor *cream() { return [NSColor colorWithWhite:0.96 alpha:1]; }

// lettering: a fill over a heavy ink outline, so words read on a busy picture
static void letter(NSString *s, NSPoint p, CGFloat size, NSColor *fill, BOOL centre = NO, NSString *font = @"Impact") {
    NSFont *f = [NSFont fontWithName:font size:size] ?: [NSFont boldSystemFontOfSize:size];
    NSDictionary *outline = @{NSFontAttributeName: f, NSForegroundColorAttributeName: ink(), NSStrokeColorAttributeName: ink(), NSStrokeWidthAttributeName: @(size > 30 ? 7 : 10)};
    NSDictionary *fillA = @{NSFontAttributeName: f, NSForegroundColorAttributeName: fill};
    NSSize sz = [s sizeWithAttributes:fillA];
    if (centre) p.x -= sz.width / 2;
    [s drawAtPoint:NSMakePoint(p.x + 2, p.y + 2) withAttributes:outline];       // the hard drop
    [s drawAtPoint:p withAttributes:outline];
    [s drawAtPoint:p withAttributes:fillA];
}
static void panel(NSRect r, CGFloat alpha = 0.62) {
    [[NSColor colorWithWhite:0 alpha:alpha] set];
    [[NSBezierPath bezierPathWithRoundedRect:r xRadius:8 yRadius:8] fill];
}

// ---------------------------------------------------------------- FL Studio's own drum samples, sorted by drum
// Read once from ~/Music/Frost Trap/FL Drums: FL's two drum packs as plain WAVs, made by tools/convert_fl_drums.mjs
// (most of FL's own files are Ogg-in-wav or WavPack, which macOS cannot open). Layout: <pack>/<folder>/<name>.wav.
static NSString *flDrumsFolder() {
    NSString *d = [NSHomeDirectory() stringByAppendingPathComponent:@"Music/Frost Trap/FL Drums"];
    BOOL dir = NO; return [[NSFileManager defaultManager] fileExistsAtPath:d isDirectory:&dir] && dir ? d : nil;
}
static const std::vector<std::string> &flSamples(int lane) {
    static std::vector<std::string> lists[kTrapNumDrums]; static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSString *root = flDrumsFolder(); if (!root) return;
        NSDirectoryEnumerator *en = [[NSFileManager defaultManager] enumeratorAtPath:root]; NSString *rel;
        NSMutableArray *files = [NSMutableArray array];
        while ((rel = [en nextObject])) { NSString *x = rel.pathExtension.lowercaseString; if ([@[@"wav", @"flac", @"aif", @"aiff"] containsObject:x]) [files addObject:rel]; }
        [files sortUsingSelector:@selector(localizedStandardCompare:)];
        for (NSString *r in files) {
            if (r.pathComponents.count < 3) continue;
            NSString *folder = [r.pathComponents[1] lowercaseString], *n = [r.lastPathComponent.stringByDeletingPathExtension lowercaseString];
            auto has = [&](NSString *w) { return [n containsString:w]; };
            bool clap = has(@"clap") || [folder isEqual:@"claps"], rim = has(@"rim") || has(@"wood hit") || has(@"clav") || [folder isEqual:@"rims"],
                 shake = has(@"shak") || has(@"egg") || has(@"cabasa") || has(@"tamb") || [folder isEqual:@"shakers"];
            bool open = has(@" oh") || has(@"open");
            std::string full = [[root stringByAppendingPathComponent:r] fileSystemRepresentation];
            auto add = [&](int l) { lists[l].push_back(full); };
            if ([folder isEqual:@"kicks"]) add(trap::kKick);
            if ([folder isEqual:@"snares"] && !rim && !clap) add(trap::kSnare);
            if (clap) { add(trap::kClap); add(trap::kSnap); }
            if (rim) add(trap::kRim);
            if ([folder isEqual:@"hats"] || [folder isEqual:@"hi hats"]) add(open ? trap::kOpenHat : trap::kHat);
            if ([folder isEqual:@"percussion"] && !clap && !rim && !shake) add(trap::kCowbell);
            if ([folder isEqual:@"cymbals"]) add(has(@"ride") ? trap::kRide : trap::kCrash);
            if ([folder isEqual:@"toms"]) { add(trap::kTomLo); add(trap::kTomHi); }
            if (shake) add(trap::kShaker);
        }
    });
    return lists[lane];
}
static NSString *soundName(const std::string &path) { return [[NSString stringWithUTF8String:path.c_str()] lastPathComponent].stringByDeletingPathExtension; }

@interface FrostTrapView_1 : NSView <NSDraggingSource> {
    AudioUnit au; NSTimer *timer; NSImage *bg;
    int style, scroll, drag, dragLane; NSPoint down; float downValue;
    TrapState st; std::string samplePath[kTrapNumDrums]; TrapRecordInfo rec;            // ivars start zeroed
    BOOL sendOpen; int sendMode; NSString *sendStatus, *sendDir; NSTimer *sendTimer; NSDate *sendT0; std::string sendToken; int sendTries;
}
- (instancetype)initWithAU:(AudioUnit)u;
- (void)auGone:(AudioUnit)u;
@end

static NSHashTable *liveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
static void trapViewsAUGone(void *u) {          // the plugin is going: its windows stop their timers and stop calling it
    void (^stop)(void) = ^{ for (FrostTrapView_1 *v in liveViews().allObjects) [v auGone:(AudioUnit)u]; };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}

@implementation FrostTrapView_1
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (instancetype)initWithAU:(AudioUnit)u {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    au = u; drag = -1; dragLane = -1; memset(&st, 0, sizeof st);
    NSBundle *b = [NSBundle bundleWithIdentifier:@"com.frostmilano.frosttrap"];
    NSString *bgPath = [b pathForResource:@"background" ofType:@"jpg"];
    if (bgPath) bg = [[NSImage alloc] initWithContentsOfFile:bgPath];
    style = 0; int p = (int)[self param:tpPattern];
    for (int s = 0; s < kTrapNumStyles; s++) if (!strcmp(kTrapStyles[s], kTrapPatterns[p].style)) style = s;
    [self readSamples];
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
    [liveViews() addObject:self];
    frost::live::onGone(trapViewsAUGone);          // the plugin's destructor tells these windows (FrostSuite/kit/live_au.hpp)
    [self startTimer];
    return self;
}
- (void)startTimer {
    if (timer || !au) return;
    timer = [NSTimer timerWithTimeInterval:1.0 / 30 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
}
- (void)stopTimers { [timer invalidate]; timer = nil; [sendTimer invalidate]; sendTimer = nil; }
- (void)auGone:(AudioUnit)u { if (u == au) { [self stopTimers]; au = nullptr; } }
- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) [self stopTimers]; }
- (void)viewDidMoveToWindow {
    if (!self.window) return;
    [self startTimer];
    __weak NSView *weak = self;   // FL places its frame just after it adds the picture
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (void)tick {
    AudioUnit u = au;
    if (!frost::live::with(u, [&] { UInt32 sz = sizeof st; AudioUnitGetProperty(u, kTrapProperty_State, kAudioUnitScope_Global, 0, &st, &sz);
                                    sz = sizeof rec; if (AudioUnitGetProperty(u, kTrapProperty_Record, kAudioUnitScope_Global, 0, &rec, &sz)) rec = {}; })) { [self auGone:u]; return; }
    [self setNeedsDisplay:YES];
}
- (float)param:(int)i { AudioUnitParameterValue v = 0; AudioUnitGetParameter(au, i, kAudioUnitScope_Global, 0, &v); return v; }
// the rhythm is one taken from a record, the record has this drum (or the 808: lane k808), and its "from record" switch is on
- (BOOL)hasRecord:(int)l { return l == trap::k808 ? rec.bass != 0 : (rec.laneMask >> l & 1) != 0; }
- (BOOL)fromRecord:(int)l { return [self hasRecord:l] && [self param:l == trap::k808 ? tpRecord808 : tpRecordBase + l] > 0.5f; }
- (NSString *)recordName { int p = std::max(0, std::min(kTrapNumPatterns - 1, (int)lround([self param:tpPattern]))); return [[NSString stringWithUTF8String:kTrapPatterns[p].name] uppercaseString]; }
- (void)set:(int)i to:(float)v {
    TrapParamSpec s = trapParamSpec(i); v = std::max(s.min, std::min(s.max, v));
    AudioUnitParameter p = {au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
    AUParameterSet(nullptr, (__bridge void *)self, &p, v, 0);          // tells FL too, so it can record the move
}
- (void)readSamples {
    for (int l = 0; l < kTrapNumDrums; l++) { TrapSampleSlot s{}; s.lane = l; UInt32 sz = sizeof s;
        samplePath[l] = AudioUnitGetProperty(au, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &s, &sz) == noErr ? s.path : ""; }
}
- (BOOL)setSample:(int)lane path:(NSString *)path {
    TrapSampleSlot s{}; s.lane = lane; snprintf(s.path, sizeof s.path, "%s", path.length ? path.fileSystemRepresentation : "");   // "" = back to the made sound
    OSStatus e = AudioUnitSetProperty(au, kTrapProperty_Sample, kAudioUnitScope_Global, 0, &s, sizeof s);
    [self readSamples]; [self setNeedsDisplay:YES]; return e == noErr;
}

// ---------------------------------------------------------------- layout
static NSRect headRect() { return NSMakeRect(12, 10, W - 24, 70); }
static NSRect styleRect(int i) { return NSMakeRect(16, 92 + i * 33, 118, 29); }
static const int kRowsShown = 13;
static NSRect patRect(int row) { return NSMakeRect(142, 92 + row * 27.5, 250, 25); }
static NSRect gridRect() { return NSMakeRect(404, 120, W - 420, 326); }
static NSRect sendBtn() { return NSMakeRect(404, 456, 378, 34); }
// the SEND TO FL panel, over the rhythm: MIDI or WAVEFORM, each instrument to drag by itself, SEND ALL, DRAG ALL, CLOSE
static NSRect sendPanel() { return NSMakeRect(398, 86, W - 408, 412); }
static NSRect modeRect(int m) { return NSMakeRect(414 + m * 386, 128, 376, 76); }
static NSRect partRect(int i) { return NSMakeRect(414 + (i % 6) * 128, 238 + (i / 6) * 38, 122, 32); }
static NSRect sendAllRect() { return NSMakeRect(414, 386, 420, 46); }
static NSRect dragAllRect() { return NSMakeRect(844, 386, 170, 46); }
static NSRect closeRect() { return NSMakeRect(1024, 386, 152, 46); }
// what gets its own track: every instrument the rhythm plays, the two hats together (a closed hat cuts off an open
// one, and on two tracks the open hat would ring on), the 808 last
struct SendGroup { std::string name; unsigned mask; };
static std::vector<SendGroup> sendGroups(int pat) {
    auto used = trap::lanesUsed(pat); std::vector<SendGroup> g; unsigned hats = 0;
    for (int l : used) if (l == trap::kHat || l == trap::kOpenHat) hats |= 1u << l;
    for (int l : used) {
        if (l == trap::kHat || l == trap::kOpenHat) { if (hats) { g.push_back({hats == (1u << trap::kOpenHat) ? "OPEN HAT" : "HATS", hats}); hats = 0; } continue; }
        g.push_back({kTrapLaneNames[l], 1u << l});
    }
    return g;
}
// the 808 row beside the chips: its pad (click to hear it), the sound ◀ name ▶, and its LEVEL
static NSRect b808Pad() { return NSMakeRect(792, 456, 56, 34); }
static NSRect b808Prev() { return NSMakeRect(854, 456, 26, 34); }
static NSRect b808Name() { return NSMakeRect(882, 456, 170, 34); }
static NSRect b808Next() { return NSMakeRect(1054, 456, 26, 34); }
static NSRect b808Level() { return NSMakeRect(1086, 460, 102, 26); }
static NSRect stripRect(int l) { return NSMakeRect(12 + l * 90.5, 504, 86, 266); }
static NSRect padRect(int l) { NSRect r = stripRect(l); return NSMakeRect(r.origin.x + 4, r.origin.y + 4, r.size.width - 8, 40); }
static NSRect sliderRect(int l, int w) { NSRect r = stripRect(l); return NSMakeRect(r.origin.x + 5, r.origin.y + 54 + w * 33, r.size.width - 10, 26); }
static NSRect sampleRect(int l) { NSRect r = stripRect(l); return NSMakeRect(r.origin.x + 4, r.origin.y + r.size.height - 40, r.size.width - 8, 36); }
// the SOUND box's three parts: ◀, the name (opens the menu), ▶
static NSRect soundPrev(int l) { NSRect r = sampleRect(l); return NSMakeRect(r.origin.x, r.origin.y, 17, r.size.height); }
static NSRect soundNext(int l) { NSRect r = sampleRect(l); return NSMakeRect(NSMaxX(r) - 17, r.origin.y, 17, r.size.height); }
static NSRect soundNameRect(int l) { NSRect r = sampleRect(l); return NSMakeRect(r.origin.x + 17, r.origin.y, r.size.width - 34, r.size.height); }
// the head's controls: PLAY, KEY -, KEY +, SWING, MASTER, DRIVE
static NSRect headCtl(int i) {
    static const CGFloat x[] = {430, 590, 700, 760, 900, 1040};
    static const CGFloat w[] = {150, 40, 40, 130, 130, 130};
    return NSMakeRect(x[i], 30, w[i], 32);
}
- (std::vector<int>)patternsOfStyle {
    std::vector<int> v; for (int i = 0; i < kTrapNumPatterns; i++) if (!strcmp(kTrapPatterns[i].style, kTrapStyles[style])) v.push_back(i); return v;
}

// ---------------------------------------------------------------- drawing
- (void)drawSlider:(NSRect)r label:(NSString *)label value:(float)v min:(float)lo max:(float)hi text:(NSString *)text {
    [[NSColor colorWithWhite:0 alpha:0.75] set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:5 yRadius:5] fill];
    CGFloat f = (v - lo) / (hi - lo);
    if (lo < 0) {                                                      // a centred value (tune, pan) fills from the middle
        CGFloat mid = r.origin.x + r.size.width * (-lo / (hi - lo)), at = r.origin.x + r.size.width * f;
        [[NSColor colorWithWhite:0.42 alpha:0.95] set]; NSRectFill(NSMakeRect(std::min(mid, at), r.origin.y + 2, std::max(2.0, std::fabs(at - mid)), r.size.height - 4));
    } else { [[NSColor colorWithWhite:0.42 alpha:0.95] set]; NSRectFill(NSMakeRect(r.origin.x + 2, r.origin.y + 2, (r.size.width - 4) * f, r.size.height - 4)); }
    [gold() set]; NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:r xRadius:5 yRadius:5]; o.lineWidth = 1.5; [o stroke];
    letter(label, NSMakePoint(r.origin.x + 4, r.origin.y + 4), 12, cream());
    NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:12] ?: [NSFont boldSystemFontOfSize:12]};
    CGFloat tw = [text sizeWithAttributes:a].width; letter(text, NSMakePoint(NSMaxX(r) - tw - 5, r.origin.y + 4), 12, gold());
}

- (void)drawRect:(NSRect)dirty {
    // the picture, or a dark room until there is one
    if (bg) [bg drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    else {
        NSGradient *g = [[NSGradient alloc] initWithColorsAndLocations:[NSColor colorWithRed:0.16 green:0.05 blue:0.22 alpha:1], 0.0,
                         [NSColor colorWithRed:0.05 green:0.02 blue:0.06 alpha:1], 0.6, [NSColor colorWithRed:0.18 green:0.12 blue:0.02 alpha:1], 1.0, nil];
        [g drawInRect:self.bounds angle:90];
    }
    // ---- head
    panel(headRect(), 0.55);
    letter(@"FROST TRAP", NSMakePoint(28, 14), 50, gold());
    letter(@"TRAP DRUM MACHINE · 808 BY FROST 808 · SEND TO FL: MIDI OR WAVEFORM, A TRACK PER INSTRUMENT", NSMakePoint(30, 64), 11, cream());
    BOOL play = [self param:tpPlay] >= 0.5f;
    NSRect pr = headCtl(0);
    [(play ? gold() : [NSColor colorWithWhite:0.15 alpha:0.9]) set]; [[NSBezierPath bezierPathWithRoundedRect:pr xRadius:6 yRadius:6] fill];
    [gold() set]; NSBezierPath *pb = [NSBezierPath bezierPathWithRoundedRect:pr xRadius:6 yRadius:6]; pb.lineWidth = 2; [pb stroke];
    if (!play) letter(@"■ SONG OFF", NSMakePoint(NSMidX(pr), pr.origin.y + 6), 16, cream(), YES);
    if (play) { NSString *t = @"▶ PLAYS WITH SONG"; NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:16] ?: [NSFont boldSystemFontOfSize:16], NSForegroundColorAttributeName: ink()};
        CGFloat tw = [t sizeWithAttributes:a].width; [t drawAtPoint:NSMakePoint(NSMidX(pr) - tw / 2, pr.origin.y + 6) withAttributes:a]; }
    int key = (int)[self param:tpKey];
    letter(@"808 KEY", NSMakePoint(632, 12), 12, cream(), YES);
    for (int i = 1; i <= 2; i++) { NSRect r = headCtl(i); panel(r, 0.8); [gold() set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:6 yRadius:6] stroke];
        letter(i == 1 ? @"◀" : @"▶", NSMakePoint(NSMidX(r), r.origin.y + 6), 16, cream(), YES); }
    letter([NSString stringWithUTF8String:kTrapKeyNames[key]], NSMakePoint(660, 32), 24, gold(), YES);
    [self drawSlider:headCtl(3) label:@"SWING" value:[self param:tpSwing] min:0 max:1 text:[NSString stringWithFormat:@"%d%%", (int)lround([self param:tpSwing] * 100)]];
    [self drawSlider:headCtl(4) label:@"MASTER" value:[self param:tpMaster] min:0 max:1 text:[NSString stringWithFormat:@"%d%%", (int)lround([self param:tpMaster] * 100)]];
    [self drawSlider:headCtl(5) label:@"KIT DRIVE" value:[self param:tpDrive] min:0 max:1 text:[NSString stringWithFormat:@"%d%%", (int)lround([self param:tpDrive] * 100)]];

    // ---- styles and their rhythms
    panel(NSMakeRect(10, 86, 388, 412), 0.55);
    int cur = (int)[self param:tpPattern];
    for (int s = 0; s < kTrapNumStyles; s++) {
        NSRect r = styleRect(s); BOOL on = s == style;
        [(on ? gold() : [NSColor colorWithWhite:0.08 alpha:0.85]) set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:5 yRadius:5] fill];
        if (!strcmp(kTrapStyles[s], kTrapPatterns[cur].style) && !on) { [gold() set]; NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 1, 1) xRadius:5 yRadius:5]; b.lineWidth = 2; [b stroke]; }
        NSString *t = [NSString stringWithUTF8String:kTrapStyles[s]];
        if (on) { NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:14] ?: [NSFont boldSystemFontOfSize:14], NSForegroundColorAttributeName: ink()}; [t drawAtPoint:NSMakePoint(r.origin.x + 8, r.origin.y + 6) withAttributes:a]; }
        else letter(t, NSMakePoint(r.origin.x + 8, r.origin.y + 6), 14, cream());
    }
    auto list = [self patternsOfStyle];
    scroll = std::max(0, std::min(scroll, (int)list.size() - kRowsShown));
    for (int row = 0; row < kRowsShown && row + scroll < (int)list.size(); row++) {
        int i = list[row + scroll]; NSRect r = patRect(row); BOOL on = i == cur;
        if (on) { [cream() set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:4 yRadius:4] fill]; }
        NSString *t = [NSString stringWithFormat:@"%s", kTrapPatterns[i].name];
        NSString *bpm = [NSString stringWithFormat:@"%.0f%s", kTrapPatterns[i].bpm, trap::patternHas808(i) ? " +808" : ""];
        if (on) { NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:14] ?: [NSFont boldSystemFontOfSize:14], NSForegroundColorAttributeName: ink()};
            [[@"▶ " stringByAppendingString:t] drawAtPoint:NSMakePoint(r.origin.x + 6, r.origin.y + 4) withAttributes:a]; [bpm drawAtPoint:NSMakePoint(NSMaxX(r) - 66, r.origin.y + 4) withAttributes:a]; }
        else { letter(t, NSMakePoint(r.origin.x + 6, r.origin.y + 4), 14, cream()); letter(bpm, NSMakePoint(NSMaxX(r) - 66, r.origin.y + 4), 12, gold()); }
    }
    if ((int)list.size() > kRowsShown) letter([NSString stringWithFormat:@"%d-%d of %d · scroll", scroll + 1, std::min((int)list.size(), scroll + kRowsShown), (int)list.size()], NSMakePoint(150, 452), 11, gold());

    // ---- the rhythm, drawn
    const TrapPattern &P = kTrapPatterns[cur];
    panel(NSMakeRect(398, 86, W - 408, 412), 0.6);
    letter([NSString stringWithFormat:@"%s", P.name], NSMakePoint(410, 90), 22, gold());
    { // the rhythm's best tempo, beside your song's (a tick or a cross, not a colour)
      NSString *best = [NSString stringWithFormat:@"%d BAR%s · BEST AT %.0f BPM", P.bars, P.bars > 1 ? "S" : "", P.bpm];
      NSString *song = st.bpm > 20 ? (fabs(st.bpm - P.bpm) < 0.5 ? [NSString stringWithFormat:@"✓ YOUR SONG IS %.0f", st.bpm]
                                                                 : [NSString stringWithFormat:@"✕ YOUR SONG IS %.0f", st.bpm]) : @"";
      NSDictionary *fb = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:17] ?: [NSFont boldSystemFontOfSize:17]};
      NSDictionary *fs = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:13] ?: [NSFont boldSystemFontOfSize:13]};
      CGFloat ws = song.length ? [song sizeWithAttributes:fs].width + 14 : 0, wb = [best sizeWithAttributes:fb].width;
      if (song.length) letter(song, NSMakePoint(W - 16 - ws + 14, 97), 13, cream());
      letter(best, NSMakePoint(W - 16 - ws - wb, 93), 17, gold()); }
    NSRect g = gridRect(); int rows = kTrapNumLanes; CGFloat rh = g.size.height / rows, labelW = 74, gx = g.origin.x + labelW, gw = g.size.width - labelW;
    double beats = P.bars * 4.0;
    for (int r = 0; r < rows; r++) {
        CGFloat y = g.origin.y + r * rh;
        [[NSColor colorWithWhite:r % 2 ? 0.10 : 0.16 alpha:0.8] set]; NSRectFill(NSMakeRect(gx, y, gw, rh - 1));
        letter([NSString stringWithUTF8String:kTrapLaneNames[r]], NSMakePoint(g.origin.x, y + rh / 2 - 7), 11, r == trap::k808 ? gold() : cream());
    }
    for (int b = 0; b <= (int)(beats * 4); b++) {                       // sixteenths, beats, bars: three weights of line
        CGFloat x = gx + gw * b / (beats * 4);
        [[NSColor colorWithWhite:b % 16 == 0 ? 0.9 : b % 4 == 0 ? 0.5 : 0.25 alpha:b % 16 == 0 ? 0.9 : 0.5] set];
        NSRectFill(NSMakeRect(x, g.origin.y, b % 16 == 0 ? 2 : 1, g.size.height));
    }
    double swing = [self param:tpSwing];
    for (int i = 0; i < P.count; i++) {
        const TrapEvent &e = kTrapEvents[P.first + i];
        CGFloat x = gx + gw * trap::eventBeat(e, swing) / beats, y = g.origin.y + e.lane * rh;
        if (e.lane == trap::k808) {                                       // the 808: a bar as long as the note, higher when higher
            CGFloat w = std::max(4.0, gw * (e.len / 96.0) / beats), yy = y + rh - 6 - (std::max(-5, std::min(12, (int)e.pitch)) + 5) * (rh - 12) / 17.0;
            [gold() set]; NSRectFill(NSMakeRect(x, yy - 3, w - 1, 6)); [ink() set]; NSFrameRect(NSMakeRect(x, yy - 3, w - 1, 6));
            continue;
        }
        CGFloat s = 3 + (rh - 6) * (e.vel / 127.0);                        // louder = bigger and brighter
        CGFloat yy = y + (rh - s) / 2 + (e.pitch < 0 ? std::min<CGFloat>(rh / 2 - 2, -e.pitch * 0.4) : 0);   // a slid hat sits lower
        [[NSColor colorWithWhite:0.45 + 0.55 * e.vel / 127.0 alpha:1] set];
        NSRect hr = NSMakeRect(x, yy, std::max<CGFloat>(3, s * 0.8), s);
        NSRectFill(hr); [ink() set]; NSFrameRect(hr);
    }
    if (st.playing) {                                                     // the playhead
        double at = fmod(st.beat, beats); if (at < 0) at += beats;
        CGFloat x = gx + gw * at / beats;
        [cream() set]; NSRectFill(NSMakeRect(x - 1, g.origin.y - 6, 3, g.size.height + 12));
        [ink() set]; NSFrameRect(NSMakeRect(x - 2, g.origin.y - 6, 5, g.size.height + 12));
    }
    // ---- SEND TO FL
    { NSRect r = sendBtn();
      [gold() set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:17 yRadius:17] fill];
      [ink() set]; NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 1, 1) xRadius:16 yRadius:16]; o.lineWidth = 2; [o stroke];
      [self ink:sendOpen ? @"▼ SEND TO FL · MIDI OR WAVEFORM" : @"▶ SEND TO FL · MIDI OR WAVEFORM" centre:NSMakePoint(NSMidX(r), r.origin.y + 8) size:15]; }
    { // the 808: pad (lights while it sounds, white when loud: brightness, not colour), sound, level
      NSRect p = b808Pad(); float m = std::min(1.0f, st.meter808 * 2.5f);
      [[NSColor colorWithWhite:0.12 + 0.75 * m alpha:0.95] set]; [[NSBezierPath bezierPathWithRoundedRect:p xRadius:6 yRadius:6] fill];
      [gold() set]; NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:p xRadius:6 yRadius:6]; o.lineWidth = 2; [o stroke];
      letter(@"808", NSMakePoint(NSMidX(p), p.origin.y + 7), 16, m > 0.5 ? ink() : gold(), YES);
      for (NSRect r : {b808Prev(), b808Next()}) { panel(r, 0.8); [gold() set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:6 yRadius:6] stroke]; }
      letter(@"◀", NSMakePoint(NSMidX(b808Prev()), 463), 14, cream(), YES); letter(@"▶", NSMakePoint(NSMidX(b808Next()), 463), 14, cream(), YES);
      NSRect nr = b808Name(); panel(nr, 0.8); [gold() set]; [[NSBezierPath bezierPathWithRoundedRect:nr xRadius:6 yRadius:6] stroke];
      int b = std::max(0, std::min(f808::kNumPresets - 1, (int)lround([self param:tp808Sound])));
      if ([self fromRecord:trap::k808]) { NSString *rn = [self recordName]; if (rn.length > 18) rn = [[rn substringToIndex:17] stringByAppendingString:@"…"];
          letter(rn, NSMakePoint(NSMidX(nr), nr.origin.y + 1), 10, cream(), YES); letter(@"THE RECORD'S 808", NSMakePoint(NSMidX(nr), nr.origin.y + 13), 15, gold(), YES); }
      else { letter([NSString stringWithUTF8String:f808::kGroupNames[f808::kPresets[b].group]], NSMakePoint(NSMidX(nr), nr.origin.y + 1), 10, cream(), YES);
      letter([NSString stringWithUTF8String:f808::kPresets[b].name], NSMakePoint(NSMidX(nr), nr.origin.y + 13), 15, gold(), YES); }
      [self drawSlider:b808Level() label:@"808 LEVEL" value:[self param:tp808Level] min:0 max:1 text:[NSString stringWithFormat:@"%d", (int)lround([self param:tp808Level] * 100)]]; }

    // ---- the drum strips
    static NSString *wn[kTrapLaneParams] = {@"TUNE", @"DECAY", @"LEVEL", @"PAN", @"DRIVE"};
    for (int l = 0; l < kTrapNumDrums; l++) {
        NSRect r = stripRect(l); panel(r, 0.62);
        NSRect p = padRect(l); float m = std::min(1.0f, st.meters[l] * 2.5f);
        [[NSColor colorWithWhite:0.12 + 0.75 * m alpha:0.95] set]; [[NSBezierPath bezierPathWithRoundedRect:p xRadius:6 yRadius:6] fill];
        [gold() set]; NSBezierPath *pb2 = [NSBezierPath bezierPathWithRoundedRect:p xRadius:6 yRadius:6]; pb2.lineWidth = 2; [pb2 stroke];
        letter([NSString stringWithUTF8String:kTrapLaneNames[l]], NSMakePoint(NSMidX(p), p.origin.y + 11), 14, m > 0.5 ? ink() : cream(), YES);
        for (int w = 0; w < kTrapLaneParams; w++) {
            int id = laneParam(l, w); float v = [self param:id]; TrapParamSpec s = trapParamSpec(id);
            NSString *t = w == tlTune ? [NSString stringWithFormat:@"%+d", (int)lround(v)] : w == tlDecay ? [NSString stringWithFormat:@"x%.1f", v]
                        : w == tlPan ? (fabs(v - 0.5) < 0.02 ? @"C" : [NSString stringWithFormat:@"%@%d", v < 0.5 ? @"L" : @"R", (int)lround(fabs(v - 0.5) * 200)]) : [NSString stringWithFormat:@"%d", (int)lround(v * 100)];
            [self drawSlider:sliderRect(l, w) label:wn[w] value:(w == tlPan ? v - 0.5f : w == tlDecay ? (float)log2(v) : v)
                         min:(w == tlPan ? -0.5f : w == tlDecay ? -2.0f : s.min) max:(w == tlPan ? 0.5f : w == tlDecay ? 2.0f : s.max) text:t];
        }
        NSRect sr = sampleRect(l); BOOL fromRec = [self fromRecord:l], has = !fromRec && !samplePath[l].empty();
        panel(sr, 0.85);
        NSBezierPath *sb = [NSBezierPath bezierPathWithRoundedRect:sr xRadius:5 yRadius:5]; sb.lineWidth = 1.5;
        if (has) { CGFloat dash[] = {4, 3}; [sb setLineDash:dash count:2 phase:0]; }          // a sample: a dashed frame
        [gold() set]; [sb stroke];
        letter(@"◀", NSMakePoint(NSMidX(soundPrev(l)), sr.origin.y + 10), 11, cream(), YES); letter(@"▶", NSMakePoint(NSMidX(soundNext(l)), sr.origin.y + 10), 11, cream(), YES);
        NSRect nr = soundNameRect(l);
        NSString *name, *sub;
        if (fromRec) { name = @"RECORD"; sub = [self recordName]; if (sub.length > 16) sub = [[sub substringToIndex:15] stringByAppendingString:@"…"]; }
        else if (has) { name = soundName(samplePath[l]); if (name.length > 9) name = [[name substringToIndex:8] stringByAppendingString:@"…"];
                   bool fl = std::find(flSamples(l).begin(), flSamples(l).end(), samplePath[l]) != flSamples(l).end(); sub = fl ? @"FL SAMPLE" : @"YOUR FILE"; }
        else { name = [NSString stringWithUTF8String:trap::kDrumTypes[l].names[std::max(0, std::min(trap::kDrumTypes[l].n - 1, (int)lround([self param:tpTypeBase + l])))]]; sub = @"MADE"; }
        NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:has ? 11 : 14] ?: [NSFont boldSystemFontOfSize:12], NSForegroundColorAttributeName: gold()};
        CGFloat tw = [name sizeWithAttributes:a].width; [name drawAtPoint:NSMakePoint(NSMidX(nr) - tw / 2, sr.origin.y + (has ? 4 : 2)) withAttributes:a];
        NSDictionary *a2 = @{NSFontAttributeName: [NSFont boldSystemFontOfSize:8], NSForegroundColorAttributeName: cream()};
        tw = [sub sizeWithAttributes:a2].width; [sub drawAtPoint:NSMakePoint(NSMidX(nr) - tw / 2, sr.origin.y + 22) withAttributes:a2];
    }
    if (sendOpen) [self drawSend];
}
// dark words on a gold button
- (void)ink:(NSString *)t centre:(NSPoint)p size:(CGFloat)size {
    NSDictionary *a = @{NSFontAttributeName: [NSFont fontWithName:@"Impact" size:size] ?: [NSFont boldSystemFontOfSize:size], NSForegroundColorAttributeName: ink()};
    CGFloat tw = [t sizeWithAttributes:a].width; [t drawAtPoint:NSMakePoint(p.x - tw / 2, p.y) withAttributes:a];
}
- (void)button:(NSRect)r lit:(BOOL)lit text:(NSString *)t size:(CGFloat)size {
    [(lit ? gold() : [NSColor colorWithWhite:0.08 alpha:0.95]) set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:8 yRadius:8] fill];
    [(lit ? ink() : gold()) set]; NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 1, 1) xRadius:8 yRadius:8]; o.lineWidth = 2; [o stroke];
    if (lit) [self ink:t centre:NSMakePoint(NSMidX(r), NSMidY(r) - size * 0.62) size:size];
    else letter(t, NSMakePoint(NSMidX(r), NSMidY(r) - size * 0.62), size, cream(), YES);
}
- (void)drawSend {
    int cur = (int)[self param:tpPattern]; const TrapPattern &P = kTrapPatterns[cur];
    NSRect pr = sendPanel(); panel(pr, 1.0); panel(pr, 0.99);     // solid: nothing of the grid shows through
    [gold() set]; NSBezierPath *ob = [NSBezierPath bezierPathWithRoundedRect:pr xRadius:8 yRadius:8]; ob.lineWidth = 2; [ob stroke];
    letter([NSString stringWithFormat:@"PUT %s IN FL AS…", P.name], NSMakePoint(414, 94), 22, gold());
    // the question: MIDI or WAVEFORM (the chosen one: lit, a tick, a heavy frame; the other: dark, a ring)
    NSString *big[2] = {@"MIDI", @"WAVEFORM"};
    NSString *sub[2] = {@"NOTES YOU CAN CHANGE · A FROST TRAP PER INSTRUMENT", @"THE SOUND ITSELF · AN AUDIO CLIP PER INSTRUMENT"};
    for (int m = 0; m < 2; m++) {
        NSRect r = modeRect(m); BOOL on = sendMode == m;
        [(on ? gold() : [NSColor colorWithWhite:0.08 alpha:0.95]) set]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:8 yRadius:8] fill];
        [(on ? ink() : gold()) set]; NSBezierPath *o = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, on ? 2 : 1, on ? 2 : 1) xRadius:8 yRadius:8]; o.lineWidth = on ? 4 : 1.5; [o stroke];
        NSString *t = [NSString stringWithFormat:@"%@ %@", on ? @"✓" : @"○", big[m]];
        if (on) { [self ink:t centre:NSMakePoint(NSMidX(r), r.origin.y + 8) size:28];
            [self ink:sub[m] centre:NSMakePoint(NSMidX(r), r.origin.y + 50) size:12]; }
        else { letter(t, NSMakePoint(NSMidX(r), r.origin.y + 8), 28, cream(), YES); letter(sub[m], NSMakePoint(NSMidX(r), r.origin.y + 50), 12, cream(), YES); }
    }
    letter(sendMode ? @"EACH INSTRUMENT BY ITSELF · DRAG ONE ONTO FL'S PLAYLIST" : @"EACH INSTRUMENT BY ITSELF · DRAG ONE ONTO A FROST TRAP CHANNEL", NSMakePoint(414, 214), 13, cream());
    auto gs = sendGroups(cur);
    for (int i = 0; i < (int)gs.size() && i < 18; i++)
        [self button:partRect(i) lit:YES text:[NSString stringWithFormat:@"%s ⇢", gs[i].name.c_str()] size:13];
    [self button:sendAllRect() lit:YES text:@"▶ SEND ALL TO THE PLAYLIST" size:20];
    [self button:dragAllRect() lit:NO text:@"DRAG ALL ⇢" size:16];
    [self button:closeRect() lit:NO text:@"✕ CLOSE" size:16];
    letter(@"SEND ALL SAVES YOUR SONG, ADDS A TRACK PER INSTRUMENT FROM BAR 1 TO ITS END, AND FL RELOADS IT (A FEW SECONDS, UNDO STARTS OVER).", NSMakePoint(414, 438), 10, cream());
    letter(@"FROST TRAP'S PLAY WITH SONG GOES OFF, SO THE PLAYLIST PLAYS THE BEAT AND IT IS NOT HEARD TWICE.", NSMakePoint(414, 452), 10, cream());
    if (sendStatus.length) letter(sendStatus, NSMakePoint(414, 470), 14, gold());
}

// ---------------------------------------------------------------- mouse
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil]; down = p; drag = -1; dragLane = -1;
    if (sendOpen && NSPointInRect(p, sendPanel())) {
        for (int m = 0; m < 2; m++) if (NSPointInRect(p, modeRect(m))) { sendMode = m; sendStatus = nil; [self setNeedsDisplay:YES]; return; }
        auto gs = sendGroups((int)[self param:tpPattern]);
        for (int i = 0; i < (int)gs.size() && i < 18; i++) if (NSPointInRect(p, partRect(i))) { dragLane = 200 + i; return; }   // a drag begins on mouseDragged
        if (NSPointInRect(p, dragAllRect())) { dragLane = 300; return; }
        if (NSPointInRect(p, sendAllRect())) { [self sendAll]; return; }
        if (NSPointInRect(p, closeRect())) { sendOpen = NO; [self setNeedsDisplay:YES]; return; }
        return;
    }
    if (NSPointInRect(p, sendBtn())) { sendOpen = !sendOpen; sendStatus = nil; sendDir = nil; [self setNeedsDisplay:YES]; return; }
    if (NSPointInRect(p, headCtl(0))) { [self set:tpPlay to:[self param:tpPlay] >= 0.5f ? 0 : 1]; return; }
    if (NSPointInRect(p, headCtl(1))) { [self set:tpKey to:fmodf([self param:tpKey] + 11, 12)]; return; }
    if (NSPointInRect(p, headCtl(2))) { [self set:tpKey to:fmodf([self param:tpKey] + 1, 12)]; return; }
    int heads[3] = {tpSwing, tpMaster, tpDrive};
    for (int i = 0; i < 3; i++) if (NSPointInRect(p, headCtl(3 + i))) { drag = heads[i]; downValue = [self param:drag]; if (e.clickCount == 2) [self set:drag to:trapParamSpec(drag).def]; return; }
    for (int s = 0; s < kTrapNumStyles; s++) if (NSPointInRect(p, styleRect(s))) { style = s; scroll = 0; [self setNeedsDisplay:YES]; return; }
    auto list = [self patternsOfStyle];
    for (int row = 0; row < kRowsShown && row + scroll < (int)list.size(); row++) if (NSPointInRect(p, patRect(row))) { [self set:tpPattern to:list[row + scroll]]; return; }
    if (NSPointInRect(p, b808Pad())) { TrapAudition a{trap::k808, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a); return; }
    if (NSPointInRect(p, b808Prev()) || NSPointInRect(p, b808Next())) {
        int n = f808::kNumPresets, d = NSPointInRect(p, b808Next()) ? 1 : -1;
        if ([self hasRecord:trap::k808]) {                  // places: -1 the record's 808, then the library
            int at = [self fromRecord:trap::k808] ? -1 : (int)lround([self param:tp808Sound]), to = ((at + 1 + d) % (n + 1) + n + 1) % (n + 1) - 1;
            if (to < 0) [self set:tpRecord808 to:1]; else { [self set:tpRecord808 to:0]; [self set:tp808Sound to:(float)to]; } }
        else [self set:tp808Sound to:(float)(((int)lround([self param:tp808Sound]) + d + n) % n)];
        TrapAudition a{trap::k808, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a);   // hear the new one
        return; }
    if (NSPointInRect(p, b808Level())) { drag = tp808Level; downValue = [self param:drag]; if (e.clickCount == 2) [self set:drag to:trapParamSpec(drag).def]; return; }
    for (int l = 0; l < kTrapNumDrums; l++) {
        if (NSPointInRect(p, padRect(l))) { TrapAudition a{l, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a); return; }
        for (int w = 0; w < kTrapLaneParams; w++) if (NSPointInRect(p, sliderRect(l, w))) {
            drag = laneParam(l, w); downValue = [self param:drag]; if (e.clickCount == 2) [self set:drag to:trapParamSpec(drag).def]; return; }
        if (NSPointInRect(p, soundPrev(l))) { [self stepSound:l by:-1]; return; }
        if (NSPointInRect(p, soundNext(l))) { [self stepSound:l by:1]; return; }
        if (NSPointInRect(p, sampleRect(l))) { [self soundMenu:l at:p]; return; }
    }
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (dragLane >= 200) {
        auto gs = sendGroups((int)[self param:tpPattern]); NSMutableArray<NSURL *> *urls = [NSMutableArray array];
        if (dragLane == 300) { for (auto &g : gs) { NSURL *u = [self fileFor:g]; if (u) [urls addObject:u]; } }
        else if (dragLane - 200 < (int)gs.size()) { NSURL *u = [self fileFor:gs[dragLane - 200]]; if (u) [urls addObject:u]; }
        [self dragFiles:urls from:dragLane == 300 ? dragAllRect() : partRect(dragLane - 200) event:e]; dragLane = -1; return; }
    if (drag < 0) return;
    TrapParamSpec s = trapParamSpec(drag);
    BOOL lane = drag >= tpLaneBase && drag < tp808Sound;              // a drum strip's slider (not the 808's)
    BOOL isDecay = lane && (drag - tpLaneBase) % kTrapLaneParams == tlDecay;
    CGFloat width = lane ? 76 : drag == tp808Level ? 102 : 130, dx = (p.x - down.x) / width;
    if (e.modifierFlags & NSEventModifierFlagShift) dx *= 0.2;           // shift: fine
    float v = isDecay ? downValue * powf(2, (float)(dx * 4)) : downValue + (float)dx * (s.max - s.min);
    if (lane && (drag - tpLaneBase) % kTrapLaneParams == tlTune) v = roundf(v);
    [self set:drag to:v];
}
- (void)mouseUp:(NSEvent *)e { drag = -1; dragLane = -1; }
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (p.x > 140 && p.x < 396 && p.y > 90 && p.y < 470) { scroll -= (int)(e.scrollingDeltaY > 0 ? 1 : e.scrollingDeltaY < 0 ? -1 : 0); [self setNeedsDisplay:YES]; }
}

// ---------------------------------------------------------------- SEND TO FL: the files, the drag, the send
- (float)songBpm { int cur = (int)[self param:tpPattern]; return st.bpm > 20 ? st.bpm : kTrapPatterns[cur].bpm; }
- (NSString *)sendFolder {
    if (sendDir) return sendDir;
    int cur = (int)[self param:tpPattern];
    NSDateFormatter *df = [NSDateFormatter new]; df.dateFormat = @"yyyy-MM-dd HH-mm-ss";
    NSString *name = [[NSString stringWithFormat:@"%s %@", kTrapPatterns[cur].name, [df stringFromDate:[NSDate date]]] stringByReplacingOccurrencesOfString:@"/" withString:@"-"];
    sendDir = [[NSHomeDirectory() stringByAppendingPathComponent:@"Music/Frost Trap/Sent"] stringByAppendingPathComponent:name];
    [[NSFileManager defaultManager] createDirectoryAtPath:sendDir withIntermediateDirectories:YES attributes:nil error:nil];
    return sendDir;
}
// one instrument (or the hats) as the chosen kind: MIDI notes (the 808 on channel 2) or its sound bounced to a WAV
- (NSURL *)fileFor:(const SendGroup &)g {
    int cur = (int)[self param:tpPattern]; const TrapPattern &P = kTrapPatterns[cur];
    NSString *base = [[self sendFolder] stringByAppendingPathComponent:[[NSString stringWithFormat:@"%s %s", P.name, g.name.c_str()] stringByReplacingOccurrencesOfString:@"/" withString:@"-"]];
    if (sendMode == 0) {
        int part = g.mask == (1u << trap::k808) ? 1 : (g.mask >> trap::k808 & 1) ? 2 : 0;
        auto bytes = trap::patternMidi(cur, part, (int)[self param:tpKey], [self param:tpSwing], [self songBpm], 1, g.mask);
        NSString *path = [base stringByAppendingPathExtension:@"mid"];
        return [[NSData dataWithBytes:bytes.data() length:bytes.size()] writeToFile:path atomically:YES] ? [NSURL fileURLWithPath:path] : nil;
    }
    TrapBounce b{}; b.laneMask = g.mask; b.bpm = [self songBpm];
    NSString *path = [base stringByAppendingPathExtension:@"wav"]; snprintf(b.path, sizeof b.path, "%s", path.fileSystemRepresentation);
    return AudioUnitSetProperty(au, kTrapProperty_Bounce, kAudioUnitScope_Global, 0, &b, sizeof b) == noErr ? [NSURL fileURLWithPath:path] : nil;
}
- (void)dragFiles:(NSArray<NSURL *> *)urls from:(NSRect)r event:(NSEvent *)e {
    if (!urls.count) { sendStatus = @"✕ THE FILES COULD NOT BE WRITTEN"; [self setNeedsDisplay:YES]; return; }
    NSMutableArray *items = [NSMutableArray array]; int k = 0;
    for (NSURL *u in urls) {
        NSDraggingItem *it = [[NSDraggingItem alloc] initWithPasteboardWriter:u];
        NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(200, 26)];
        [img lockFocusFlipped:YES]; [gold() set]; [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(0, 0, 200, 26) xRadius:13 yRadius:13] fill];
        [u.lastPathComponent drawAtPoint:NSMakePoint(10, 6) withAttributes:@{NSFontAttributeName: [NSFont boldSystemFontOfSize:11], NSForegroundColorAttributeName: ink()}]; [img unlockFocus];
        [it setDraggingFrame:NSMakeRect(r.origin.x, r.origin.y + 28 * k++, 200, 26) contents:img];
        [items addObject:it];
    }
    [self beginDraggingSessionWithItems:items event:e source:self];
}
// FL's own File > Save, found in its menu bar (Frost Trap runs inside FL's process)
static NSMenuItem *flSaveItem() {
    for (NSMenuItem *top in NSApp.mainMenu.itemArray) {
        NSMenu *m = top.submenu; if (!m || [m.title caseInsensitiveCompare:@"File"] != NSOrderedSame) continue;
        for (NSMenuItem *it in m.itemArray) if ([it.title caseInsensitiveCompare:@"Save"] == NSOrderedSame) return it;
    }
    return nil;
}
- (void)sendAll {
    [sendTimer invalidate]; sendTimer = nil;
    int cur = (int)[self param:tpPattern]; auto gs = sendGroups(cur);
    if (gs.empty()) { sendStatus = @"✕ THIS RHYTHM HAS NO INSTRUMENTS"; [self setNeedsDisplay:YES]; return; }
    NSMenuItem *save = flSaveItem();
    if (!save) { sendStatus = @"✕ FL'S FILE > SAVE WAS NOT FOUND · DRAG ALL INSTEAD"; [self setNeedsDisplay:YES]; return; }
    // the marker that finds this Frost Trap in the saved song
    char tok[64]; snprintf(tok, sizeof tok, "FROSTTRAP-SEND-%08X%08X", arc4random(), arc4random()); sendToken = tok;
    TrapSendToken t{}; snprintf(t.token, sizeof t.token, "%s", tok);
    AudioUnitSetProperty(au, kTrapProperty_SendToken, kAudioUnitScope_Global, 0, &t, sizeof t);
    // the playlist plays the beat from now on
    [self set:tpPlay to:0];
    if (sendMode == 1) for (auto &g : gs) if (![self fileFor:g]) { sendStatus = [NSString stringWithFormat:@"✕ %s COULD NOT BE BOUNCED", g.name.c_str()]; [self setNeedsDisplay:YES]; return; }
    sendStatus = @"SAVING YOUR SONG…"; [self display];
    sendT0 = [NSDate dateWithTimeIntervalSinceNow:-2]; sendTries = 0;
    [save.menu performActionForItemAtIndex:[save.menu indexOfItem:save]];
    sendTimer = [NSTimer timerWithTimeInterval:0.25 target:self selector:@selector(sendPoll) userInfo:nil repeats:YES];
    [[NSRunLoop currentRunLoop] addTimer:sendTimer forMode:NSRunLoopCommonModes];
    [self sendPoll];
}
// the song FL just saved: a .flp written since the send began that holds this send's marker
- (NSString *)savedSong {
    NSMutableOrderedSet<NSString *> *cands = [NSMutableOrderedSet orderedSet];
    for (NSWindow *w in NSApp.windows) { NSString *r = w.representedFilename; if ([r.pathExtension.lowercaseString isEqual:@"flp"]) [cands addObject:r]; }
    NSString *root = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/Image-Line/FL Studio/Projects"];
    NSDirectoryEnumerator *en = [[NSFileManager defaultManager] enumeratorAtURL:[NSURL fileURLWithPath:root] includingPropertiesForKeys:@[NSURLContentModificationDateKey] options:NSDirectoryEnumerationSkipsHiddenFiles errorHandler:nil];
    for (NSURL *u in en) {
        if ([u.lastPathComponent isEqual:@"Backup"]) { [en skipDescendants]; continue; }
        if (![u.pathExtension.lowercaseString isEqual:@"flp"]) continue;
        NSDate *m = nil; [u getResourceValue:&m forKey:NSURLContentModificationDateKey error:nil];
        if (m && [m compare:sendT0] != NSOrderedAscending) [cands addObject:u.path];
    }
    NSData *needle = [NSData dataWithBytes:sendToken.data() length:sendToken.size()];
    for (NSString *c in cands) {
        NSDictionary *at = [[NSFileManager defaultManager] attributesOfItemAtPath:c error:nil];
        if (!at || [at.fileModificationDate compare:sendT0] == NSOrderedAscending) continue;
        NSData *d = [NSData dataWithContentsOfFile:c];
        if (d && [d rangeOfData:needle options:0 range:NSMakeRange(0, d.length)].location != NSNotFound) return c;
    }
    return nil;
}
- (void)sendPoll {
    NSString *path = [self savedSong];
    if (path) { [sendTimer invalidate]; sendTimer = nil; [self finishSend:path]; return; }
    if (++sendTries > 60) { [sendTimer invalidate]; sendTimer = nil;
        sendStatus = @"✕ FL DID NOT SAVE THE SONG · SAVE IT ONCE (FILE > SAVE AS), THEN SEND AGAIN"; [self setNeedsDisplay:YES]; }
}
- (void)finishSend:(NSString *)path {
    int cur = (int)[self param:tpPattern]; const TrapPattern &P = kTrapPatterns[cur]; auto gs = sendGroups(cur);
    int key = (int)[self param:tpKey]; double swing = [self param:tpSwing];
    std::vector<flsend::Part> parts;
    for (auto &g : gs) {
        flsend::Part pt; pt.name = g.name + " · FROST TRAP";
        for (int l = 0; l < kTrapNumLanes; l++) if (g.mask >> l & 1) for (auto &n : trap::laneNotes(cur, l, key, swing)) pt.notes.push_back({n.tick, n.len, n.key, n.vel, n.ch});
        std::sort(pt.notes.begin(), pt.notes.end(), [](const flsend::Note &a, const flsend::Note &b) { return a.tick < b.tick; });
        if (sendMode == 1) pt.wav = [[[self sendFolder] stringByAppendingPathComponent:[[NSString stringWithFormat:@"%s %s.wav", P.name, g.name.c_str()] stringByReplacingOccurrencesOfString:@"/" withString:@"-"]] UTF8String];
        parts.push_back(pt);
    }
    NSData *d = [NSData dataWithContentsOfFile:path];
    std::vector<uint8_t> bytes((const uint8_t *)d.bytes, (const uint8_t *)d.bytes + d.length);
    flsend::Result r = flsend::send(bytes, sendToken, sendMode, parts, kTrapPPQ, P.bars);
    if (!r.ok) { sendStatus = [@"✕ " stringByAppendingString:[[NSString stringWithUTF8String:r.error.c_str()] uppercaseString]]; [self setNeedsDisplay:YES]; return; }
    // the song as it was, kept beside it; then the new one, and FL reopens it (FL ignores an open of the song it has, so
    // a copy opens first). The reload ends this window, so it runs in its own process.
    NSString *folder = path.stringByDeletingLastPathComponent, *name = path.lastPathComponent.stringByDeletingPathExtension;
    NSDateFormatter *df = [NSDateFormatter new]; df.dateFormat = @"HH-mm-ss";
    NSString *bdir = [folder stringByAppendingPathComponent:@"Backup"];
    [[NSFileManager defaultManager] createDirectoryAtPath:bdir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *backup = [bdir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@ (before Frost Trap send %@).flp", name, [df stringFromDate:[NSDate date]]]];
    [[NSFileManager defaultManager] copyItemAtPath:path toPath:backup error:nil];
    if (![[NSData dataWithBytes:r.data.data() length:r.data.size()] writeToFile:path atomically:YES]) { sendStatus = @"✕ THE SONG FILE COULD NOT BE WRITTEN"; [self setNeedsDisplay:YES]; return; }
    NSString *temp = [folder stringByAppendingPathComponent:[name stringByAppendingString:@" (reloading).flp"]];
    NSTask *t = [NSTask new]; t.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
    t.arguments = @[@"-c", @"cp \"$1\" \"$2\" && open -g -a \"$3\" \"$2\"; sleep 3; open -g -a \"$3\" \"$1\"; sleep 4; rm -f \"$2\"", @"frost-trap-send", path, temp, NSBundle.mainBundle.bundlePath];
    [t launchAndReturnError:nil];
    sendStatus = [NSString stringWithFormat:@"✓ SENT %d INSTRUMENTS ON TRACKS %d-%d · FL IS RELOADING YOUR SONG", r.tracks, r.firstTrack + 1, r.firstTrack + r.tracks];
    [self setNeedsDisplay:YES];
}
- (NSDragOperation)draggingSession:(NSDraggingSession *)s sourceOperationMaskForDraggingContext:(NSDraggingContext)c { return NSDragOperationCopy; }

// ---------------------------------------------------------------- a drum's SOUND: its made-in-code sounds, then FL's samples
// position in that list: 0..n-1 the made sounds, n.. FL's samples; -1 your own file (not in the list)
- (int)soundIndex:(int)l {
    if (samplePath[l].empty()) return std::max(0, std::min(trap::kDrumTypes[l].n - 1, (int)lround([self param:tpTypeBase + l])));
    const auto &fl = flSamples(l); auto it = std::find(fl.begin(), fl.end(), samplePath[l]);
    return it == fl.end() ? -1 : trap::kDrumTypes[l].n + (int)(it - fl.begin());
}
- (void)chooseSound:(int)l index:(int)i {
    int n = trap::kDrumTypes[l].n;
    [self set:tpRecordBase + l to:0];                       // a sound you choose takes this drum off the record
    if (i < n) { if (!samplePath[l].empty()) [self setSample:l path:@""]; [self set:tpTypeBase + l to:(float)i]; }
    else [self setSample:l path:[NSString stringWithUTF8String:flSamples(l)[i - n].c_str()]];
    TrapAudition a{l, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a);   // hear it
    [self setNeedsDisplay:YES];
}
- (void)useRecord:(int)l {
    [self set:tpRecordBase + l to:1];
    TrapAudition a{l, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a); [self setNeedsDisplay:YES];
}
- (void)stepSound:(int)l by:(int)d {
    int total = trap::kDrumTypes[l].n + (int)flSamples(l).size(), at = [self soundIndex:l];
    if ([self hasRecord:l]) {                              // the record's own drum is the first place in the list
        if ([self fromRecord:l]) { [self chooseSound:l index:d > 0 ? 0 : total - 1]; return; }
        if (at >= 0 && ((d > 0 && at == total - 1) || (d < 0 && at == 0))) { [self useRecord:l]; return; }
    }
    if (at < 0) at = d > 0 ? -1 : 0;                     // from your own file: ▶ goes to the first, ◀ to the last
    [self chooseSound:l index:((at + d) % total + total) % total];
}
- (void)soundMenu:(int)l at:(NSPoint)p {
    NSMenu *m = [[NSMenu alloc] initWithTitle:@""]; m.autoenablesItems = NO; BOOL fromRec = [self fromRecord:l]; int at = fromRec ? -2 : [self soundIndex:l];
    if ([self hasRecord:l]) {
        NSMenuItem *r = [m addItemWithTitle:[NSString stringWithFormat:@"From the record: %@", [self recordName]] action:@selector(menuRecord:) keyEquivalent:@""];
        r.target = self; r.tag = l; if (fromRec) r.state = NSControlStateValueOn; [m addItem:[NSMenuItem separatorItem]]; }
    NSMenuItem *h = [m addItemWithTitle:[NSString stringWithFormat:@"%s, MADE IN CODE", kTrapLaneNames[l]] action:nil keyEquivalent:@""]; h.enabled = NO;
    for (int i = 0; i < trap::kDrumTypes[l].n; i++) {
        NSMenuItem *it = [m addItemWithTitle:[NSString stringWithUTF8String:trap::kDrumTypes[l].names[i]] action:@selector(menuPick:) keyEquivalent:@""];
        it.target = self; it.tag = l * 10000 + i; it.indentationLevel = 1; if (i == at) it.state = NSControlStateValueOn; }
    const auto &fl = flSamples(l);
    if (!fl.empty()) {
        [m addItem:[NSMenuItem separatorItem]];
        NSMenuItem *sm = [m addItemWithTitle:[NSString stringWithFormat:@"FL Studio's samples (%d)", (int)fl.size()] action:nil keyEquivalent:@""];
        NSMenu *sub = [[NSMenu alloc] initWithTitle:@""]; sub.autoenablesItems = NO;
        for (size_t i = 0; i < fl.size(); i++) {
            NSMenuItem *it = [sub addItemWithTitle:soundName(fl[i]) action:@selector(menuPick:) keyEquivalent:@""];
            it.target = self; it.tag = l * 10000 + trap::kDrumTypes[l].n + (int)i; if ((int)i + trap::kDrumTypes[l].n == at) { it.state = NSControlStateValueOn; sm.state = NSControlStateValueMixed; } }
        sm.submenu = sub;
    }
    [m addItem:[NSMenuItem separatorItem]];
    NSMenuItem *own = [m addItemWithTitle:@"Your own file…" action:@selector(menuOwn:) keyEquivalent:@""]; own.target = self; own.tag = l;
    if (at == -1) own.state = NSControlStateValueOn;
    [m popUpMenuPositioningItem:nil atLocation:p inView:self];
}
- (void)menuRecord:(NSMenuItem *)it { [self useRecord:(int)it.tag]; }
- (void)menuPick:(NSMenuItem *)it { [self chooseSound:(int)(it.tag / 10000) index:(int)(it.tag % 10000)]; }
- (void)menuOwn:(NSMenuItem *)it {
    int l = (int)it.tag; NSOpenPanel *op = [NSOpenPanel openPanel]; op.allowedContentTypes = @[UTTypeAudio];
    op.message = [NSString stringWithFormat:@"A sample for the %s", kTrapLaneNames[l]];
    if ([op runModal] == NSModalResponseOK && [self setSample:l path:op.URL.path]) { [self set:tpRecordBase + l to:0]; TrapAudition a{l, 0.9f}; AudioUnitSetProperty(au, kTrapProperty_Audition, kAudioUnitScope_Global, 0, &a, sizeof a); }
}

// ---------------------------------------------------------------- a sample dropped on a drum strip
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { return NSDragOperationCopy; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info {
    NSPoint p = [self convertPoint:info.draggingLocation fromView:nil];
    NSArray<NSURL *> *urls = [info.draggingPasteboard readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    if (!urls.count) return NO;
    for (int l = 0; l < kTrapNumDrums; l++) if (NSPointInRect(p, stripRect(l))) { BOOL ok = [self setSample:l path:urls[0].path]; if (ok) [self set:tpRecordBase + l to:0]; return ok; }
    return NO;
}
@end

@interface FrostTrapViewFactory_1 : NSObject <AUCocoaUIBase>
@end
@implementation FrostTrapViewFactory_1
- (unsigned)interfaceVersion { return 0; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[FrostTrapView_1 alloc] initWithAU:au]); }
@end
