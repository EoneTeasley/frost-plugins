// FROST VOCALS' window: the ice cave (web/index.html + web/page.js, three.js) in a web view (FrostSuite kit/web_view.h),
// served from the bundle's Resources/web through a private scheme (frostvocals://app/...). The same window, with one
// station, is Frost: Tune's, Frost: Vocal Double's and Frost: Deep Voice's own ("solo": the page shows that block alone; its knobs are the
// pedal adapter's, kit/pedal_au.hpp FROST_PEDAL_AU_WINDOW: knob i of the block is parameter i - 1, On is the last). FROST_VOCALS_WEB (a folder)
// serves another copy, for the host test; FROST_VOCALS_LOG logs each file the page asks for.
// The page's messages (web/page.js): ready, param and gesture (through the kit's setParam/gesture, so FL hears the knob
// move), preset (a starting point, through FL's own preset property), model. When the page is ready the window sends it
// the knob table (frostvocals::params(), one source); 30 times a second every knob's value AND the words for it (the
// booth knobs' words are Frost Reverb's own, fxWord) and the meters (au/vocals_view.h).
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>
#include <string>
#include "vocals_view.h"
#include "../src/frostvocals.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized (SUITE.md rule 1)
#include "../../FrostSuite/kit/web_view.h"      // the page's messages and the private scheme (SUITE.md rule 6)

// (these must match au/vocals_view.h's strings; bump both when the window changes)
#define VIEW_CLASS FrostVocalsView_3
#define FACTORY_CLASS FrostVocalsViewFactory_3
#define TUNE_FACTORY_CLASS FrostTuneViewFactory_3
#define DOUBLE_FACTORY_CLASS FrostVocalDoubleViewFactory_3
#define DEEP_FACTORY_CLASS FrostDeepVoiceViewFactory_3

// a solo window's block: its knob count in the pedal (the footswitch On comes after them)
static int soloCount(int solo) {
    return solo == frostvocals::sTune ? (int)vocaltune::kInfo.paramCount : solo == frostvocals::sDouble ? (int)vocaldouble::kInfo.paramCount
         : solo == frostvocals::sDeep ? (int)vocaldeep::kInfo.paramCount : 0;
}

static const CGFloat kW = 1200, kH = 760;

static NSString *webFolder() {
    const char *e = getenv("FROST_VOCALS_WEB"); if (e && *e) return @(e);
    NSBundle *b = [NSBundle bundleWithIdentifier:@kVocalsBundleID];
    return [b.resourcePath stringByAppendingPathComponent:@"web"];
}

