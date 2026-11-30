// THE FROST SUITE'S WEB WINDOW (SUITE.md rule 6): a plugin window that is a web page.
// Its first two users: Frost Voice Booth (the booth's page from its own local server) and Frost Acoustic (the guitar in 3D,
// its page served out of the bundle).
//
//   __weak MyView *weak = self;
//   _web = frost::web::make(self, @"frostAcoustic", ^(NSDictionary *m) { [weak message:m]; },   // the page -> the plugin
//                           @"frostacoustic", ^NSString *{ return bundleWebFolder(); },          // optional: a private scheme
//                           "FROST_ACOUSTIC_LOG");                                               // optional: log each file
//   [_web loadRequest:... @"frostacoustic://app/index.html" ...];
//   ...
//   - (void)dealloc { frost::web::drop(_web, @"frostAcoustic"); }
//
// make() puts a WKWebView over the whole host view (it follows the host's size) and gives it:
//   - THE RELAY: every object the page posts to window.webkit.messageHandlers.<name>.postMessage({...}) reaches `deliver`
//     as an NSDictionary, on the main thread; anything that is not a dictionary is dropped. WebKit keeps its handlers
//     alive, so the block should hold the view weakly (as above) and the view must drop() the name when it goes.
//   - THE SCHEME (when `scheme` is given): <scheme>://app/<path> is served from the folder `folder` names (asked on every
//     request), so a page's modules, models and data load the way a web server serves them with nothing listening on a
//     port. Nothing outside that folder is served; a missing file is a 404. Each answer carries Cache-Control: no-store and
//     Access-Control-Allow-Origin: * (module scripts are fetched in CORS mode and fail without it). When the environment
//     variable `logEnv` is set, each request is written to stderr ("scheme <path> -> 200 (n bytes)"), which is how a 404'd
//     module import is found (the page shows nothing else).
// The relay's and the scheme's classes are made at run time and named after the host view's class
// (FrostWebRelay_<view class>, FrostWebScheme_<view class>), so two Frost plugins in one FL never define the same class --
// the same rule as kit/window_size.h's grip.
// ObjC++ with -fobjc-arc and -fvisibility=hidden (one copy per plugin bundle); link WebKit.
#pragma once
#if !defined(__OBJC__) || !__has_feature(objc_arc)
#error "kit/web_view.h is ObjC++ and needs -fobjc-arc"
#endif
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include <objc/runtime.h>
#include <cstdio>
#include <cstdlib>

