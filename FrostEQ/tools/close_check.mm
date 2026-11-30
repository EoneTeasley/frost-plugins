// FL can free a Frost EQ while it keeps the plugin's window open (switching songs). This host does exactly that:
// open the plugin and its window, play a little (nothing aloud), free the plugin, keep the window, let its timer run,
// redraw it and click it. With MallocScribble=1 freed memory is filled with 0x55, so a window that still reads its
// plugin crashes here every time instead of sometimes. It prints SURVIVED only if it got to the end.
// Usage: MallocScribble=1 close_check <bundle> <out.png>      Control: the same against a build without the fix.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <objc/message.h>
#include <cmath>
#include <vector>
#include "../../FrostSuite/kit/host_check.h"   // registerBundle, openEffect, render, pump, clickDrag, shot

static OSStatus noise(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    static uint32_t s = 1;
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) { float *p = (float *)io->mBuffers[b].mData; for (UInt32 i = 0; i < n; i++) { s = s * 1664525u + 1013904223u; p[i] = ((s >> 9) / 8388608.0f - 1.0f) * 0.25f; } }
    return noErr;
}
// 48 kHz stereo, noise in, no frames-per-slice set (0), as this test always opened it
static AudioUnit open(AudioComponent c) { return frost::hostcheck::openEffect(c, 48000, 2, {noise, nullptr}, nullptr, 0); }
static void play(AudioUnit u, int blocks) { for (int k = 0; k < blocks; k++) { std::vector<float> L, R; frost::hostcheck::render(u, 512, L, &R); } }
using frost::hostcheck::pump;
// a press that also sends one drag where it pressed, then lets go: the kit's clickDrag from a point to itself
static void click(NSView *v, CGFloat x, CGFloat y) { frost::hostcheck::clickDrag(v, NSMakePoint(x, y), NSMakePoint(x, y)); }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: close_check <bundle> <out.png>\n"); return 2; }
        setvbuf(stdout, nullptr, _IONBF, 0);
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_Effect, 'FrEQ', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("EqAUFactory"), d, CFSTR("Frost: Frost EQ (close test)"));
        if (!c) { printf("cannot load bundle\n"); return 1; }
        int fails = 0; auto check = [&](const char *what, bool ok) { printf("%-74s %s\n", what, ok ? "ok" : "FAIL"); fails += !ok; };

        AudioUnit u = open(c), other = open(c);
        if (!u || !other) { printf("open failed\n"); return 1; }
        AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
        AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz);
        Class fc = [[NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation] classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        NSView *v = [[fc new] uiViewForAudioUnit:u withSize:NSZeroSize], *w = [[fc new] uiViewForAudioUnit:other withSize:NSZeroSize];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO]; win.contentView = v;
        NSWindow *win2 = [[NSWindow alloc] initWithContentRect:w.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO]; win2.contentView = w;
        SEL gone = NSSelectorFromString(@"pluginGone"); bool probe = [v respondsToSelector:gone];
        auto isGone = [&](NSView *x) { return probe && ((BOOL (*)(id, SEL))objc_msgSend)(x, gone); };
        play(u, 40); play(other, 40); pump(0.3); [v display]; [w display];
        if (probe) check("before: the window knows its plugin is alive", !isGone(v));
        printf("freeing the plugin, keeping its window...\n");
        AudioComponentInstanceDispose(u);
        pump(1.0);                                     // ~30 timer ticks into a freed plugin, if the window still reads it
        [v display]; click(v, 500, 200); click(v, 450, 900 / 2); pump(0.2); [v display];
        if (probe) check("after: the window says its plugin is gone", isGone(v));
        play(other, 20); pump(0.3); [w display];
        if (probe) check("the other Frost EQ's window still has its plugin", !isGone(w));
        frost::hostcheck::shot(v, @(argv[2]));
        win.contentView = nil; v = nil; pump(0.1);       // the host lets the window go too
        AudioComponentInstanceDispose(other); pump(0.3);
        printf("SURVIVED (%d failed)\n", fails);
        return fails ? 1 : 0;
    }
}