// the words for a knob's value, as the window shows them under the knob
static std::string words(const frostvocals::RackParam &p, float v) {
    using frost::Unit; char b[64] = {0};
    if (p.slot == frostvocals::sEcho || p.slot == frostvocals::sReverb) {
        int i = p.id % frostvocals::kPerSlot - 1;
        if (i >= 0) { const FxSpec &s = kSpecs[p.slot == frostvocals::sEcho ? kEcho : kReverb]; const FxParam &q = s.p[i];
            fxWord(q, fxFromHost(q, v), b, sizeof b); return b; }
    }
    if (p.slot == frostvocals::sGlobal && p.name == "Order") { char t[160]; frostvocals::orderText((int)std::lround(v), t, sizeof t); return t; }
    if (p.choices) { int k = std::clamp((int)std::lround(v - p.min), 0, (int)(p.max - p.min)); return p.choices[k]; }
    auto hz = [&](double f) { if (f >= 1000) snprintf(b, sizeof b, f >= 10000 ? "%.1f kHz" : "%.2f kHz", f / 1000); else snprintf(b, sizeof b, "%d Hz", (int)std::lround(f)); };
    switch (p.unit) {
        case Unit::Switch: return v >= 0.5f ? "ON" : "OFF";
        case Unit::Percent: snprintf(b, sizeof b, "%d%%", (int)std::lround(v)); break;
        case Unit::Decibels:   // CLIP and LIMIT at 0 are off (2026-11-26: "+0.0 dB" on CLIP read as an amount)
            if (p.slot == frostvocals::sGlobal && (p.name == "Clip" || p.name == "Limit") && v <= 0.05f) return "OFF";
            snprintf(b, sizeof b, "%+.1f dB", v); break;
        case Unit::Milliseconds: if (p.slot == frostvocals::sTune && v < 0.5f) return "INSTANT"; snprintf(b, sizeof b, "%d ms", (int)std::lround(v)); break;
        case Unit::Hertz:
            if (p.slot == frostvocals::sFilter && ((p.name == "Low cut" && v <= 20.5f) || (p.name == "High cut" && v >= 19950.f))) return "OFF";
            hz(v); break;
        default:
            if (p.name == "Transpose" || p.name == "Pitch") { int s = (int)std::lround(v); snprintf(b, sizeof b, s ? "%+d semitones" : "NONE", s); }
            else if (p.name == "Reference" || p.name == "Detune") snprintf(b, sizeof b, "%s%d cents", p.name == "Reference" && v > 0 ? "+" : "", (int)std::lround(v));
            else snprintf(b, sizeof b, "%g", v);
    }
    return b;
}
static NSString *jsonString(const std::string &s) {
    NSData *d = [NSJSONSerialization dataWithJSONObject:@[@(s.c_str())] options:0 error:nil];
    NSString *a = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
    return [a substringWithRange:NSMakeRange(1, a.length - 2)];
}

FROST_WEB_VIEW_CLASS(VIEW_CLASS)   // kit/web_view.h

@implementation VIEW_CLASS {
    AudioUnit _au;
    frost::live::Ticket _ticket;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _last;
    WKWebView *_web;
    bool _ready;
    NSString *_modelWhy;
    int _paramsSent, _presetsSent;
    int _solo;   // -1: the rack; else the one block this plugin is (Frost: Tune, Frost: Vocal Double)
}
// the plugin's own parameter for the rack's id (slot x 100 + index), or -1 if this window does not have it
- (int)auId:(int)rackId {
    if (_solo < 0) return rackId;
    if (rackId / frostvocals::kPerSlot != _solo) return -1;
    int i = rackId % frostvocals::kPerSlot; return i == 0 ? soloCount(_solo) : i - 1;
}
- (bool)has:(const frostvocals::RackParam &)p { return _solo < 0 || p.slot == _solo; }
- (instancetype)initWithAU:(AudioUnit)au { return [self initWithAU:au solo:-1]; }
- (instancetype)initWithAU:(AudioUnit)au solo:(int)solo {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kW, kH)])) return nil;
    _au = au; _solo = solo; _ticket = frost::live::ticket(au);
    frost::liveview::add(self);
    AUEventListenerCreate(frost::web::paramHeard, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.05, 0.05, &_listener);
    __weak VIEW_CLASS *weakSelf = self;
    _web = frost::web::make(self, @"frostVocals", ^(NSDictionary *msg) { [weakSelf message:msg]; },
                            @"frostvocals", ^NSString *{ return webFolder(); }, "FROST_VOCALS_LOG");
    [_web setValue:@NO forKey:@"drawsBackground"];
    [_web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"frostvocals://app/index.html"]]];
    return self;
}
- (WKWebView *)webView { return _web; }
- (NSDictionary *)pageState { return @{@"ready": @(_ready), @"model": _modelWhy ?: [NSNull null], @"params": @(_paramsSent), @"presets": @(_presetsSent), @"solo": @(_solo)}; }
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r { [[NSColor colorWithSRGBRed:0.035 green:0.045 blue:0.06 alpha:1] setFill]; NSRectFill(r); }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick), 30); }
- (void)auGone:(void *)u { frost::liveview::auGone(u, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); frost::web::drop(_web, @"frostVocals"); }

