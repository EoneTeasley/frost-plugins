// window_size_test: kit/window_size.h in one process, silent. A view drawn at 1000x600 in a borderless window with a
// made-up FL frame around it (a parent window 10 wider and 31 taller, as FL's is), driven by real mouse events.
//
// Build and run (from FrostSuite/tests):
//   clang++ -std=c++17 -fobjc-arc -fvisibility=hidden -arch arm64 window_size_test.mm -framework AppKit -o /tmp/<you>/window_size_test \
//     && /tmp/<you>/window_size_test
// Control: -DWINSIZE_CONTROL builds the same checks against a view that is NOT fitted (no frost::winsize::fit): the
// scaling, grip and saved-size checks must FAIL. Prints one ok/FAIL line per check and "N ok, M failed"; exit 1 on any FAIL.
// It writes and then removes windowScale.WinSizeTestView* in com.frostmilano.plugins.
#import <Cocoa/Cocoa.h>
#include <cmath>
#include <cstdio>
#include "../kit/window_size.h"

static int oks = 0, fails = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
    if (ok) oks++; else fails++;
    if (std::isnan(a)) printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    else printf("%s  %s (%.2f vs %.2f)\n", ok ? "ok  " : "FAIL", what, a, b);
}
static bool near(double a, double b, double tol = 0.6) { return std::fabs(a - b) <= tol; }

@interface WinSizeTestView : NSView
@property NSPoint lastDown;
@end
@implementation WinSizeTestView
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r { [NSColor.blackColor setFill]; NSRectFill(self.bounds); }
- (void)mouseDown:(NSEvent *)e { self.lastDown = [self convertPoint:e.locationInWindow fromView:nil]; }
@end
@interface WinSizeTestViewBig : WinSizeTestView
@end
@implementation WinSizeTestViewBig
@end

static NSEvent *ev(NSWindow *w, NSEventType t, NSPoint inWindow, NSInteger clicks = 1) {
    return [NSEvent mouseEventWithType:t location:inWindow modifierFlags:0 timestamp:0 windowNumber:w.windowNumber
                               context:nil eventNumber:0 clickCount:clicks pressure:1];
}
// a point given from the window's TOP-left (as on screen), in the window's own (bottom-left) coordinates
static NSPoint fromTop(NSWindow *w, CGFloat x, CGFloat y) { return NSMakePoint(x, w.contentView.frame.size.height - y); }
static NSView *fitted(NSView *v) {
#ifdef WINSIZE_CONTROL
    return v;
#else
    return frost::winsize::fit(v);
#endif
}

