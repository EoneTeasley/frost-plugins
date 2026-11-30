// What Frost Sampler's two windows have in common, written once: a view that belongs to one plugin, ticks 30 times a
// second while it is in a window, and lets go of the plugin when the plugin goes (kit/live_view.h does the work).
// A window subclasses it and answers -pull (read the plugin) and -drawRect:.
#pragma once
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>

@interface FrostSamplerBaseView_1 : NSView {
    AudioUnit _au;
    AUEventListenerRef _listener;
    NSTimer *_timer;
    double _last;
}
- (instancetype)initWithAU:(AudioUnit)au size:(NSSize)size;
- (void)auGone:(void *)au;
- (void)pull;    // read what the window draws from the plugin (the subclass's)
- (void)tick;    // 30 times a second: pull, then draw again
@end
