// THE FROST SUITE'S WINDOW SIZE (SUITE.md rule 1): every Frost plugin window can be made smaller or bigger.
// His ask, 2026-11-23: "our plugins have a size problem we are unable to shrink the window". Every window was a picture
// drawn at one fixed size (Frost Chip 1386x774, Frost Room 1280x832 on a 1512x982 screen) with nothing to resize it.
//
// One line in a plugin's window factory:
//     - (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW alloc] initWithAU:au]); }
// and the window gets:
//   - SCALING: the view keeps drawing in its own coordinates (its bounds stay the size it was drawn for) while its frame
//     takes any size, so AppKit scales the picture, the clicks and any sub-view (a 3D scene, a web page) together. No
//     view's drawing or hit-testing code changes.
//   - A GRIP in the bottom-right corner (three white lines on a dark edge, the same size on screen at any scale): drag it
//     to resize (the shape is kept), double-click it for the size it was drawn at.
//   - MEMORY: the size is kept per plugin in com.frostmilano.plugins (windowScale.<view class without its _N>), and a
//     window too big for the screen opens shrunk to fit.
// FL's window and its frame (the bar with the ✕, found by host_window.h's frostFrameFor) are resized with the picture,
// keeping their top-left corner where it was.
// ObjC++ with -fobjc-arc, -fvisibility=hidden (one copy per plugin bundle). The grip's class is made at run time and
// named after the view's class (FrostSizeGrip_<view class>), so two bundles in one FL never define the same class.
// kit test: FrostSuite/tests/window_size_test.mm.
#pragma once
#if !defined(__OBJC__) || !__has_feature(objc_arc)
#error "kit/window_size.h is ObjC++ and needs -fobjc-arc"
#endif
#import <Cocoa/Cocoa.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <algorithm>
#include <cmath>
#include "host_window.h"   // frostFrameFor: FL's frame around the plugin's window (the one owner)

