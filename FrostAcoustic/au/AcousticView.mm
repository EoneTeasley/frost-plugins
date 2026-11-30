// FROST ACOUSTIC's window: web/index.html (the guitar in 3D) in a web view (FrostSuite kit/web_view.h), served from the
// bundle's Resources/web through a private URL scheme (frostacoustic://app/...), so the page's modules and the model load
// the way a web server serves them with nothing listening on a port. FROST_ACOUSTIC_WEB (a folder) serves another copy, for
// the host test; FROST_ACOUSTIC_LOG logs each file the page asks for.
// The page's messages (web/page.js says them): ready, note (sent to the plugin as MIDI, the way FL sends a key), param and
// gesture (through the kit's setParam/gesture, so FL hears the knob move), model. 30 times a second the window sends the
// page every key's level and the knobs.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include "ac_params.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)
#include "../../FrostSuite/kit/web_view.h"      // the page's messages and the private scheme (SUITE.md rule 6)

#define VIEW_CLASS FrostAcousticView_1
#define FACTORY_CLASS FrostAcousticViewFactory_1

static const CGFloat kW = 1200, kH = 760;

static NSString *webFolder() {
    const char *e = getenv("FROST_ACOUSTIC_WEB"); if (e && *e) return @(e);
    NSBundle *b = [NSBundle bundleWithIdentifier:@"com.frostmilano.frostacoustic"];
    return [b.resourcePath stringByAppendingPathComponent:@"web"];
}

FROST_WEB_VIEW_CLASS(VIEW_CLASS)   // kit/web_view.h

@implementation VIEW_CLASS {
    AudioUnit _au;
    frost::live::Ticket _ticket;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _last;
    WKWebView *_web;
    bool _ready, _infoReady;
    NSString *_modelWhy;      // nil until the page has loaded the model; @"" when it did
    int _notesSent;
    double _infoAt;
}
- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kW, kH)])) return nil;
    _au = au; _ticket = frost::live::ticket(au);
    frost::liveview::add(self);
    AUEventListenerCreate(frost::web::paramHeard, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.05, 0.05, &_listener);
    __weak VIEW_CLASS *weakSelf = self;
    _web = frost::web::make(self, @"frostAcoustic", ^(NSDictionary *msg) { [weakSelf message:msg]; },
                            @"frostacoustic", ^NSString *{ return webFolder(); }, "FROST_ACOUSTIC_LOG");
    [_web setValue:@NO forKey:@"drawsBackground"];
    [_web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"frostacoustic://app/index.html"]]];
    return self;
}
- (WKWebView *)webView { return _web; }
- (NSDictionary *)pageState { return @{@"ready": @(_ready), @"info": @(_infoReady), @"model": _modelWhy ?: [NSNull null], @"notes": @(_notesSent)}; }
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r { [[NSColor colorWithSRGBRed:0.063 green:0.071 blue:0.09 alpha:1] setFill]; NSRectFill(r); }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick), 30); }
- (void)auGone:(void *)u { frost::liveview::auGone(u, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); frost::web::drop(_web, @"frostAcoustic"); }

- (void)js:(NSString *)code { [_web evaluateJavaScript:code completionHandler:nil]; }
- (void)message:(NSDictionary *)m {
    NSString *cmd = m[@"cmd"];
    if ([cmd isEqualToString:@"ready"]) { _ready = true; _infoReady = false; [self sendInfo]; return; }
    if ([cmd isEqualToString:@"model"]) { _modelWhy = [m[@"ok"] boolValue] ? @"" : ([m[@"why"] description] ?: @"?"); return; }
    if ([cmd isEqualToString:@"note"]) {
        int key = [m[@"key"] intValue], vel = [m[@"vel"] intValue];
        if (key < 0 || key > 127) return;
        vel = std::max(0, std::min(127, vel));
        AudioUnit u = _au;
        frost::live::with(_ticket, [&] { MusicDeviceMIDIEvent(u, vel ? 0x90 : 0x80, (UInt32)key, (UInt32)(vel ? vel : 64), 0); });
        _notesSent++;
        return;
    }
    if ([cmd isEqualToString:@"param"]) {
        int p = [m[@"id"] intValue]; if (p < 0 || p >= kAcNumParams) return;
        float v = std::max(kAcParams[p].min, std::min(kAcParams[p].max, [m[@"value"] floatValue]));
        frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, v);
        return;
    }
    if ([cmd isEqualToString:@"gesture"]) {
        int p = [m[@"id"] intValue]; if (p < 0 || p >= kAcNumParams) return;
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, p, [m[@"begin"] boolValue]);
    }
}
// the body and its keys; sent when the page is ready, and again every half second until the recordings have loaded
- (void)sendInfo {
    AcInfo *info = new AcInfo(); UInt32 sz = sizeof *info; OSStatus r = -1; AudioUnit u = _au;
    frost::live::with(_ticket, [&] { r = AudioUnitGetProperty(u, kAcInfoProperty, kAudioUnitScope_Global, 0, info, &sz); });
    if (r == noErr) {
        NSString *j = @(info->json);
        [self js:[NSString stringWithFormat:@"window.frostAcoustic&&frostAcoustic.info(%@)", j]];
        _infoReady = ![j containsString:@"\"state\":\"loading\""];
    }
    delete info;
    _infoAt = CACurrentMediaTime();
}
- (void)tick {
    if (!_ready) return;
    if (!_infoReady && CACurrentMediaTime() - _infoAt > 0.5) [self sendInfo];
    AcLevels lv{}; UInt32 sz = sizeof lv; OSStatus r = -1; AudioUnit u = _au;
    float ps[kAcNumParams] = {};
    frost::live::with(_ticket, [&] {
        r = AudioUnitGetProperty(u, kAcLevelsProperty, kAudioUnitScope_Global, 0, &lv, &sz);
        for (int p = 0; p < kAcNumParams; p++) AudioUnitGetParameter(u, p, kAudioUnitScope_Global, 0, &ps[p]);
    });
    if (r != noErr) return;
    NSMutableString *s = [NSMutableString stringWithString:@"window.frostAcoustic&&frostAcoustic.tick(["];
    for (int k = 0; k < 128; k++) [s appendFormat:k ? @",%.4f" : @"%.4f", lv.key[k]];
    [s appendString:@"],["];
    for (int p = 0; p < kAcNumParams; p++) [s appendFormat:p ? @",%g" : @"%g", ps[p]];
    [s appendString:@"])"];
    [self js:s];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Acoustic"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
