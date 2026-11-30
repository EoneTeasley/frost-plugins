// THE FROST SUITE'S WINDOW INK (SUITE.md rule 1: one owner, included by path): the few drawing helpers a drawn-in-code
// Frost window is made of. Written for Frost Piano's window 2026-11-23, shared with Frost Funk Bass's 2026-11-24, and
// moved here from FrostPiano/au/ the same day on the FrostSuite session's word, so a window includes the kit, not a plugin.
//   rgb(hex, alpha)                       a colour
//   slab(size, bold)                      the suite's slab-serif lettering (Rockwell, else the system font)
//   line(text, point, font, colour, width, align)   one line, shrunk to fit, never under 13 pt
//   wrapped(text, box, font, colour)      a few lines wrapped at words, shrunk to fit the box, never under 13 pt
//   fillRound / strokeRound / shade       a rounded box, its outline, a top-to-bottom shade
// The word sweep (SUITE.md "Readable windows"): gWorst is the smallest size a word needed, gCut how many still did not
// fit, gCutWord the last of those. A window's host test reads them through its own -worstFit / -cutWords / -cutWord.
// ObjC++; static, so each plugin bundle has its own copy of the counters.
#pragma once
#import <Cocoa/Cocoa.h>
#include <algorithm>
#include <cmath>

#include <vector>

namespace ink { constexpr CGFloat kMinPt = 13; }

// THE OVERLAP SWEEP (added 2026-11-24 after a review found one word printed on top of another in Frost Funk Bass's
// window, which the fit sweep cannot see: it only tests a word against the width its caller gave it). A window that calls
// inkBeginPass() at the top of its drawRect has every word line() and wrapped() draw in that pass tested against the
// others drawn in it: gOverlapWorst is the most pairs any one pass had sharing ink, gOverlapPair names the last pair.
// A window that never calls it is not tested (nothing changes for it). inkEndPass() at the end of drawRect stops the
// testing, so a word drawn outside a pass (a tooltip, a drag image) is not held against the last pass's words.
// A word is tested by the part of it the current clip lets through: a card scrolled under a title is cut by its
// shelf's clip and is not on the title. Views may be flipped or not.
static bool gInkPass = false; static std::vector<CGRect> gInkRects; static NSMutableArray<NSString *> *gInkWords;
static int gOverlapNow = 0, gOverlapWorst = 0; static NSString *gOverlapPair = @"";
static void inkBeginPass() { gInkPass = true; gInkRects.clear(); gInkWords = [NSMutableArray array]; gOverlapNow = 0; }
static void inkEndPass() { gInkPass = false; }
static void inkDrew(NSString *s, CGRect r) {
    if (!gInkPass) return;
    r = CGRectInset(r, 1, std::min<CGFloat>(4, r.size.height * 0.25));   // the letters' own ink, not the line's leading
    if (CGContextRef ctx = NSGraphicsContext.currentContext.CGContext) r = CGRectIntersection(r, CGContextGetClipBoundingBox(ctx));
    if (CGRectIsNull(r) || r.size.width < 1 || r.size.height < 1) return;   // clipped away: nobody sees it
    for (size_t i = 0; i < gInkRects.size(); i++)
        if (CGRectIntersectsRect(r, gInkRects[i])) { gOverlapNow++; gOverlapPair = [NSString stringWithFormat:@"%@ / %@", gInkWords[i], s]; }
    gInkRects.push_back(r); [gInkWords addObject:s];
    gOverlapWorst = std::max(gOverlapWorst, gOverlapNow);
}

static NSColor *rgb(int hex, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:((hex >> 16) & 255) / 255.0 green:((hex >> 8) & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:a];
}

static NSFont *slab(CGFloat size, bool bold) {
    NSFont *f = [NSFont fontWithName:bold ? @"Rockwell-Bold" : @"Rockwell" size:size];
    return f ?: [NSFont systemFontOfSize:size weight:bold ? NSFontWeightBold : NSFontWeightRegular];
}


static CGFloat gWorst = 999; static int gCut = 0; static NSString *gCutWord = @"";   // the last word that did not fit

