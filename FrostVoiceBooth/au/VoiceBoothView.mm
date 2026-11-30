// FROST VOICE BOOTH's window: the voice booth itself (FrostMilano elgin-astra/scripts/voice-booth, the ONE booth) in a web
// view, recording the FL mixer track the plugin sits on.
//
// The page is the booth's own page from the booth's own server, which this window starts if it is not running:
//   node <bundle>/Contents/Resources/voice-booth/server.mjs <port> [--set <folder>]...   (BOOTH_CQ=off: no mixer link here)
// with every set folder in ~/Library/Application Support/Frost Voice Booth/sets/ (a set added there later restarts the
// server this window started, by its own PID). The bundle's copy of the booth is taken from origin/main by au/build.sh.
// The page sees window.webkit.messageHandlers.frostBooth and records through it (index.html "IN FL STUDIO"):
//   {cmd:'start', path}  the recorder arms (refused if FL is not sending this track sound)
//   {cmd:'stop', path}   the recorder writes the take as a WAV; this window POSTs it to <server><path>, exactly as the
//                        page would, and replies with the server's answer (the take's file name)
// and the window pushes the track's level to the page's meter. A take whose POST fails is kept in
// ~/Music/Voice booth takes/unsent/ and the page says where. Closing the window mid-take stops it and still sends it.
// He is colour-blind: the only words this window draws itself (starting, or why the booth is not there) are plain text.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "vb_params.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include <signal.h>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)
#include "../../FrostSuite/kit/web_view.h"      // the page's messages (SUITE.md rule 6)

#define VIEW_CLASS FrostVoiceBoothView_1
#define FACTORY_CLASS FrostVoiceBoothViewFactory_1

static const CGFloat kW = 1280, kH = 720;

