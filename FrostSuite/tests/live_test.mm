// live_test: the kit's plugin-alive guard (kit/live_au.hpp) and window clock (kit/live_view.h), in one process, silent.
// No plugin, no host, no sound: fake plugin addresses, a real NSWindow, the real run loop.
//
// Build and run (from FrostSuite/tests):
//   clang++ -std=c++17 -fobjc-arc -fvisibility=hidden -arch arm64 -DLIVE_TEST_BUNDLE -bundle live_test.mm -o /tmp/<you>/live_pin.bundle
//   clang++ -std=c++17 -fobjc-arc -fvisibility=hidden -arch arm64 live_test.mm -framework AppKit -framework AudioToolbox \
//           -framework QuartzCore -o /tmp/<you>/live_test && /tmp/<you>/live_test /tmp/<you>/live_pin.bundle
// Controls: -DLIVE_AU_UNDER_TEST='"<another live_au.hpp>"' (e.g. the one before 2026-11-22: it must FAIL "address
// reuse"; the live_view part is skipped, it needs the Ticket) and -DLIVE_VIEW_UNDER_TEST='"<another live_view.h>"'.
// Prints one ok/FAIL line per check and "N ok, M failed"; exit 1 on any FAIL.
#ifdef LIVE_AU_UNDER_TEST
#include LIVE_AU_UNDER_TEST
#else
#include "../kit/live_au.hpp"
#endif

#ifdef LIVE_TEST_BUNDLE
// ---- the bundle the pin checks load: its own copy of the guard (hidden), born() pins THIS image
extern "C" __attribute__((visibility("default"))) void live_test_born(void *au) { frost::live::born(au); }
extern "C" __attribute__((visibility("default"))) void live_test_gone(void *au) { frost::live::gone(au); }
#else

#import <Foundation/Foundation.h>
#include <atomic>
#include <cstdio>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <mach-o/dyld.h>

