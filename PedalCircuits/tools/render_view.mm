// Render the plugin's drawn window to PNGs without installing it or opening FL: load the built bundle, register its
// Audio Unit in this process only, open the view the way a host does (kAudioUnitProperty_CocoaUI), set the controls,
// and photograph it at 2x. Usage: render_view <bundle> <out-prefix>
// Opening: tools/window_host.h; photograph, click and drag: FrostSuite/kit/host_check.h (frost::hostcheck).
#include "window_host.h"
#include "../au/params.h"

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        using namespace pedalwin;
        Opened o = open(argv[1], CFSTR("PedalAUFactory"), 'BBP9', CFSTR("Frost: Blue Box + Phase 90 (test)"));
        if (!o.v) return 1;
        AudioUnit au = o.au; NSView *v = o.v;
        NSString *pre = @(argv[2]);
        auto P = [&](int id) { return get(au, id); };
        auto S = [&](int id, float x) { set(au, id, x); };
        auto tap = [&](CGFloat x, CGFloat y, int n) { click(v, NSMakePoint(x, y), 0, n); };
        shotAs(v, pre, @"-default.png");
        S(kFuzzOn, 0); S(kSub1, 40); S(kUp1, 60); S(kUp2, 25); S(kSpeed, 75); S(kInput, 12);
        shotAs(v, pre, @"-mix.png");
        // drive the window like a mouse
        seat(o);
        float f0 = P(kFuzzOn);
        tap(548, 440, 1);
        printf("click FUZZ switch: %g -> %g %s\n", f0, P(kFuzzOn), P(kFuzzOn) != f0 ? "ok" : "FAIL");
        float o0 = P(kOctOn);
        tap(228, 378, 1);
        printf("click OCTAVES light: %g -> %g %s\n", o0, P(kOctOn), P(kOctOn) != o0 ? "ok" : "FAIL");
        tap(376, 174, 1);
        printf("click +2 track at 80%%: 25 -> %g %s\n", P(kUp2), std::fabs(P(kUp2) - 80) < 1 ? "ok" : "FAIL");
        float s0 = P(kSub2);                                                    // -2 cap sits at 146 + 140 * 0.3 = 188
        clickDrag(v, NSMakePoint(80, 188), NSMakePoint(80, 160));
        printf("drag -2 cap up 28 px: %g -> %g %s\n", s0, P(kSub2), std::fabs(P(kSub2) - (s0 + 20)) < 0.5 ? "ok" : "FAIL");
        tap(760, 212, 2);
        printf("double-click Speed: -> %g (default 40) %s\n", P(kSpeed), P(kSpeed) == 40 ? "ok" : "FAIL");
        float m0 = P(kMono);
        tap(120, 430, 1);
        printf("click POLY/MONO switch: %g -> %g %s\n", m0, P(kMono), P(kMono) != m0 ? "ok" : "FAIL");
        shotAs(v, pre, @"-mono.png");
        float before[kNumParams]; for (int k = 0; k < kNumParams; k++) before[k] = P(k);
        tap(330, 60, 1); tap(500, 345, 1); tap(108, 466, 1);                    // the last just under the POLY/MONO switch
        bool same = true; for (int k = 0; k < kNumParams; k++) same &= before[k] == P(k);
        printf("control, clicks on empty panel change nothing: %s\n", same ? "ok" : "FAIL");
        shotAs(v, pre, @"-after-clicks.png");
        AudioComponentInstanceDispose(au);
    }
    return 0;
}