- (void)js:(NSString *)code { [_web evaluateJavaScript:code completionHandler:nil]; }
- (void)message:(NSDictionary *)m {
    NSString *cmd = m[@"cmd"];
    if ([cmd isEqualToString:@"ready"]) { _ready = true; [self sendInfo]; [self tick]; return; }
    if ([cmd isEqualToString:@"model"]) { _modelWhy = [m[@"ok"] boolValue] ? @"" : ([m[@"why"] description] ?: @"?"); return; }
    if ([cmd isEqualToString:@"param"]) {
        int id = [m[@"id"] intValue], i = frostvocals::indexOfId(id), a = [self auId:id]; if (i < 0 || a < 0) return;
        const auto &p = frostvocals::params()[i];
        float v = std::clamp([m[@"value"] floatValue], p.min, p.max);
        frost::liveview::setParam(_au, _listener, (__bridge void *)self, a, v);
        _paramsSent++;
        return;
    }
    if ([cmd isEqualToString:@"order"] && _solo < 0) {   // the ORDER strip: words, turned into Order's number here (frostvocals::orderFromText)
        NSString *w = m[@"words"]; int k = [w isKindOfClass:NSString.class] ? frostvocals::orderFromText(w.UTF8String) : -1; if (k < 0) return;
        int id = frostvocals::idOf(frostvocals::sGlobal, frostvocals::gOrder);
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, id, true);
        frost::liveview::setParam(_au, _listener, (__bridge void *)self, id, (float)k);
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, id, false);
        _paramsSent++;
        return;
    }
    if ([cmd isEqualToString:@"gesture"]) {
        int id = [m[@"id"] intValue], a = [self auId:id]; if (frostvocals::indexOfId(id) < 0 || a < 0) return;
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, a, [m[@"begin"] boolValue]);
        return;
    }
    if ([cmd isEqualToString:@"preset"] && _solo < 0) {   // a starting point, the way FL picks one from its preset menu
        int n = [m[@"n"] intValue]; const auto &sp = frostvocals::startingPoints();
        if (n < 0 || n >= (int)sp.size()) return;
        AudioUnit u = _au; OSStatus r = -1;
        frost::live::with(_ticket, [&] {
            AUPreset pr{(SInt32)n, CFStringCreateWithCString(nullptr, sp[n].name, kCFStringEncodingUTF8)};
            r = AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
            CFRelease(pr.presetName);
            // FL redraws its own knob list from these
            for (const auto &p : frostvocals::params()) {
                AudioUnitParameter ap{u, (AudioUnitParameterID)p.id, kAudioUnitScope_Global, 0};
                AUParameterListenerNotify(nullptr, nullptr, &ap);
            }
        });
        if (r == noErr) _presetsSent++;
        [self tick];
    }
}
// the knob table, the blocks and the starting points: once, when the page is ready
- (void)sendInfo {
    std::string j = "{\"params\":[";
    bool first = true;
    for (const auto &p : frostvocals::params()) {
        if (![self has:p]) continue;
        char b[256];
        snprintf(b, sizeof b, "%s{\"id\":%d,\"slot\":%d,\"min\":%g,\"max\":%g,\"def\":%g,\"unit\":%d,\"name\":", first ? "" : ",", p.id, p.slot, p.min, p.max, p.def, (int)p.unit);
        j += b; j += jsonString(p.name).UTF8String;
        if (p.choices) {
            j += ",\"choices\":[";
            for (int k = 0; k <= (int)(p.max - p.min); k++) { if (k) j += ","; j += jsonString(p.choices[k]).UTF8String; }
            j += "]";
        }
        j += "}"; first = false;
    }
    char sb[32]; snprintf(sb, sizeof sb, "],\"solo\":%d", _solo); j += sb;
    j += ",\"slots\":[";
    bool firstSlot = true;
    for (int s = 0; s < frostvocals::kNumSlots; s++) {
        int slot = frostvocals::kChainOrder[s];
        if (_solo >= 0 && slot != _solo) continue;
        char b[64]; snprintf(b, sizeof b, "%s{\"slot\":%d,\"word\":", firstSlot ? "" : ",", slot); j += b; firstSlot = false;
        j += jsonString(frostvocals::slotWord(slot)).UTF8String; j += ",\"name\":"; j += jsonString(frostvocals::slotName(slot)).UTF8String; j += "}";
    }
    j += "],\"starts\":[";
    const auto &sp = frostvocals::startingPoints();
    for (std::size_t i = 0; i < (_solo < 0 ? sp.size() : 0); i++) {
        if (i) j += ",";
        j += "{\"name\":"; j += jsonString(sp[i].name).UTF8String; j += ",\"about\":"; j += jsonString(sp[i].about).UTF8String; j += "}";
    }
    j += "]}";
    [self js:[NSString stringWithFormat:@"window.frostVocals&&frostVocals.info(%s)", j.c_str()]];
}
- (void)tick {
    if (!_ready) return;
    const auto &ps = frostvocals::params();
    std::vector<float> vals(ps.size(), 0.f); VocalsMeters mt{}; UInt32 sz = sizeof mt; OSStatus r = -1; AudioUnit u = _au;
    AUPreset cur{-1, nullptr}; UInt32 csz = sizeof cur; OSStatus rc = -1; int solo = _solo;
    std::vector<int> ids(ps.size()); for (std::size_t i = 0; i < ps.size(); i++) ids[i] = [self auId:ps[i].id];
    if (solo >= 0) { mt.inPeak = mt.outPeak = -1; }
    frost::live::with(_ticket, [&] {
        r = solo < 0 ? AudioUnitGetProperty(u, kVocalsMetersProperty, kAudioUnitScope_Global, 0, &mt, &sz) : noErr;   // the pedals have no meters
        for (std::size_t i = 0; i < ps.size(); i++) if (ids[i] >= 0) AudioUnitGetParameter(u, ids[i], kAudioUnitScope_Global, 0, &vals[i]);
        if (solo < 0) rc = AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &cur, &csz);
    });
    if (r != noErr) return;
    if (rc == noErr && cur.presetName) CFRelease(cur.presetName);
    std::string s = "window.frostVocals&&frostVocals.tick([";
    bool firstV = true;
    for (std::size_t i = 0; i < ps.size(); i++) {
        if (ids[i] < 0) continue;
        char b[96]; snprintf(b, sizeof b, "%s[%d,%g,", firstV ? "" : ",", ps[i].id, vals[i]); s += b; firstV = false;
        s += jsonString(words(ps[i], vals[i])).UTF8String; s += "]";
    }
    char b[240];
    snprintf(b, sizeof b, "],{\"in\":%.4f,\"out\":%.4f,\"voiced\":%d,\"heard\":%.3f,\"sung\":%.3f,\"echo\":%.4f,\"squeeze\":%.2f,\"preset\":%d})",
             mt.inPeak, mt.outPeak, mt.voiced > 0.5f ? 1 : 0, mt.heardMidi, mt.sungMidi, mt.echoSeconds, mt.squeezeDb, rc == noErr ? (int)cur.presetNumber : -1);
    s += b;
    [self js:@(s.c_str())];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Vocals"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au], 1.0); }   // never smaller than drawn: its smallest words are 13 px there
@end

// Frost: Tune and Frost: Vocal Double: the cave with their one station
@interface TUNE_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation TUNE_FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Tune"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au solo:frostvocals::sTune], 1.0); }
@end
@interface DOUBLE_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation DOUBLE_FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Vocal Double"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au solo:frostvocals::sDouble], 1.0); }
@end
@interface DEEP_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation DEEP_FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Deep Voice"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au solo:frostvocals::sDeep], 1.0); }
@end
