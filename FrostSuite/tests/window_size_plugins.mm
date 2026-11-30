// window_size_plugins: every BUILT Frost plugin's own window, opened the way a host opens it (kit/host_check.h
// openWindow), shrunk to half by dragging ITS grip with real mouse events, photographed at that size, then put back with
// a double-click on the grip (which also clears the size the drag saved). Nothing is installed or played; each bundle
// is registered in this process only.
//
//   clang++ -std=c++17 -fobjc-arc -arch arm64 window_size_plugins.mm -framework AudioToolbox -framework AppKit -framework CoreAudio \
//     -o /tmp/<you>/window_size_plugins && /tmp/<you>/window_size_plugins <out dir> <X.component> [<Y.component> ...]
// Prints ok/FAIL per check and "N ok, M failed"; exit 1 on any FAIL. Writes <out dir>/<plugin>-half.png (2x pixels).
#include "../kit/host_check.h"
#include <cmath>

using frost::hostcheck::check;

static OSType fourcc(NSString *s) { const char *c = s.UTF8String; return (OSType)((c[0] << 24) | (c[1] << 16) | (c[2] << 8) | c[3]); }
static NSEvent *ev(NSWindow *w, NSEventType t, NSPoint inWindow, NSInteger clicks = 1) {
    return [NSEvent mouseEventWithType:t location:inWindow modifierFlags:0 timestamp:0 windowNumber:w.windowNumber
                               context:nil eventNumber:0 clickCount:clicks pressure:1];
}
static NSView *gripOf(NSView *v) {
    for (NSView *s in v.subviews) if ([NSStringFromClass(s.class) hasPrefix:@"FrostSizeGrip_"]) return s;
    return nil;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        if (argc < 3) { printf("usage: window_size_plugins <out dir> <X.component> ...\n"); return 2; }
        NSString *out = @(argv[1]);
        [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
        for (int a = 2; a < argc; a++) {
            NSString *path = @(argv[a]);
            NSDictionary *plist = [NSDictionary dictionaryWithContentsOfFile:[path stringByAppendingPathComponent:@"Contents/Info.plist"]];
            NSDictionary *c = [plist[@"AudioComponents"] firstObject];
            NSString *name = path.lastPathComponent.stringByDeletingPathExtension;
            printf("== %s\n", name.UTF8String);
            if (!c) { check(false, "Info.plist names an AudioComponent", 0, 0); continue; }
            AudioComponentDescription d{fourcc(c[@"type"]), fourcc(c[@"subtype"]), fourcc(c[@"manufacturer"]), 0, 0};
            AudioComponent comp = frost::hostcheck::registerBundle(path.UTF8String, (__bridge CFStringRef)c[@"factoryFunction"], d, CFSTR("window size test"));
            AudioUnit u = nullptr;
            if (!comp || AudioComponentInstanceNew(comp, &u) || !u) { check(false, "the plugin opens", 0, 0); continue; }
            NSView *v = frost::hostcheck::openWindow(u);
            if (!v) { check(false, "it has a window", 0, 0); continue; }
            NSWindow *w = v.window;
            NSSize full = v.frame.size, drawn = v.bounds.size;
            NSView *g = gripOf(v);
            check(g != nil, "its window has the size grip", 0, 0);
            if (!g) continue;
            // drag the grip from its middle to where the window's bottom-right corner is at half size
            NSRect gr = [g convertRect:g.bounds toView:nil];
            NSPoint from = NSMakePoint(NSMidX(gr), NSMidY(gr));
            NSPoint s0 = [w convertPointToScreen:from], s1 = NSMakePoint(s0.x - full.width / 2, s0.y + full.height / 2);
            [g mouseDown:ev(w, NSEventTypeLeftMouseDown, from)];
            for (int i = 1; i <= 4; i++)
                [g mouseDragged:ev(w, NSEventTypeLeftMouseDragged, [w convertPointFromScreen:NSMakePoint(s0.x + (s1.x - s0.x) * i / 4, s0.y + (s1.y - s0.y) * i / 4)])];
            [g mouseUp:ev(w, NSEventTypeLeftMouseUp, [w convertPointFromScreen:s1])];
            NSSize half = NSMakeSize(std::round(full.width / 2), std::round(full.height / 2));
            check(std::fabs(v.frame.size.width - half.width) <= 1 && std::fabs(v.frame.size.height - half.height) <= 1,
                  "dragging the grip shrinks the window to half", v.frame.size.width, half.width);
            check(NSEqualSizes(v.bounds.size, drawn), "the picture still draws in its own coordinates", v.bounds.size.width, drawn.width);
            check(std::fabs(w.frame.size.width - half.width) <= 1, "the host's window followed", w.frame.size.width, half.width);
            // photograph it at half size as the screen shows it: the window's picture, through a plain container
            NSView *box = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, v.frame.size.width, v.frame.size.height)];
            w.contentView = box; [box addSubview:v]; [v setFrameOrigin:NSZeroPoint];
            frost::hostcheck::shot(box, [out stringByAppendingPathComponent:[name stringByAppendingString:@"-half.png"]]);
            // double-click the grip: full size again, nothing left saved
            gr = [g convertRect:g.bounds toView:nil];
            [g mouseDown:ev(w, NSEventTypeLeftMouseDown, NSMakePoint(NSMidX(gr), NSMidY(gr)), 2)];
            check(NSEqualSizes(v.frame.size, full), "double-click on the grip: full size again", v.frame.size.width, full.width);
            NSDictionary *dom = [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.frostmilano.plugins"];
            bool leftover = false; for (NSString *k in dom) if ([k hasPrefix:@"windowScale."]) leftover = true;
            check(!leftover, "no saved size left behind", 0, 0);
        }
    }
    printf("%d ok, %d failed\n", frost::hostcheck::oks(), frost::hostcheck::fails());
    return frost::hostcheck::fails() ? 1 : 0;
}