// one line, shrunk to fit `width` (never under 13 pt: if it still does not fit it is counted in gCut). align -1 left at
// p.x, 0 centred on p.x, 1 right at p.x; p.y is the middle of the line.
static void line(NSString *s, CGPoint p, NSFont *font, NSColor *c, CGFloat width, int align = 0) {
    NSFont *f = font;
    NSSize sz = [s sizeWithAttributes:@{NSFontAttributeName: f}];
    if (width > 0 && sz.width > width) {
        CGFloat need = f.pointSize * width / sz.width;
        gWorst = std::min(gWorst, need);
        f = [NSFont fontWithDescriptor:f.fontDescriptor size:std::max(ink::kMinPt, std::floor(need * 4) / 4)];
        sz = [s sizeWithAttributes:@{NSFontAttributeName: f}];
        if (sz.width > width + 0.5) { gCut++; gCutWord = s; }
    }
    CGFloat x = align < 0 ? p.x : align > 0 ? p.x - sz.width : p.x - sz.width / 2;
    inkDrew(s, CGRectMake(x, p.y - sz.height / 2, sz.width, sz.height));
    [s drawAtPoint:NSMakePoint(x, p.y - sz.height / 2) withAttributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: c}];
}
// a few lines wrapped at words inside `box` (top-left), shrunk until they fit its height, never under 13 pt
static void wrapped(NSString *s, CGRect box, NSFont *font, NSColor *c) {
    NSMutableParagraphStyle *para = [NSMutableParagraphStyle new]; para.lineBreakMode = NSLineBreakByWordWrapping;
    for (CGFloat size = font.pointSize;; size -= 0.5) {
        NSFont *f = [NSFont fontWithDescriptor:font.fontDescriptor size:size];
        NSDictionary *at = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c, NSParagraphStyleAttributeName: para};
        CGRect need = [s boundingRectWithSize:NSMakeSize(box.size.width, 10000) options:NSStringDrawingUsesLineFragmentOrigin attributes:at];
        bool fits = need.size.height <= box.size.height + 0.5 && need.size.width <= box.size.width + 0.5;
        if (fits || size <= ink::kMinPt) {
            if (size < font.pointSize) gWorst = std::min(gWorst, size);
            if (!fits) { gCut++; gCutWord = s; }
            inkDrew(s, CGRectMake(box.origin.x, NSGraphicsContext.currentContext.flipped ? box.origin.y : CGRectGetMaxY(box) - need.size.height, need.size.width, need.size.height));
            [s drawWithRect:box options:NSStringDrawingUsesLineFragmentOrigin attributes:at];
            return;
        }
    }
}
static void fillRound(CGRect r, CGFloat radius, NSColor *c) { [c setFill]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius] fill]; }
static void strokeRound(CGRect r, CGFloat radius, NSColor *c, CGFloat w) { [c setStroke]; NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius]; p.lineWidth = w; [p stroke]; }
static void shade(CGRect r, int top, int bottom) { [[[NSGradient alloc] initWithStartingColor:rgb(top) endingColor:rgb(bottom)] drawInRect:r angle:90]; }

// THE SWEEPS' FIVE ANSWERS (added 2026-11-25 with Frost Synth Bass's window: the same eight lines stood in Frost Funk
// Bass's, Frost Acoustic Bass's and its own, which suite-check reads as a paste). A window's host test asks the view
// for the word sweeps' counters; a view on this kit declares them with FROST_INK_SWEEP_ASKS inside its @interface and
// answers them with FROST_INK_SWEEP_ANSWERS inside its @implementation, instead of typing the five methods again.
#define FROST_INK_SWEEP_ASKS \
    -(CGFloat)worstFit; -(int)cutWords; -(NSString *)cutWord; -(int)overlaps; -(NSString *)overlapPair;
#define FROST_INK_SWEEP_ANSWERS \
    -(CGFloat)worstFit { return gWorst; } -(int)cutWords { return gCut; } -(NSString *)cutWord { return gCutWord; } \
    -(int)overlaps { return gOverlapWorst; } -(NSString *)overlapPair { return gOverlapPair; }