// ---------------------------------------------------------------- where things are (each can be set by the environment, for the host test)
static NSString *env(const char *k) { const char *v = getenv(k); return v && *v ? @(v) : nil; }
static int boothPort() { NSString *p = env("FROST_BOOTH_PORT"); return p ? p.intValue : 5201; }
static NSString *appSupport() { return env("FROST_BOOTH_HOME") ?: [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/Frost Voice Booth"]; }
static NSString *setsFolder() { return env("FROST_BOOTH_SETS") ?: [appSupport() stringByAppendingPathComponent:@"sets"]; }
static NSString *boothFolder() {
    NSString *e = env("FROST_BOOTH_DIR"); if (e) return e;
    NSBundle *b = [NSBundle bundleWithIdentifier:@"com.frostmilano.frostvoicebooth"];
    return [b.resourcePath stringByAppendingPathComponent:@"voice-booth"];
}
static NSString *nodePath() {
    NSString *e = env("FROST_BOOTH_NODE"); if (e) return e;
    for (NSString *p in @[@"/opt/homebrew/bin/node", @"/usr/local/bin/node",
                          [NSHomeDirectory() stringByAppendingPathComponent:@".cache/node22-portable/node-v22.23.3-darwin-arm64/bin/node"]])
        if ([[NSFileManager defaultManager] isExecutableFileAtPath:p]) return p;
    return nil;
}
static NSString *origin() { return [NSString stringWithFormat:@"http://127.0.0.1:%d", boothPort()]; }
static NSString *pidFile() { return [appSupport() stringByAppendingPathComponent:[NSString stringWithFormat:@"server-%d.pid", boothPort()]]; }

// every set folder (a folder with a set.json) and its id, in name order
static NSArray<NSArray *> *setFolders() {
    NSMutableArray *out = [NSMutableArray array];
    NSArray *names = [[[NSFileManager defaultManager] contentsOfDirectoryAtPath:setsFolder() error:nil] sortedArrayUsingSelector:@selector(compare:)];
    for (NSString *n in names) {
        NSString *dir = [setsFolder() stringByAppendingPathComponent:n];
        NSData *d = [NSData dataWithContentsOfFile:[dir stringByAppendingPathComponent:@"set.json"]];
        NSDictionary *j = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
        if ([j isKindOfClass:NSDictionary.class] && [j[@"id"] isKindOfClass:NSString.class]) [out addObject:@[dir.stringByResolvingSymlinksInPath, j[@"id"]]];
    }
    return out;
}
// GET /sets: the ids the server offers, or nil if nothing answered (blocking; never on the main thread)
static NSSet *serverSets(double timeout) {
    NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:[origin() stringByAppendingString:@"/sets"]]];
    r.timeoutInterval = timeout; r.cachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
    __block NSSet *ids = nil; dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [[[NSURLSession sharedSession] dataTaskWithRequest:r completionHandler:^(NSData *d, NSURLResponse *resp, NSError *e) {
        NSArray *a = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
        if ([a isKindOfClass:NSArray.class]) { NSMutableSet *s = [NSMutableSet set]; for (NSDictionary *x in a) if (x[@"id"]) [s addObject:x[@"id"]]; ids = s; }
        dispatch_semaphore_signal(done);
    }] resume];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, (int64_t)((timeout + 1) * NSEC_PER_SEC)));
    return ids;
}
// the server this plugin started on this port, if it is still that process (its command line names our server.mjs)
static pid_t ourServer() {
    pid_t pid = [[NSString stringWithContentsOfFile:pidFile() encoding:NSUTF8StringEncoding error:nil] intValue];
    if (pid <= 0 || kill(pid, 0) != 0) return 0;
    NSTask *ps = [NSTask new]; ps.launchPath = @"/bin/ps"; ps.arguments = @[@"-o", @"command=", @"-p", [NSString stringWithFormat:@"%d", pid]];
    NSPipe *o = [NSPipe pipe]; ps.standardOutput = o; ps.standardError = [NSFileHandle fileHandleWithNullDevice];
    @try { [ps launch]; [ps waitUntilExit]; } @catch (NSException *) { return 0; }
    NSString *cmd = [[NSString alloc] initWithData:[o.fileHandleForReading readDataToEndOfFile] encoding:NSUTF8StringEncoding];
    return [cmd containsString:[boothFolder() stringByAppendingPathComponent:@"server.mjs"]] ? pid : 0;
}
// make sure the booth answers on the port with every set; returns nil, or why not in words (blocking)
static NSString *ensureServer(NSString **firstSet) {
    NSArray *sets = setFolders();
    *firstSet = sets.count ? sets[0][1] : nil;
    NSSet *have = serverSets(1.5);
    bool missing = false; for (NSArray *s in sets) if (![have containsObject:s[1]]) missing = true;
    if (have && !missing) return nil;
    if (have && missing) {
        pid_t pid = ourServer();
        if (!pid) return nil;   // somebody else's booth on this port: use it as it is
        kill(pid, SIGTERM);     // ours, started before a set was added: start it again with every set
        for (int k = 0; k < 30 && serverSets(0.3); k++) usleep(100000);
    }
    NSString *node = nodePath(), *server = [boothFolder() stringByAppendingPathComponent:@"server.mjs"];
    if (!node) return @"Node is not installed on this Mac, so the booth cannot start.";
    if (![[NSFileManager defaultManager] fileExistsAtPath:server]) return [@"The booth's files are missing from the plugin: " stringByAppendingString:server];
    NSMutableArray *args = [NSMutableArray arrayWithObjects:server, [NSString stringWithFormat:@"%d", boothPort()], nil];
    if (NSString *t = env("FROST_BOOTH_TAKES")) [args addObject:t];
    for (NSArray *s in sets) { [args addObject:@"--set"]; [args addObject:s[0]]; }
    NSMutableDictionary *e = [NSProcessInfo.processInfo.environment mutableCopy];
    e[@"BOOTH_CQ"] = @"off";
    [[NSFileManager defaultManager] createDirectoryAtPath:appSupport() withIntermediateDirectories:YES attributes:nil error:nil];
    NSString *logPath = env("FROST_BOOTH_LOG") ?: [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/Frost Voice Booth.log"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:logPath]) [[NSFileManager defaultManager] createFileAtPath:logPath contents:nil attributes:nil];
    NSFileHandle *log = [NSFileHandle fileHandleForWritingAtPath:logPath]; [log seekToEndOfFile];
    NSTask *t = [NSTask new]; t.launchPath = node; t.arguments = args; t.environment = e;
    t.standardOutput = log; t.standardError = log; t.standardInput = [NSFileHandle fileHandleWithNullDevice];
    @try { [t launch]; } @catch (NSException *x) { return [@"The booth would not start: " stringByAppendingString:x.reason ?: @"?"]; }
    [[NSString stringWithFormat:@"%d\n", t.processIdentifier] writeToFile:pidFile() atomically:YES encoding:NSUTF8StringEncoding error:nil];
    for (int k = 0; k < 50; k++) { if (serverSets(0.3)) return nil; usleep(200000); }
    return [@"The booth started but did not answer. Its log: " stringByAppendingString:logPath];
}

// ---------------------------------------------------------------- the window
@interface VIEW_CLASS : NSView
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
- (void)message:(NSDictionary *)m;
- (WKWebView *)webView;
- (NSString *)boothState;
@end

// send a finished WAV to the booth (no view needed: it also runs after the window has closed)
static void sendTake(NSString *wavPath, NSString *path, void (^done)(NSDictionary *reply)) {
    NSData *data = [NSData dataWithContentsOfFile:wavPath];
    NSURL *url = [NSURL URLWithString:[origin() stringByAppendingString:path ?: @""]];
    if (!data || !url || ![path hasPrefix:@"/take/"]) { done(@{@"ok": @NO, @"why": @"the take was not saved (nothing to send)"}); return; }
    NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:url];
    r.HTTPMethod = @"POST"; r.HTTPBody = data; r.timeoutInterval = 30; [r setValue:@"audio/wav" forHTTPHeaderField:@"content-type"];
    [[[NSURLSession sharedSession] dataTaskWithRequest:r completionHandler:^(NSData *d, NSURLResponse *resp, NSError *e) {
        NSInteger code = [resp isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse *)resp).statusCode : 0;
        id name = d ? [NSJSONSerialization JSONObjectWithData:d options:NSJSONReadingFragmentsAllowed error:nil] : nil;
        NSDictionary *reply;
        if (code == 200 && [name isKindOfClass:NSString.class]) reply = @{@"ok": @YES, @"name": name};
        else {   // keep it: never lose a take because the booth did not answer
            NSString *key = [[[path substringFromIndex:6] componentsSeparatedByString:@"?"] firstObject];
            NSString *dir = [NSHomeDirectory() stringByAppendingPathComponent:@"Music/Voice booth takes/unsent"];
            [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
            NSString *to = [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@--%lld.wav", key, (long long)(NSDate.date.timeIntervalSince1970 * 1000)]];
            [data writeToFile:to atomically:YES];
            reply = @{@"ok": @NO, @"why": [NSString stringWithFormat:@"the booth did not take it, so it is kept in Voice booth takes/unsent (%@)", e.localizedDescription ?: @(code).stringValue]};
        }
        dispatch_async(dispatch_get_main_queue(), ^{ done(reply); });
    }] resume];
}

@implementation VIEW_CLASS {
    AudioUnit _au;
    frost::live::Ticket _ticket;
    AUEventListenerRef _listener;   // none (no knobs); kept for the kit's teardown helpers
    NSTimer *_timer;
    double _last;
    WKWebView *_web;
    NSTextField *_words;
    NSString *_state;               // for the host test: "starting", "page", "error: ..."
    NSNumber *_stopId;              // the page's stop message waiting for the WAV
    NSString *_stopPath, *_startPath;
    double _stopAt;
    bool _recording;
}
- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kW, kH)])) return nil;
    _au = au; _ticket = frost::live::ticket(au); _state = @"starting";
    frost::liveview::add(self);
    __weak VIEW_CLASS *weak = self;
    _web = frost::web::make(self, @"frostBooth", ^(NSDictionary *m) { [weak message:m]; });
    _web.hidden = YES;
    _words = [NSTextField wrappingLabelWithString:@"Starting the voice booth…"];
    _words.font = [NSFont systemFontOfSize:22 weight:NSFontWeightSemibold]; _words.textColor = NSColor.whiteColor;
    _words.frame = NSMakeRect(60, kH / 2 - 60, kW - 120, 120); _words.alignment = NSTextAlignmentCenter;
    [self addSubview:_words];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSString *first = nil, *why = ensureServer(&first);
        dispatch_async(dispatch_get_main_queue(), ^{ [weak booth:why first:first]; });
    });
    return self;
}
- (void)booth:(NSString *)why first:(NSString *)first {
    if (why) { _state = [@"error: " stringByAppendingString:why]; _words.stringValue = why; return; }
    NSString *u = origin(); u = first ? [u stringByAppendingFormat:@"/?set=%@", [first stringByAddingPercentEncodingWithAllowedCharacters:NSCharacterSet.URLQueryAllowedCharacterSet]] : [u stringByAppendingString:@"/"];
    [_web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:u]]];
    _web.hidden = NO; _words.hidden = YES; _state = @"page";
}
- (WKWebView *)webView { return _web; }
- (NSString *)boothState { return _state; }
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r { [[NSColor colorWithSRGBRed:0.07 green:0.08 blue:0.11 alpha:1] setFill]; NSRectFill(r); }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

