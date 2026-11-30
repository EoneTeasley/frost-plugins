// THE FROST SUITE'S WINDOW CLOCK AND LIVE-VIEW LIST (SUITE.md rule 1), for any Frost plugin whose window ticks.
// ObjC++ built with -fobjc-arc, -fvisibility=hidden (one copy per plugin bundle, like kit/live_au.hpp).
// Before 2026-11-22 Frost Room (au/RoomView.mm), Frost Tuner (au/TunerView.mm) and Frost Distortion
// (au/DistortionView.mm) each pasted the same window clock: stop the timer when the view leaves its window, start a
// 30-a-second timer when it joins one (only while it has a plugin), 0.25 s later keep the window with FL
// (kit/host_window.h's frostKeepWithFL: FL places its frame, the bar with the ✕, just after it adds the picture), a
// weak list of open views, and an onGone function that tells each of them -auGone: on the main thread. This file is
// that code once; the views move onto it in the backfix's Move phase.
//
// A view using it keeps its own ivars (close_check reads the one named _timer):
//   - (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
//   - (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
//   init:     frost::liveview::add(self);               // registers the onGone hook and lists the view (weakly)
//   -auGone:  frost::liveview::auGone(u, _au, _listener, _timer);
//   dealloc:  frost::liveview::dropAU(_listener, _timer);
// Address reuse (kit/live_au.hpp): a view that also keeps a frost::live::Ticket (taken in init with
// frost::live::ticket(au)) calls frost::live::with(_ticket, f) and the Ticket form of auGone below, so neither a new
// plugin born at a freed address nor a late gone message for the old one is mistaken for its own plugin.
//   set:to: / gesture:begin:  frost::liveview::setParam(_au, _listener, self, p, v) / gesture(_au, _listener, self, p, b)
// kit tests: FrostSuite/tests/live_test.mm.
#pragma once
#if !defined(__OBJC__) || !__has_feature(objc_arc)
#error "kit/live_view.h is ObjC++ and needs -fobjc-arc"
#endif
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <objc/message.h>
#include "host_window.h"   // frostKeepWithFL: the one owner (never retype it)
#include "live_au.hpp"

namespace frost::liveview {

// ---- the clock
inline void stopClock(NSTimer *__strong &timer) { [timer invalidate]; timer = nil; }
// a repeating timer on the main run loop in the common modes (it keeps ticking while a knob is dragged or a menu is
// open) that sends `tick` to the view; it holds the view weakly, so it never keeps a closed window alive
inline NSTimer *startClock(NSView *view, double hz, SEL tick) {
    __weak NSView *weakView = view;
    NSTimer *t = [NSTimer timerWithTimeInterval:1.0 / hz repeats:YES block:^(NSTimer *) {
        NSView *v = weakView;
        if (v) ((void (*)(id, SEL))objc_msgSend)(v, tick);
    }];
    [[NSRunLoop mainRunLoop] addTimer:t forMode:NSRunLoopCommonModes];
    return t;
}
// 0.25 s after the view joins a window: keep it (and FL's frame) on FL's desktop, if it is still in a window then
inline void keepWithFLSoon(NSView *view) {
    __weak NSView *weakView = view;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        NSView *v = weakView;
        if (v.window) frostKeepWithFL(v);
    });
}
// -viewWillMoveToWindow: — leaving its window: the clock stops
inline void willMoveToWindow(NSWindow *newWindow, NSTimer *__strong &timer) { if (!newWindow) stopClock(timer); }
// -viewDidMoveToWindow — in a window: keep it with FL soon, and tick `hz` times a second while it has a plugin
// (`last` is set to now just before the clock starts, for the view's dt)
inline void didMoveToWindow(NSView *view, NSTimer *__strong &timer, bool haveAU, double &last, SEL tick, double hz = 30) {
    stopClock(timer);
    if (!view.window) return;
    keepWithFLSoon(view);
    if (!haveAU) return;
    last = CACurrentMediaTime();
    timer = startClock(view, hz, tick);
}

// ---- the plugin's teardown in its window
// the timer stops and the parameter listener is disposed (dealloc, or the plugin has gone)
inline void dropAU(AUEventListenerRef &listener, NSTimer *__strong &timer) {
    stopClock(timer);
    if (listener) { AUListenerDispose(listener); listener = nullptr; }
}
// -auGone: — if `gone` is this view's plugin: drop it and forget it. Returns whether it did.
inline bool auGone(void *gone, AudioUnit &au, AUEventListenerRef &listener, NSTimer *__strong &timer) {
    if (!au || gone != (void *)au) return false;
    dropAU(listener, timer);
    au = nullptr;
    return true;
}
// the same for a view holding a Ticket: a gone message for its address is ignored while its own birth is alive (the
// message was for an older plugin at the same address)
inline bool auGone(void *gone, frost::live::Ticket &ticket, AudioUnit &au, AUEventListenerRef &listener, NSTimer *__strong &timer) {
    if (!au || gone != (void *)au || frost::live::current(ticket)) return false;
    dropAU(listener, timer);
    au = nullptr; ticket = {};
    return true;
}

// ---- a knob the window moved, told to the plugin and the host
// set parameter p to v through the view's parameter listener, so the host hears it too (automation, FL's own knobs);
// `who` is the view (its own listener can tell its change from the host's). Nothing happens once the plugin is gone.
inline void setParam(AudioUnit au, AUEventListenerRef listener, void *who, int p, float v) {
    AudioUnitParameter ap = {au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    frost::live::with(au, [&] { AUParameterSet(listener, who, &ap, v, 0); });
}
// the start (begin) or the end of a drag on parameter p, so the host records the drag as one move
inline void gesture(AudioUnit au, AUEventListenerRef listener, void *who, int p, bool begin) {
    AudioUnitEvent e{}; e.mEventType = begin ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    frost::live::with(au, [&] { AUEventListenerNotify(listener, who, &e); });
}

// ---- every open view of this plugin bundle, so the plugin's destructor can reach them
inline NSHashTable *views() {
    static NSHashTable *t; static dispatch_once_t once;
    dispatch_once(&once, ^{ t = [NSHashTable weakObjectsHashTable]; });
    return t;
}
// the onGone hook: on the main thread (now if gone() was called there, else as soon as the main queue runs), every
// listed view that answers -auGone: is sent -auGone:au
inline void goneAll(void *au) {
    void (^tell)(void) = ^{
        for (NSView *v in views().allObjects)
            if ([v respondsToSelector:@selector(auGone:)]) ((void (*)(id, SEL, void *))objc_msgSend)(v, @selector(auGone:), au);
    };
    if ([NSThread isMainThread]) tell(); else dispatch_async(dispatch_get_main_queue(), tell);
}
// the view's init (main thread): register the hook (one per bundle) and list the view
inline void add(NSView *view) {
    frost::live::onGone(goneAll);
    [views() addObject:view];
}

}  // namespace frost::liveview
