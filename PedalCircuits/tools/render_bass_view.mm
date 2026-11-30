// BASS MAKER's window (the same tool as tools/render_view.mm, for au/build-bass): open the built bundle's window the
// way a host does, in this process only, drive it with the mouse and photograph it at 2x.
// Usage: render_bass_view <bundle> <out-prefix>
// Opening: tools/window_host.h; photograph, click and drag: FrostSuite/kit/host_check.h (frost::hostcheck).
#include "window_host.h"
#include "../au/bass_params.h"

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        using namespace pedalwin;
        Opened o = open(argv[1], CFSTR("BassAUFactory"), 'BsMk', CFSTR("Frost: Bass Maker (test)"));
        if (!o.v) return 1;
        AudioUnit au = o.au; NSView *v = o.v;
        NSString *pre = @(argv[2]);
        auto P = [&](int id) { return get(au, id); };
        auto tap = [&](CGFloat x, CGFloat y, int n) { click(v, NSMakePoint(x, y), 0, n); };
        shotAs(v, pre, @"-default.png");
        seat(o);
        int fails = 0; auto chk = [&](const char *what, bool ok) { printf("%s: %s\n", what, ok ? "ok" : "FAIL"); fails += !ok; };
        float r0 = P(kbRoot); tap(150, 388, 1); chk("click the ALL NOTES / ROOT switch toggles it", P(kbRoot) != r0);
        float t0 = P(kbTone);
        clickDrag(v, NSMakePoint(396, 204), NSMakePoint(396, 160));
        chk("drag TONE up 44 px raises it 20", std::fabs(P(kbTone) - (t0 + 20)) < 0.5);
        set(au, kbGrowl, 70); tap(652, 204, 2); chk("double-click GROWL goes back to its default 20", P(kbGrowl) == 20);
        shotAs(v, pre, @"-root.png");
        float o0 = P(kbOn); tap(396, 400, 1); chk("click the stomp switch turns the pedal off", P(kbOn) != o0 && P(kbOn) == 0);
        shotAs(v, pre, @"-off.png");
        tap(396, 342, 1); chk("click the light turns it back on", P(kbOn) == 1);
        float before[kbNumParams]; for (int k = 0; k < kbNumParams; k++) before[k] = P(k);
        tap(330, 60, 1); tap(470, 300, 1); tap(300, 440, 1);
        bool same = true; for (int k = 0; k < kbNumParams; k++) same &= before[k] == P(k);
        chk("control, clicks on empty panel change nothing", same);
        AudioComponentInstanceDispose(au);
        return fails ? 1 : 0;
    }
    return 0;
}
