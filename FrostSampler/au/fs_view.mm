// The base of Frost Sampler's two windows (fs_view.h).
#include "fs_view.h"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"   // the window clock, keep-with-FL, the live-view list (SUITE.md rule 1)

@implementation FrostSamplerBaseView_1
- (instancetype)initWithAU:(AudioUnit)au size:(NSSize)size {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, size.width, size.height)])) return nil;
    _au = au;
    frost::liveview::add(self);
    return self;
}
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(tick)); }
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
- (void)auGone:(void *)u { frost::liveview::auGone(u, _au, _listener, _timer); }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)isFlipped { return YES; }
- (void)pull {}
- (void)tick { [self pull]; [self setNeedsDisplay:YES]; }
@end