- (void)viewWillMoveToWindow:(NSWindow *)w { if (!w) [self closeOut]; frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick), 20); }
- (void)auGone:(void *)u { frost::liveview::auGone(u, _ticket, _au, _listener, _timer); }
- (void)dealloc { [self closeOut]; frost::liveview::dropAU(_listener, _timer); frost::web::drop(_web, @"frostBooth"); }

// ---- talking to the recorder
- (bool)command:(uint32_t)c {
    OSStatus r = -1; AudioUnit u = _au;
    frost::live::with(_ticket, [&] { r = AudioUnitSetProperty(u, kVbCommandProperty, kAudioUnitScope_Global, 0, &c, sizeof c); });
    return r == noErr;
}
- (bool)status:(VbStatus *)s {
    OSStatus r = -1; AudioUnit u = _au; UInt32 sz = sizeof *s;
    frost::live::with(_ticket, [&] { r = AudioUnitGetProperty(u, kVbStatusProperty, kAudioUnitScope_Global, 0, s, &sz); });
    return r == noErr;
}
- (void)reply:(NSNumber *)rid with:(NSDictionary *)o {
    if (!rid) return;
    NSData *j = [NSJSONSerialization dataWithJSONObject:o options:0 error:nil];
    NSString *js = [NSString stringWithFormat:@"window.frostPluginReply&&frostPluginReply(%@,%@)", rid, [[NSString alloc] initWithData:j encoding:NSUTF8StringEncoding]];
    [_web evaluateJavaScript:js completionHandler:nil];
}
- (void)message:(NSDictionary *)m {
    NSNumber *rid = [m[@"id"] isKindOfClass:NSNumber.class] ? m[@"id"] : nil;
    NSString *cmd = m[@"cmd"], *path = [m[@"path"] isKindOfClass:NSString.class] ? m[@"path"] : nil;
    VbStatus s{};
    if ([cmd isEqualToString:@"start"]) {
        if (![self status:&s]) { [self reply:rid with:@{@"ok": @NO, @"why": @"the plugin has gone: open it again from the mixer"}]; return; }
        if (s.sinceAudio > 1.0) { [self reply:rid with:@{@"ok": @NO, @"why": @"FL isn't sending this mixer track any sound. Check FL's audio is on and the track's input is set."}]; return; }
        if (![self command:kVbStart]) { [self status:&s]; [self reply:rid with:@{@"ok": @NO, @"why": @(s.why[0] ? s.why : "the recorder would not start")}]; return; }
        _recording = true; _startPath = path;
        [self reply:rid with:@{@"ok": @YES}];
    } else if ([cmd isEqualToString:@"stop"]) {
        if (!_recording) { [self reply:rid with:@{@"ok": @NO, @"why": @"it was not recording"}]; return; }
        _recording = false; _stopId = rid; _stopPath = path ?: _startPath; _stopAt = CACurrentMediaTime();
        [self command:kVbStop];
        [self tick];
    }
}
// 20 a second: the meter, and a stopped take waiting for its WAV
- (void)tick {
    VbStatus s{};
    if (![self status:&s]) return;
    if (!_web.hidden) [_web evaluateJavaScript:[NSString stringWithFormat:@"window.frostPluginLevel&&frostPluginLevel(%.4f)", s.level] completionHandler:nil];
    if (!_stopPath) return;
    if (s.state == 3 || s.state == 4 || CACurrentMediaTime() - _stopAt > 15) {
        NSNumber *rid = _stopId; NSString *path = _stopPath; _stopId = nil; _stopPath = nil;
        if (s.state != 3) { [self command:kVbClear]; [self reply:rid with:@{@"ok": @NO, @"why": @(s.why[0] ? s.why : "the take was not written")}]; return; }
        double secs = s.seconds; float peak = s.peak; frost::live::Ticket tk = _ticket; AudioUnit u = _au;
        __weak VIEW_CLASS *weak = self;
        sendTake(@(s.path), path, ^(NSDictionary *reply) {
            uint32_t c = kVbClear;
            frost::live::with(tk, [&] { AudioUnitSetProperty(u, kVbCommandProperty, kAudioUnitScope_Global, 0, &c, sizeof c); });
            NSMutableDictionary *r = [reply mutableCopy]; r[@"seconds"] = @(secs); r[@"peak"] = @(peak);
            [weak reply:rid with:r];
        });
    }
}
// the window is closing: a take still recording is stopped and sent; nothing waits on the page any more
- (void)closeOut {
    if (!_recording && !_stopPath) return;
    NSString *path = _stopPath ?: _startPath; _recording = false; _stopPath = nil; _stopId = nil;
    if (!path) return;
    [self command:kVbStop];
    frost::live::Ticket tk = _ticket; AudioUnit u = _au;
    VbStatus s{};
    for (int k = 0; k < 40; k++) { if (![self status:&s] || s.state == 3 || s.state == 4) break; usleep(25000); }
    if (s.state != 3) return;
    sendTake(@(s.path), path, ^(NSDictionary *) {
        uint32_t c = kVbClear;
        frost::live::with(tk, [&] { AudioUnitSetProperty(u, kVbCommandProperty, kAudioUnitScope_Global, 0, &c, sizeof c); });
    });
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Voice Booth"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
