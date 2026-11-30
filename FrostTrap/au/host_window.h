// host_window.h — keep a Frost plugin's window, and FL's frame around it (the bar with the ✕), on FL's own desktop.
//
// Found 2026-11-20: with FL in macOS full screen, FL put a plugin's window and its frame on ANOTHER desktop (Space 8 while
// FL was on Space 699), and sometimes the frame on one desktop and the picture on another, so the picture floated over his
// other apps with no ✕. Both windows are FL's, so all a plugin can do is mark them as belonging with a full-screen app
// (FullScreenAuxiliary) and bring them back to the desktop FL is on. Every step is written to
// ~/Library/Logs/Frost Plugins/windows.log so the next time it happens there is a record.
//
// Off switch: defaults write com.frostmilano.plugins keepWindowsWithFL -bool NO
#pragma once
#import <Cocoa/Cocoa.h>

static inline void frostWindowLog(NSString *line) {
    NSString *dir = [@"~/Library/Logs/Frost Plugins" stringByExpandingTildeInPath];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *path = [dir stringByAppendingPathComponent:@"windows.log"];
    NSDateFormatter *f = [NSDateFormatter new]; f.dateFormat = @"yyyy-MM-dd HH:mm:ss";
    NSString *row = [NSString stringWithFormat:@"%@ %@\n", [f stringFromDate:[NSDate date]], line];
    NSFileHandle *h = [NSFileHandle fileHandleForWritingAtPath:path];
    if (!h) { [row writeToFile:path atomically:NO encoding:NSUTF8StringEncoding error:nil]; return; }
    [h seekToEndOfFile]; [h writeData:[row dataUsingEncoding:NSUTF8StringEncoding]]; [h closeFile];
}

static inline NSString *frostWinDesc(NSWindow *w) {
    if (!w) return @"none";
    return [NSString stringWithFormat:@"#%ld %@ (%.0f,%.0f %.0fx%.0f) level %ld behavior 0x%lx onActiveSpace %d visible %d",
            (long)w.windowNumber, NSStringFromClass(w.class), w.frame.origin.x, w.frame.origin.y, w.frame.size.width, w.frame.size.height,
            (long)w.level, (unsigned long)w.collectionBehavior, w.isOnActiveSpace, w.isVisible];
}

// FL's frame for this plugin window: the window just bigger than it, around it (5 px sides, ~26 px bar on top)
static inline NSWindow *frostFrameFor(NSWindow *host) {
    if (host.parentWindow) return host.parentWindow;
    NSRect h = host.frame; NSWindow *best = nil;
    for (NSWindow *w in NSApp.windows) {
        if (w == host) continue;
        NSRect f = w.frame; CGFloat dw = f.size.width - h.size.width, dh = f.size.height - h.size.height;
        if (dw < 0 || dw > 40 || dh < 0 || dh > 70) continue;
        // same place, or the same size anywhere (FL has put the frame a whole screen away from the picture)
        BOOL around = NSMinX(f) <= NSMinX(h) + 1 && NSMaxX(f) >= NSMaxX(h) - 1 && NSMinY(f) <= NSMinY(h) + 1 && NSMaxY(f) >= NSMaxY(h) - 1;
        if (around) return w;
        if (!best && fabs(dw - 10) <= 2 && fabs(dh - 31) <= 3) best = w;   // FL's frame measured 10 wider, 31 taller
    }
    return best;
}

// FL's own big window (2026-11-23: NSApp.mainWindow was nil with FL not full screen, and windows.firstObject was an
// invisible 900x148 CustomWindow): a full-screen window if there is one, else the main window, else the largest visible
// window that is not this plugin's picture or frame
static inline NSWindow *frostFLMainWindow(NSWindow *host, NSWindow *frame) {
    for (NSWindow *w in NSApp.windows) if (w.styleMask & NSWindowStyleMaskFullScreen) return w;
    if (NSApp.mainWindow && NSApp.mainWindow != host && NSApp.mainWindow != frame) return NSApp.mainWindow;
    NSWindow *best = nil; CGFloat area = 0;
    for (NSWindow *w in NSApp.windows) {
        if (w == host || w == frame || !w.isVisible) continue;
        CGFloat a = w.frame.size.width * w.frame.size.height;
        if (a > area) { area = a; best = w; }
    }
    return best;
}

// true when the Dock has FL assigned to one desktop (Options > Assign To): every new FL window then opens on that desktop,
// whichever one he is on (2026-11-23: the binding came over from his HDMI screen)
static inline BOOL frostFLBoundToADesktop() {
    NSDictionary *b = [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.apple.spaces"][@"app-bindings"];
    for (NSString *k in b) if ([k caseInsensitiveCompare:@"com.image-line.flstudio"] == NSOrderedSame) return YES;
    return NO;
}

static inline void frostKeepWithFL(NSView *view) {
    NSWindow *host = view.window; if (!host) return;
    NSNumber *on = [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.frostmilano.plugins"][@"keepWindowsWithFL"];
    NSWindow *frame = frostFrameFor(host);
    NSWindow *main = frostFLMainWindow(host, frame);
    BOOL fullScreen = (main.styleMask & NSWindowStyleMaskFullScreen) != 0;
    frostWindowLog([NSString stringWithFormat:@"%@ opened · FL full screen %d · FL %@ · picture %@ · frame %@", NSStringFromClass(view.class),
                    fullScreen, frostWinDesc(main), frostWinDesc(host), frostWinDesc(frame)]);
    if (frostFLBoundToADesktop())
        frostWindowLog(@"  FL is assigned to a desktop in the Dock (com.apple.spaces app-bindings): its windows open there");
    if (on && !on.boolValue) { frostWindowLog(@"  keepWindowsWithFL is off: left as FL placed it"); return; }
    // nothing to do when FL is in a window and the picture is already where he is looking
    BOOL away = !host.isOnActiveSpace || (frame && !frame.isOnActiveSpace);
    if (!fullScreen && !(away && main.isOnActiveSpace)) return;
    for (NSWindow *w in @[host, frame ?: host]) {
        NSWindowCollectionBehavior b = w.collectionBehavior;
        b &= ~(NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenPrimary | NSWindowCollectionBehaviorFullScreenNone);
        if (fullScreen) b |= NSWindowCollectionBehaviorFullScreenAuxiliary;
        b |= NSWindowCollectionBehaviorMoveToActiveSpace;
        w.collectionBehavior = b;
    }
    // bring them onto the desktop FL is on: FL's main window first, then the frame, then the picture above it
    if (main.isOnActiveSpace) {
        if (frame) [frame orderFront:nil];
        [host orderWindow:NSWindowAbove relativeTo:frame ? frame.windowNumber : 0];
    }
    frostWindowLog([NSString stringWithFormat:@"  after: picture %@ · frame %@", frostWinDesc(host), frostWinDesc(frame)]);
}