namespace frost::winsize {

constexpr CGFloat kMinScale = 0.4, kMaxScale = 2.0;   // of the size the window was drawn at
constexpr CGFloat kGrip = 18;                          // the grip, in screen points, at any scale
constexpr CGFloat kFlBar = 31, kFlSides = 10;          // FL's frame around a plugin window (host_window.h measured it)

inline const void *designKey() { static char k; return &k; }
inline const void *gripKey() { static char k; return &k; }
inline const void *dragKey() { static char k; return &k; }
inline const void *minKey() { static char k; return &k; }
// the smallest scale this window may take: kMinScale, or what its factory asked for (fit(v, minScale)) so its words
// never shrink under the suite's 13 pt (a window whose smallest word is 13 px at its drawn size asks for 1)
inline CGFloat minScaleOf(NSView *v) { NSNumber *m = objc_getAssociatedObject(v, minKey()); return m ? (CGFloat)m.doubleValue : kMinScale; }

// the size the view was drawn at (its bounds), or zero if it was never fitted
inline NSSize designSize(NSView *v) { NSValue *d = objc_getAssociatedObject(v, designKey()); return d ? d.sizeValue : NSZeroSize; }
inline CGFloat scaleOf(NSView *v) { NSSize d = designSize(v); return d.width > 0 ? v.frame.size.width / d.width : 1; }

// the plugin's name for the saved size: the view's class without the _N the suite gives each rebuild of a class
inline NSString *prefKey(NSView *v) {
    NSString *n = NSStringFromClass(v.class);
    NSRange r = [n rangeOfString:@"_[0-9]+$" options:NSRegularExpressionSearch];
    if (r.location != NSNotFound) n = [n substringToIndex:r.location];
    return [@"windowScale." stringByAppendingString:n];
}
inline NSString *domain() { return @"com.frostmilano.plugins"; }
inline CGFloat savedScale(NSView *v) {
    NSNumber *s = [[NSUserDefaults standardUserDefaults] persistentDomainForName:domain()][prefKey(v)];
    return s ? (CGFloat)s.doubleValue : 1;
}
inline void saveScale(NSView *v, CGFloat s) {
    NSMutableDictionary *d = [([[NSUserDefaults standardUserDefaults] persistentDomainForName:domain()] ?: @{}) mutableCopy];
    if (std::fabs(s - 1) < 0.005) [d removeObjectForKey:prefKey(v)]; else d[prefKey(v)] = @(s);
    [[NSUserDefaults standardUserDefaults] setPersistentDomain:d forName:domain()];
}

// the biggest scale whose window (with FL's frame) fits the screen the view is on (or the main screen before it is in a
// window); never below the smallest scale
inline CGFloat fitScale(NSView *v) {
    NSSize d = designSize(v);
    NSScreen *sc = v.window.screen ?: NSScreen.mainScreen;
    if (!sc || d.width <= 0) return kMaxScale;
    NSRect r = sc.visibleFrame;
    CGFloat s = std::min((r.size.width - kFlSides - 8) / d.width, (r.size.height - kFlBar - 8) / d.height);
    return std::max(minScaleOf(v), s);
}
inline CGFloat clampScale(NSView *v, CGFloat s) { return std::max(minScaleOf(v), std::min({s, kMaxScale, fitScale(v)})); }

// the grip's frame in the view's bounds: the bottom-right corner, kGrip screen points at the view's scale
inline void placeGrip(NSView *v) {
    NSView *g = objc_getAssociatedObject(v, gripKey());
    NSSize d = designSize(v);
    if (!g || d.width <= 0) return;
    CGFloat k = kGrip / std::max<CGFloat>(scaleOf(v), 0.01);
    g.frame = NSMakeRect(d.width - k, v.isFlipped ? d.height - k : 0, k, k);
}

// the view at scale s: its frame, then FL's window and frame around it, top-left corners kept. Returns the scale used.
inline CGFloat apply(NSView *v, CGFloat s) {
    NSSize d = designSize(v);
    if (d.width <= 0) return 1;
    s = clampScale(v, s);
    NSSize was = v.frame.size, now = NSMakeSize(std::round(d.width * s), std::round(d.height * s));
    if (NSEqualSizes(was, now)) return s;
    NSWindow *host = v.window, *frame = host ? frostFrameFor(host) : nil;
    NSRect hostWas = host.frame, frameWas = frame.frame;
    CGFloat dw = now.width - was.width, dh = now.height - was.height;
    [v setFrameSize:now];
    if (host && (host.contentView == v || v.superview == host.contentView)) {
        if (frame && frame != host) [frame setFrame:NSMakeRect(frameWas.origin.x, frameWas.origin.y - dh, frameWas.size.width + dw, frameWas.size.height + dh) display:YES];
        [host setFrame:NSMakeRect(hostWas.origin.x, hostWas.origin.y - dh, hostWas.size.width + dw, hostWas.size.height + dh) display:YES];
    }
    [v setNeedsDisplay:YES];
    return s;
}

// ---- the view's class learns to keep its drawing coordinates when its frame changes (once per class)
inline void teachClass(Class c) {
    static NSMutableSet *taught; static dispatch_once_t once;
    dispatch_once(&once, ^{ taught = [NSMutableSet set]; });
    NSString *name = NSStringFromClass(c);
    if ([taught containsObject:name]) return;
    [taught addObject:name];
    SEL sel = @selector(setFrameSize:);
    Method m = class_getInstanceMethod(c, sel);
    IMP before = method_getImplementation(m);
    IMP mine = imp_implementationWithBlock(^(NSView *self_, NSSize size) {
        ((void (*)(id, SEL, NSSize))before)(self_, sel, size);
        NSSize d = designSize(self_);
        if (d.width > 0) {
            [self_ setBoundsSize:d];
            // a subview that fills the view (a web window) was autoresized to the new FRAME a moment ago; in the kept
            // drawing space it must fill the design size again, or a shrunk window shows it shrunk twice, in a corner
            // (2026-11-25, Frost Vocals: frame 900 x 570, bounds 1200 x 760, its web view 900 x 570)
            for (NSView *s in self_.subviews)
                if ((s.autoresizingMask & (NSViewWidthSizable | NSViewHeightSizable)) == (NSViewWidthSizable | NSViewHeightSizable))
                    s.frame = self_.bounds;
            placeGrip(self_);
        }
    });
    // added to this class (calling what it inherited), or replacing this class's own setFrameSize: (calling that)
    if (!class_addMethod(c, sel, mine, method_getTypeEncoding(m))) method_setImplementation(m, mine);
}

// ---- the grip: a class made at run time, named after the view's class
struct Drag { NSPoint start; CGFloat scale; };
// where a mouse event happened, in screen points (a tool's made-up event too, unlike [NSEvent mouseLocation])
inline NSPoint onScreen(NSView *g, NSEvent *e) { return g.window ? [g.window convertPointToScreen:e.locationInWindow] : e.locationInWindow; }
inline Class gripClass(NSView *forView) {
    NSString *name = [@"FrostSizeGrip_" stringByAppendingString:NSStringFromClass(forView.class)];
    Class c = NSClassFromString(name);
    if (c) return c;
    c = objc_allocateClassPair(NSView.class, name.UTF8String, 0);
    if (!c) return NSClassFromString(name);
    auto add = [&](SEL s, id block, const char *types) { class_addMethod(c, s, imp_implementationWithBlock(block), types); };
    add(@selector(isFlipped), ^BOOL(NSView *) { return YES; }, "c@:");
    add(@selector(acceptsFirstMouse:), ^BOOL(NSView *, NSEvent *) { return YES; }, "c@:@");
    add(@selector(mouseDownCanMoveWindow), ^BOOL(NSView *) { return NO; }, "c@:");
    add(@selector(drawRect:), ^(NSView *g, NSRect) {
        // three diagonal lines in the corner: white over a dark edge, so it reads on any picture (light and shape, not hue)
        NSRect b = g.bounds; CGFloat k = b.size.width, u = k / kGrip;
        for (int pass = 0; pass < 2; pass++) {
            [(pass ? [NSColor colorWithWhite:1 alpha:0.95] : [NSColor colorWithWhite:0 alpha:0.75]) setStroke];
            for (int i = 1; i <= 3; i++) {
                CGFloat o = k * i / 4.0;
                NSBezierPath *p = [NSBezierPath bezierPath];
                p.lineWidth = (pass ? 1.6 : 3.6) * u; p.lineCapStyle = NSLineCapStyleRound;
                [p moveToPoint:NSMakePoint(k - o, k - 2 * u)]; [p lineToPoint:NSMakePoint(k - 2 * u, k - o)];
                [p stroke];
            }
        }
    }, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
    add(@selector(resetCursorRects), ^(NSView *g) {
        NSCursor *cur = nil;
        if (@available(macOS 15.0, *)) cur = [NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionBottomRight
                                                                     inDirections:NSCursorFrameResizeDirectionsAll];
        [g addCursorRect:g.bounds cursor:cur ?: NSCursor.crosshairCursor];
    }, "v@:");
    add(@selector(mouseDown:), ^(NSView *g, NSEvent *e) {
        NSView *v = g.superview;
        if (e.clickCount == 2) { saveScale(v, apply(v, 1)); return; }
        Drag dr{onScreen(g, e), scaleOf(v)};
        objc_setAssociatedObject(g, dragKey(), [NSValue valueWithBytes:&dr objCType:@encode(Drag)], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }, "v@:@");
    add(@selector(mouseDragged:), ^(NSView *g, NSEvent *e) {
        NSValue *dv = objc_getAssociatedObject(g, dragKey()); if (!dv) return;
        Drag dr; [dv getValue:&dr];
        NSView *v = g.superview; NSSize d = designSize(v);
        NSPoint p = onScreen(g, e);
        CGFloat w = d.width * dr.scale + (p.x - dr.start.x), h = d.height * dr.scale - (p.y - dr.start.y);   // screen y grows upward
        apply(v, std::max(w / d.width, h / d.height));
    }, "v@:@");
    add(@selector(mouseUp:), ^(NSView *g, NSEvent *) {
        if (!objc_getAssociatedObject(g, dragKey())) return;
        objc_setAssociatedObject(g, dragKey(), nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        saveScale(g.superview, scaleOf(g.superview));
    }, "v@:@");
    objc_registerClassPair(c);
    return c;
}

// a plugin window made resizable: call it on the view the factory returns, before the host has it
inline NSView *fit(NSView *v, CGFloat minScale = kMinScale) {
    if (!v || designSize(v).width > 0) return v;
    if (minScale != kMinScale) objc_setAssociatedObject(v, minKey(), @(std::clamp(minScale, kMinScale, kMaxScale)), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NSSize d = v.bounds.size;
    if (d.width <= 0 || d.height <= 0) return v;
    objc_setAssociatedObject(v, designKey(), [NSValue valueWithSize:d], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    teachClass(v.class);
    NSView *g = [[gripClass(v) alloc] initWithFrame:NSMakeRect(0, 0, kGrip, kGrip)];
    g.toolTip = @"Drag to resize · double-click for full size";
    objc_setAssociatedObject(v, gripKey(), g, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [v addSubview:g];
    placeGrip(v);
    apply(v, savedScale(v));   // the size he left it at, shrunk to fit the screen if it is bigger
    return v;
}

}  // namespace frost::winsize
