// THE FROST SUITE'S WEB WINDOW, AS A HOST TEST SEES IT: ask the page a question, wait for it to say yes, photograph it.
// For the host tests of plugins whose window is a web page (kit/web_view.h): Frost Acoustic's tools/hosttest.mm and
// Frost Vocals' tools/windowtest.mm. Each takes the tool's own `wait`: a function that keeps the plugin rendering and the
// main run loop turning for some seconds (the page answers on the main thread, so a bare sleep would never hear it).
//
//   static double run(double secs);   // the tool's render loop
//   NSString *v = frost::webcheck::page(web, @"frostVocalsState.ready", run);         // "true", "12", "[1,2]", "ERROR ..."
//   bool ok = frost::webcheck::until(web, @"frostVocalsState.modelOk", 40, run);       // polled every 0.1 s
//   NSBitmapImageRep *a = frost::webcheck::photo(web, @"/tmp/x.png", run);            // the page's own pixels
//   int n = frost::webcheck::changed(web, a, b, x, y, r);                              // pixels that moved near (x, y)
// ObjC++ with -fobjc-arc; link WebKit and AppKit.
#pragma once
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
#include <cmath>
#include <functional>

namespace frost::webcheck {

using Wait = std::function<void(double)>;

// a page expression's value (JSON text for objects), waited for while the plugin keeps rendering
inline NSString *page(WKWebView *web, NSString *expr, const Wait &wait) {
    __block NSString *v = nil; __block bool back = false;
    [web evaluateJavaScript:[NSString stringWithFormat:@"JSON.stringify(%@)", expr] completionHandler:^(id r, NSError *e) {
        v = e ? [@"ERROR " stringByAppendingString:e.localizedDescription] : [r description]; back = true; }];
    for (int k = 0; !back && k < 300; k++) wait(0.01);
    return v ?: @"(no answer)";
}

// true once the expression reads true, polled every 0.1 s for up to `secs`
inline bool until(WKWebView *web, NSString *expr, double secs, const Wait &wait) {
    for (double t = 0; t < secs; t += 0.1) { if ([page(web, expr, wait) isEqualToString:@"true"]) return true; wait(0.1); }
    return false;
}

// the web view's own picture (WebKit draws out of process, so a view cache shows nothing), written as a PNG when a path
// is given
inline NSBitmapImageRep *photo(WKWebView *web, NSString *path, const Wait &wait) {
    __block NSBitmapImageRep *rep = nil; __block bool back = false;
    WKSnapshotConfiguration *c = [WKSnapshotConfiguration new]; c.afterScreenUpdates = YES;
    [web takeSnapshotWithConfiguration:c completionHandler:^(NSImage *img, NSError *) {
        if (img) rep = [NSBitmapImageRep imageRepWithData:img.TIFFRepresentation]; back = true; }];
    for (int k = 0; !back && k < 300; k++) wait(0.01);
    if (rep && path) [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES];
    return rep;
}

// how many pixels near (x, y) (page points, a box r across) differ by more than 40 levels between two photographs
inline int changed(WKWebView *web, NSBitmapImageRep *a, NSBitmapImageRep *b, double x, double y, double r) {
    if (!a || !b || a.pixelsWide != b.pixelsWide) return -1;
    double s = a.pixelsWide / web.bounds.size.width; int n = 0;
    for (int py = (int)((y - r) * s); py < (int)((y + r) * s); py++) for (int px = (int)((x - r) * s); px < (int)((x + r) * s); px++) {
        NSColor *p = [a colorAtX:px y:py], *q = [b colorAtX:px y:py]; if (!p || !q) continue;
        if (std::fabs(p.redComponent - q.redComponent) + std::fabs(p.greenComponent - q.greenComponent) + std::fabs(p.blueComponent - q.blueComponent) > 40 / 255.0) n++;
    }
    return n;
}

}  // namespace frost::webcheck