namespace frost::web {

inline const void *deliverKey() { static char k; return &k; }
inline const void *folderKey() { static char k; return &k; }
inline const void *logKey() { static char k; return &k; }

// the content type for a file the scheme serves
inline NSString *typeFor(NSString *ext) {
    static NSDictionary *types = @{@"html": @"text/html; charset=utf-8", @"js": @"text/javascript; charset=utf-8",
        @"mjs": @"text/javascript; charset=utf-8", @"json": @"application/json", @"css": @"text/css", @"glb": @"model/gltf-binary",
        @"gltf": @"model/gltf+json", @"png": @"image/png", @"jpg": @"image/jpeg", @"jpeg": @"image/jpeg", @"svg": @"image/svg+xml",
        @"webp": @"image/webp", @"wav": @"audio/wav", @"mp3": @"audio/mpeg", @"woff2": @"font/woff2", @"txt": @"text/plain; charset=utf-8"};
    return types[ext.lowercaseString] ?: @"application/octet-stream";
}

// the relay's class for this view class, made once
inline Class relayClass(NSView *host) {
    NSString *name = [@"FrostWebRelay_" stringByAppendingString:NSStringFromClass(host.class)];
    if (Class c = NSClassFromString(name)) return c;
    Class c = objc_allocateClassPair(NSObject.class, name.UTF8String, 0);
    class_addProtocol(c, @protocol(WKScriptMessageHandler));
    class_addMethod(c, @selector(userContentController:didReceiveScriptMessage:),
        imp_implementationWithBlock(^(id me, WKUserContentController *, WKScriptMessage *m) {
            void (^deliver)(NSDictionary *) = objc_getAssociatedObject(me, deliverKey());
            if (deliver && [m.body isKindOfClass:NSDictionary.class]) deliver(m.body);
        }), "v@:@@");
    objc_registerClassPair(c);
    return c;
}

// the scheme's class for this view class, made once
inline Class schemeClass(NSView *host) {
    NSString *name = [@"FrostWebScheme_" stringByAppendingString:NSStringFromClass(host.class)];
    if (Class c = NSClassFromString(name)) return c;
    Class c = objc_allocateClassPair(NSObject.class, name.UTF8String, 0);
    class_addProtocol(c, @protocol(WKURLSchemeHandler));
    class_addMethod(c, @selector(webView:startURLSchemeTask:), imp_implementationWithBlock(^(id me, WKWebView *, id<WKURLSchemeTask> task) {
        NSString *(^folder)(void) = objc_getAssociatedObject(me, folderKey());
        NSString *logEnv = objc_getAssociatedObject(me, logKey());
        NSURL *u = task.request.URL;
        NSString *path = u.path.length > 1 ? [u.path substringFromIndex:1] : @"index.html";
        NSString *root = (folder ? folder() : @"").stringByStandardizingPath;
        NSString *file = [root stringByAppendingPathComponent:path].stringByStandardizingPath;
        NSData *d = root.length && [file hasPrefix:[root stringByAppendingString:@"/"]] ? [NSData dataWithContentsOfFile:file] : nil;   // nothing outside the folder
        NSHTTPURLResponse *r = [[NSHTTPURLResponse alloc] initWithURL:u statusCode:d ? 200 : 404 HTTPVersion:@"HTTP/1.1"
            headerFields:@{@"Content-Type": typeFor(file.pathExtension), @"Content-Length": [NSString stringWithFormat:@"%lu", (unsigned long)d.length],
                           @"Cache-Control": @"no-store", @"Access-Control-Allow-Origin": @"*"}];
        if (logEnv && getenv(logEnv.UTF8String)) fprintf(stderr, "scheme %s -> %d (%lu bytes)\n", path.UTF8String, d ? 200 : 404, (unsigned long)d.length);
        [task didReceiveResponse:r];
        if (d) [task didReceiveData:d];
        [task didFinish];
    }), "v@:@@");
    class_addMethod(c, @selector(webView:stopURLSchemeTask:), imp_implementationWithBlock(^(id, WKWebView *, id<WKURLSchemeTask>) {}), "v@:@@");
    objc_registerClassPair(c);
    return c;
}

// a web view over the whole of `host`, with the relay named `message` and, if `scheme` is given, that scheme served from
// `folder`. Not loaded: the caller loads its page.
inline WKWebView *make(NSView *host, NSString *message, void (^deliver)(NSDictionary *),
                       NSString *scheme = nil, NSString *(^folder)(void) = nil, const char *logEnv = nullptr) {
    WKWebViewConfiguration *c = [WKWebViewConfiguration new];
    id relay = [relayClass(host) new];
    objc_setAssociatedObject(relay, deliverKey(), deliver, OBJC_ASSOCIATION_COPY_NONATOMIC);
    [c.userContentController addScriptMessageHandler:relay name:message];
    if (scheme) {
        id served = [schemeClass(host) new];
        objc_setAssociatedObject(served, folderKey(), folder, OBJC_ASSOCIATION_COPY_NONATOMIC);
        if (logEnv) objc_setAssociatedObject(served, logKey(), @(logEnv), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [c setURLSchemeHandler:served forURLScheme:scheme];   // the configuration keeps it
    }
    WKWebView *w = [[WKWebView alloc] initWithFrame:host.bounds configuration:c];
    w.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [host addSubview:w];
    return w;
}

// the view is going: the page can no longer reach it
inline void drop(WKWebView *w, NSString *message) {
    [w.configuration.userContentController removeScriptMessageHandlerForName:message];
}

// a parameter listener that does nothing, for a window whose clock reads the knobs itself (Frost Acoustic, Frost Vocals):
// AUListenerCreate still wants one
inline void paramHeard(void *, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {}

}  // namespace frost::web

// the class a web window declares for its host and its host test: made for an AU, told when the AU goes, handed the
// page's messages, and asked for its web view and the page's state (the test reads both)
#define FROST_WEB_VIEW_CLASS(cls) \
    @interface cls : NSView \
    - (instancetype)initWithAU:(AudioUnit)au; \
    - (void)auGone:(void *)au; \
    - (void)message:(NSDictionary *)m; \
    - (WKWebView *)webView; \
    - (NSDictionary *)pageState; \
    @end
