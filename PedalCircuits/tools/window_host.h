// What tools/render_view.mm and tools/render_bass_view.mm share: open a BUILT pedal bundle's window the way a host does
// (kAudioUnitProperty_CocoaUI), in this process only, without installing it or opening FL. The photograph, click and
// drag are the suite's (FrostSuite/kit/host_check.h, frost::hostcheck); this file is only the opening and the
// parameter get/set every pedal-window tool needs.
#pragma once
#include "../../FrostSuite/kit/host_check.h"

namespace pedalwin {
using namespace frost::hostcheck;

struct Opened { AudioUnit au = nullptr; NSView *v = nil; NSWindow *win = nil; };

// load, register, open the AU and ask it for its window; prints why and returns an empty Opened if any step fails.
// The view is NOT in a window yet: a shot taken before seat() is drawn off-screen, as these tools always took their
// first photographs (seating it first changes those PNGs' bytes, not the drawing)
inline Opened open(const char *bundle, CFStringRef factoryName, OSType subtype, CFStringRef label) {
    Opened o;
    AudioComponent c = registerBundle(bundle, factoryName, {kAudioUnitType_Effect, subtype, 'FrML', 0, 0}, label);
    if (!c) { printf("cannot load the bundle or its factory\n"); return o; }
    if (AudioComponentInstanceNew(c, &o.au)) { printf("cannot open the AU\n"); o.au = nullptr; return o; }
    AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
    if (AudioUnitGetProperty(o.au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz)) { printf("no CocoaUI\n"); return o; }
    NSBundle *vb = [NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation];
    Class fc = [vb classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
    if (!fc) { printf("factory class %s not found\n", [(__bridge NSString *)info.mCocoaAUViewClass[0] UTF8String]); return o; }
    o.v = [[fc new] uiViewForAudioUnit:o.au withSize:NSZeroSize];
    printf("view %s %.0fx%.0f\n", [NSStringFromClass([o.v class]) UTF8String], o.v.bounds.size.width, o.v.bounds.size.height);
    return o;
}
// seat the view in a borderless window, so clicks have a window number
inline void seat(Opened &o) {
    o.win = [[NSWindow alloc] initWithContentRect:o.v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    o.win.contentView = o.v;
}
inline float get(AudioUnit au, int id) { AudioUnitParameterValue x; AudioUnitGetParameter(au, id, kAudioUnitScope_Global, 0, &x); return x; }
inline void set(AudioUnit au, int id, float x) { AudioUnitSetParameter(au, id, kAudioUnitScope_Global, 0, x, 0); }
inline void shotAs(NSView *v, NSString *prefix, NSString *suffix) { shot(v, [prefix stringByAppendingString:suffix]); }
}  // namespace pedalwin