static int fails = 0, passes = 0;
static void check(const char *what, bool ok, const std::string &more = "") {
    printf("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what, more.empty() ? "" : "  ", more.c_str()); ok ? passes++ : fails++;
}

// ---------------------------------------------------------------- the guard (live_au.hpp)
static std::atomic<int> hookCalls{0};
static void *hookSaw = nullptr;
static bool hookSawErased = false, hookWithRefused = false;
// a hook like every Frost view's but Frost EQ's: it only notes the address (the real ones dispatch_async to main)
static void queueingHook(void *au) {
    hookCalls++; hookSaw = au;
    hookSawErased = !frost::live::alive().count(au);
    hookWithRefused = !frost::live::with(au, [] {});
}

// what a window does to call its plugin: with the Ticket when the guard has one, else by address (all it had)
#ifdef FROST_LIVE_TICKETS
using WinRef = frost::live::Ticket;
static WinRef takeHandle(void *au) { return frost::live::ticket(au); }
#else
using WinRef = void *;
static WinRef takeHandle(void *au) { return au; }
#endif
static bool windowCalls(const WinRef &h, bool &ran) { ran = false; return frost::live::with(h, [&] { ran = true; }); }

static void guardChecks() {
    static char plugA[64];                    // a fake plugin; B is "born at A's freed address": the same pointer
    void *X = plugA;
    frost::live::onGone(queueingHook);
    frost::live::born(X);
    WinRef h = takeHandle(X);
    bool ran = false;
    check("control: the window's call runs while its plugin is alive", windowCalls(h, ran) && ran);
    check("with(au, f) runs f while alive (the API every plugin uses today)", frost::live::with(X, [&] { ran = true; }));
    check("with(nullptr, f) refuses", !frost::live::with((void *)nullptr, [] {}));

    // the lock: a gone() on another thread waits for a window call in flight
    std::atomic<bool> goneDone{false}; bool sawWaiting = false;
    std::thread t;
    frost::live::with(X, [&] {
        t = std::thread([&] { frost::live::gone(X); goneDone = true; });
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        sawWaiting = !goneDone;
    });
    t.join();
    check("gone() on another thread waits for the window call in flight", sawWaiting && goneDone);
    check("gone() calls the onGone hook once, with the address", hookCalls == 1 && hookSaw == X);
    check("the hook runs after the plugin is no longer alive (with refuses inside it)", hookSawErased && hookWithRefused);
    check("after gone: with(au, f) refuses", !frost::live::with(X, [] {}));
    check("after gone: the window's call refuses", !windowCalls(h, ran) && !ran);

    // ADDRESS REUSE: the hook only queued its work (as an async hop to main does); a NEW plugin is born at X
    frost::live::born(X);
    bool refused = !windowCalls(h, ran);
    check("ADDRESS REUSE: the old window's call refuses the new plugin born at its freed address", refused && !ran,
          refused ? "" : "it ran f on the new plugin, taking it for the old one");
    check("with(au, f) by address alone still accepts the new plugin (documented: address only)", frost::live::with(X, [] {}));
#ifdef FROST_LIVE_TICKETS
    frost::live::Ticket hB = frost::live::ticket(X);
    check("the new plugin's own ticket works and is a later birth", frost::live::with(hB, [] {}) && hB.birth > h.birth && hB.au == X);
    check("current(): the old ticket is over, the new one is current", !frost::live::current(h) && frost::live::current(hB));
    check("ticket() of an address with nothing alive is empty and refuses", [&] {
        static char other[8]; frost::live::Ticket e = frost::live::ticket(other);
        return !e.au && !e.birth && !frost::live::with(e, [] {}) && !frost::live::with(frost::live::Ticket{}, [] {}); }());
#endif
    frost::live::gone(X);
    frost::live::onGone(nullptr);
}

// ---------------------------------------------------------------- the pin (pinBinary, via born())
static bool imageLoaded(const char *path) {
    char want[PATH_MAX]; if (!realpath(path, want)) return false;
    for (uint32_t i = 0, n = _dyld_image_count(); i < n; i++) {
        const char *nm = _dyld_get_image_name(i); char got[PATH_MAX];
        if (nm && realpath(nm, got) && !strcmp(got, want)) return true;
    }
    return false;
}
static void pinChecks(const char *bundle) {
    if (!bundle) { check("pin checks: no bundle given (argv[1])", false); return; }
    // control: a copy that was never born is unmapped by one dlclose, so this check can see an unload at all
    std::string copy = std::string(bundle) + ".unpinned";
    std::string cmd = "cp -f '" + std::string(bundle) + "' '" + copy + "'";
    if (system(cmd.c_str()) != 0) { check("pin control: could not copy the bundle", false); return; }
    void *c = dlopen(copy.c_str(), RTLD_NOW | RTLD_LOCAL);
    bool cIn = c && imageLoaded(copy.c_str());
    if (c) dlclose(c);
    check("pin control: a bundle never born is unloaded by its one dlclose", cIn && !imageLoaded(copy.c_str()));

    void *h = dlopen(bundle, RTLD_NOW | RTLD_LOCAL);
    auto bornFn = h ? (void (*)(void *))dlsym(h, "live_test_born") : nullptr;
    auto goneFn = h ? (void (*)(void *))dlsym(h, "live_test_gone") : nullptr;
    if (!bornFn || !goneFn) { check("pin: bundle loads with live_test_born/gone", false, dlerror() ?: ""); return; }
    static char plug[8];
    bornFn(plug); goneFn(plug);
    dlclose(h);                                                     // the host lets it go, as it opened it
    check("pin: the host's own dlclose leaves the code mapped", imageLoaded(bundle));
    void *again = dlopen(bundle, RTLD_NOW | RTLD_NOLOAD);           // someone closes it once more than they opened it
    if (again) { dlclose(again); dlclose(again); }
    // a measurement, not a check: dyld on macOS 27.0.1 ignores RTLD_NODELETE, so an over-close unmaps it (kit/live_au.hpp)
    printf("note  an extra dlclose (more closes than opens): the code is %s\n", imageLoaded(bundle) ? "still mapped" : "UNMAPPED (RTLD_NODELETE ignored by this dyld)");
}

#ifndef LIVE_AU_UNDER_TEST
// ---------------------------------------------------------------- the window clock (live_view.h)
#ifdef LIVE_VIEW_UNDER_TEST
#include LIVE_VIEW_UNDER_TEST
#else
#include "../kit/live_view.h"
#endif

static void pump(double s, NSRunLoopMode mode = NSDefaultRunLoopMode) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:s];
    while ([until timeIntervalSinceNow] > 0) [[NSRunLoop currentRunLoop] runMode:mode beforeDate:until];
}
static void listenerProc(void *, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {}

@interface LiveTestView_1 : NSView {
@public
    AudioUnit _au;
    frost::live::Ticket _ticket;
    bool _useTicket;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _last;
    int _ticks, _gone;
    bool _goneOnMain;
}
@end
@implementation LiveTestView_1
- (instancetype)initWithAU:(void *)au ticket:(bool)useTicket {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, 200, 100)])) return nil;
    _au = (AudioUnit)au; _useTicket = useTicket; _ticket = frost::live::ticket(au);
    AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener);
    frost::liveview::add(self);
    return self;
}
- (void)auGone:(void *)u {
    _goneOnMain = [NSThread isMainThread];
    if (_useTicket ? frost::liveview::auGone(u, _ticket, _au, _listener, _timer) : frost::liveview::auGone(u, _au, _listener, _timer)) _gone++;
}
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (void)tick { _ticks++; }
@end