int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSString *dom = frost::winsize::domain();
        auto clearKeys = [&] {
            NSMutableDictionary *d = [([[NSUserDefaults standardUserDefaults] persistentDomainForName:dom] ?: @{}) mutableCopy];
            [d removeObjectsForKeys:@[@"windowScale.WinSizeTestView", @"windowScale.WinSizeTestViewBig"]];
            [[NSUserDefaults standardUserDefaults] setPersistentDomain:d forName:dom];
        };
        auto key = [&](NSString *k) -> NSNumber * { return [[NSUserDefaults standardUserDefaults] persistentDomainForName:dom][k]; };
        clearKeys();

        // ---- a view as the factory returns it: full size with no saved size
        WinSizeTestView *v = (WinSizeTestView *)fitted([[WinSizeTestView alloc] initWithFrame:NSMakeRect(0, 0, 1000, 600)]);
        check(NSEqualSizes(v.frame.size, NSMakeSize(1000, 600)), "opens at the size it was drawn at with nothing saved");
        check(frost::winsize::prefKey(v) && [frost::winsize::prefKey([[NSClassFromString(@"WinSizeTestView") alloc] init]) isEqualToString:@"windowScale.WinSizeTestView"],
              "saved-size name is the class without a _N");

        // ---- in a host window with FL's frame around it
        NSRect hostR = NSMakeRect(200, 150, 1000, 600);
        NSWindow *host = [[NSWindow alloc] initWithContentRect:hostR styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        host.releasedWhenClosed = NO; host.contentView = v;
        NSWindow *flFrame = [[NSWindow alloc] initWithContentRect:NSMakeRect(195, 145, 1010, 631) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        flFrame.releasedWhenClosed = NO;
        [flFrame addChildWindow:host ordered:NSWindowAbove];
        NSPoint hostTop = NSMakePoint(NSMinX(host.frame), NSMaxY(host.frame)), frameTop = NSMakePoint(NSMinX(flFrame.frame), NSMaxY(flFrame.frame));

        // ---- half size
        frost::winsize::apply(v, 0.5);
        check(NSEqualSizes(v.frame.size, NSMakeSize(500, 300)), "apply(0.5): the view is 500x300", v.frame.size.width, 500);
        check(NSEqualSizes(v.bounds.size, NSMakeSize(1000, 600)), "apply(0.5): it still draws in 1000x600", v.bounds.size.width, 1000);
        NSRect inWin = [v convertRect:v.bounds toView:nil];
        check(near(inWin.size.width, 500) && near(inWin.size.height, 300), "the whole drawing lands in 500x300 of the window", inWin.size.width, 500);
        check(near(host.frame.size.width, 500) && near(host.frame.size.height, 300), "FL's plugin window shrank with it", host.frame.size.width, 500);
        check(near(NSMinX(host.frame), hostTop.x) && near(NSMaxY(host.frame), hostTop.y), "the plugin window's top-left stayed put");
        check(near(flFrame.frame.size.width, 510) && near(flFrame.frame.size.height, 331), "FL's frame (the bar with the X) shrank with it", flFrame.frame.size.width, 510);
        check(near(NSMinX(flFrame.frame), frameTop.x) && near(NSMaxY(flFrame.frame), frameTop.y), "the frame's top-left stayed put");

        // a click at the middle of the half-size window is the middle of the drawing
        [host.contentView hitTest:fromTop(host, 250, 150)] == v ? (void)[v mouseDown:ev(host, NSEventTypeLeftMouseDown, fromTop(host, 250, 150))] : (void)0;
        check(near(v.lastDown.x, 500, 1) && near(v.lastDown.y, 300, 1), "a click mid-window reaches the drawing's middle (x)", v.lastDown.x, 500);
        [v mouseDown:ev(host, NSEventTypeLeftMouseDown, fromTop(host, 50, 30))];
        check(near(v.lastDown.x, 100, 1) && near(v.lastDown.y, 60, 1), "a click near the top-left lands at 2x in the drawing", v.lastDown.y, 60);

        // ---- the grip: the same size on screen, in the bottom-right corner, takes the click there
        NSView *g = [host.contentView hitTest:fromTop(host, 495, 295)];
        check(g && g != v, "the bottom-right corner is the grip");
        NSRect gw = g ? [g convertRect:g.bounds toView:nil] : NSZeroRect;
        check(near(gw.size.width, frost::winsize::kGrip) && near(NSMaxX(gw), 500), "the grip is 18 points on screen at half size", gw.size.width, frost::winsize::kGrip);

        // drag it 250 right and 150 down: three-quarter size, saved on let-go
        if (g) {
            [g mouseDown:ev(host, NSEventTypeLeftMouseDown, fromTop(host, 491, 291))];
            NSPoint s0 = [host convertPointToScreen:fromTop(host, 491, 291)];
            NSPoint to = NSMakePoint(s0.x + 250, s0.y - 150);   // down on screen is -y
            for (int i = 1; i <= 5; i++) {
                NSPoint p = NSMakePoint(s0.x + 250 * i / 5.0, s0.y - 150 * i / 5.0);
                [g mouseDragged:ev(host, NSEventTypeLeftMouseDragged, [host convertPointFromScreen:p])];
            }
            [g mouseUp:ev(host, NSEventTypeLeftMouseUp, [host convertPointFromScreen:to])];
        }
        check(NSEqualSizes(v.frame.size, NSMakeSize(750, 450)), "dragging the grip 250 right, 150 down: 750x450", v.frame.size.width, 750);
        check(near(host.frame.size.width, 750) && near(NSMaxY(host.frame), hostTop.y), "FL's window followed the drag, top kept", host.frame.size.width, 750);
        check(key(@"windowScale.WinSizeTestView") && near(key(@"windowScale.WinSizeTestView").doubleValue, 0.75, 0.002), "the size is saved on let-go",
              key(@"windowScale.WinSizeTestView").doubleValue, 0.75);

        // a new window of the same plugin opens at the saved size
        WinSizeTestView *v2 = (WinSizeTestView *)fitted([[WinSizeTestView alloc] initWithFrame:NSMakeRect(0, 0, 1000, 600)]);
        check(NSEqualSizes(v2.frame.size, NSMakeSize(750, 450)) && NSEqualSizes(v2.bounds.size, NSMakeSize(1000, 600)),
              "the next window opens at the saved 750x450", v2.frame.size.width, 750);

        // double-click the grip: full size, nothing saved
        g = [host.contentView hitTest:fromTop(host, 745, 445)];
        if (g && g != v) [g mouseDown:ev(host, NSEventTypeLeftMouseDown, fromTop(host, 745, 445), 2)];
        check(NSEqualSizes(v.frame.size, NSMakeSize(1000, 600)) && !key(@"windowScale.WinSizeTestView"), "double-click: back to 1000x600, saved size cleared");

        // the limits: never under 40%
        frost::winsize::apply(v, 0.1);
        check(NSEqualSizes(v.frame.size, NSMakeSize(400, 240)), "never smaller than 40%", v.frame.size.width, 400);

        // ---- a window bigger than the screen opens shrunk to fit (with FL's frame)
        NSRect vis = NSScreen.mainScreen.visibleFrame;
        WinSizeTestViewBig *big = (WinSizeTestViewBig *)fitted([[WinSizeTestViewBig alloc] initWithFrame:NSMakeRect(0, 0, vis.size.width * 1.5, vis.size.height * 1.5)]);
        check(big.frame.size.width + 10 <= vis.size.width && big.frame.size.height + 31 <= vis.size.height,
              "a window bigger than the screen opens shrunk to fit it", big.frame.size.height + 31, vis.size.height);
        check(!key(@"windowScale.WinSizeTestViewBig"), "shrinking to fit the screen is not saved as his choice");

        // ---- control inside the run: a plain view's bounds follow its frame (what every window did before)
        NSView *plain = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 1000, 600)];
        [plain setFrameSize:NSMakeSize(500, 300)];
        check(NSEqualSizes(plain.bounds.size, NSMakeSize(500, 300)), "control: an unfitted view's drawing shrinks to its frame (no scaling)");

        [flFrame removeChildWindow:host]; [host close]; [flFrame close];
        clearKeys();
    }
    printf("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