static int logLinesFor(NSString *cls) {
    NSString *s = [NSString stringWithContentsOfFile:[@"~/Library/Logs/Frost Plugins/windows.log" stringByExpandingTildeInPath] encoding:NSUTF8StringEncoding error:nil];
    int n = 0; for (NSString *l in [s componentsSeparatedByString:@"\n"]) if ([l containsString:[cls stringByAppendingString:@" opened"]]) n++;
    return n;
}

static void viewChecks() {
    [NSApplication sharedApplication];
    static char plugA[64], plugB[64];
    frost::live::born(plugA); frost::live::born(plugB);
    NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 300, 200) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed = NO;

    LiveTestView_1 *v = [[LiveTestView_1 alloc] initWithAU:plugA ticket:false];
    check("add(): registers the kit's onGone hook", frost::live::goneHook() == &frost::liveview::goneAll);
    check("add(): the view is listed (weakly)", [frost::liveview::views() containsObject:v]);
    check("not in a window: no clock", v->_timer == nil);

    int logBefore = logLinesFor(@"LiveTestView_1");
    double t0 = CACurrentMediaTime();
    [w.contentView addSubview:v];
    NSTimer *tm = v->_timer;
    check("joins a window with a plugin: the clock starts", tm && tm.isValid);
    check("the clock is 30 a second (interval 1/30 s exactly)", tm && tm.timeInterval == 1.0 / 30);
    check("last is set to now as the clock starts", v->_last >= t0 && v->_last <= CACurrentMediaTime());
    pump(0.2);
    int t1 = v->_ticks;
    check("frostKeepWithFL has not run yet 0.2 s after joining (it waits 0.25 s)", logLinesFor(@"LiveTestView_1") == logBefore);
    check("it ticks on the main run loop", t1 >= 3, std::to_string(t1) + " ticks in 0.2 s");
    pump(0.2, NSEventTrackingRunLoopMode);
    check("it keeps ticking while a knob is dragged (common modes)", v->_ticks > t1 + 2, std::to_string(v->_ticks - t1) + " ticks in tracking mode");
    // 0.4 s after joining
    check("by 0.4 s after joining the window: frostKeepWithFL ran once for it (windows.log)", logLinesFor(@"LiveTestView_1") == logBefore + 1);

    [v viewWillMoveToWindow:nil];                                // what AppKit sends first when the view is about to leave
    check("-viewWillMoveToWindow:nil on its own stops the clock", v->_timer == nil && !tm.isValid);
    [v viewDidMoveToWindow]; tm = v->_timer;                     // still in the window: the clock again
    [v removeFromSuperview];
    check("leaves its window: the clock stops", v->_timer == nil && !tm.isValid);
    int t2 = v->_ticks; pump(0.15);
    check("no ticks after it left", v->_ticks == t2);

    // a window that left before the 0.25 s: no keep
    int logMid = logLinesFor(@"LiveTestView_1");
    [w.contentView addSubview:v]; [v removeFromSuperview]; pump(0.35);
    check("left its window within 0.25 s: no keep-with-FL", logLinesFor(@"LiveTestView_1") == logMid);

    // the clock holds the view weakly
    __weak NSView *weakV = nil; NSTimer *orphan = nil;
    @autoreleasepool {
        NSView *tmp = [[NSView alloc] initWithFrame:NSZeroRect]; weakV = tmp;
        orphan = frost::liveview::startClock(tmp, 30, @selector(display));
    }
    check("the clock does not keep its view alive", weakV == nil);
    pump(0.1); [orphan invalidate];

    // gone from another thread: told on the main thread, after the main queue runs
    LiveTestView_1 *vb = [[LiveTestView_1 alloc] initWithAU:plugB ticket:false];
    [w.contentView addSubview:v]; [w.contentView addSubview:vb];
    NSTimer *ta = v->_timer;
    std::thread([&] { frost::live::gone(plugA); }).join();
    bool before = v->_gone == 0;
    pump(0.05);
    check("plugin gone on another thread: its view is told on the main thread", before && v->_gone == 1 && v->_goneOnMain);
    check("... its clock stopped, listener disposed, plugin forgotten", v->_timer == nil && !ta.isValid && !v->_listener && !v->_au);
    check("... the other plugin's view is untouched", vb->_gone == 0 && vb->_timer.isValid && vb->_au && vb->_listener);
    // gone on the main thread: told before gone() returns
    frost::live::gone(plugB);
    check("plugin gone on the main thread: its view is told at once", vb->_gone == 1 && vb->_timer == nil && !vb->_au);
    [v removeFromSuperview]; [vb removeFromSuperview]; pump(0.35);   // let the keep queued by those joins pass

    // no plugin: in a window, no clock (but the keep still runs)
    int logNo = logLinesFor(@"LiveTestView_1");
    [w.contentView addSubview:v]; pump(0.35);
    check("a view whose plugin has gone: no clock in a window, keep-with-FL still runs", v->_timer == nil && logLinesFor(@"LiveTestView_1") == logNo + 1,
          std::to_string(logLinesFor(@"LiveTestView_1") - logNo) + " keep(s)");
    [v removeFromSuperview];

    // a LATE gone message for an old plugin at a reused address
    frost::live::born(plugA);                                    // B, born where A was
    LiveTestView_1 *vt = [[LiveTestView_1 alloc] initWithAU:plugA ticket:true];
    LiveTestView_1 *va = [[LiveTestView_1 alloc] initWithAU:plugA ticket:false];
    frost::liveview::goneAll(plugA);                             // A's gone message, arriving after B was born
    check("late gone message for an older plugin: a view with a Ticket keeps its own live plugin", vt->_gone == 0 && vt->_au && vt->_listener);
    check("... the address-only form drops it (documented; why views should keep a Ticket)", va->_gone == 1 && !va->_au);
    frost::live::gone(plugA);
    check("its own plugin's gone: the Ticket view drops it", vt->_gone == 1 && !vt->_au && !vt->_listener && !vt->_ticket.birth);

    // dropAU on its own (dealloc's teardown)
    AUEventListenerRef l = nullptr; NSTimer *dt = frost::liveview::startClock(v, 30, @selector(tick));
    AUEventListenerCreate(listenerProc, nullptr, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &l);
    NSTimer *dtWas = dt;
    frost::liveview::dropAU(l, dt);
    check("dropAU: timer stopped and cleared, listener disposed and cleared", !l && !dt && !dtWas.isValid);
    [w close];
}
#endif  // !LIVE_AU_UNDER_TEST

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    @autoreleasepool {
        guardChecks();
        pinChecks(argc > 1 ? argv[1] : nullptr);
#ifndef LIVE_AU_UNDER_TEST
        viewChecks();
#else
        printf("(live_view.h checks skipped: LIVE_AU_UNDER_TEST)\n");
#endif
    }
    printf("\n%d ok, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
#endif  // !LIVE_TEST_BUNDLE
