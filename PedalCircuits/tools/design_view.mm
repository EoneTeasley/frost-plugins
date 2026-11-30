// A pedal window drawn WITHOUT its plugin, every knob at its own default (kParams[].def), photographed at 2x -- for
// designing a window before it is wired into the plugin. A parameter index past the end of kParams (a PROPOSED
// control, such as an ON switch the pedal does not have yet) reads 1. Built per window by tools/design-views.sh:
// VIEW_FILE names the window's .mm. For a built plugin's real window use tools/render_view.mm (it opens the bundle).
// DESIGN_SET="index=value,..." in the environment sets chosen parameters instead (to see a window's other states:
// DESIGN_SET=1=1 tools/design-views.sh Wah draws the Cry Baby).
#include VIEW_FILE
#include "window_host.h"
#include <iterator>
#include <algorithm>

@interface DesignShot : VIEW_CLASS
@end
@implementation DesignShot
- (float)get:(int)p {
    if (const char *set = getenv("DESIGN_SET"))
        for (const char *c = set; *c;) {
            int i = -1; float v = 0; int n = 0;
            if (sscanf(c, "%d=%f%n", &i, &v, &n) == 2 && i == p) return p < (int)std::size(kParams) ? std::clamp(v, kParams[p].min, kParams[p].max) : v;   // in range: a choice past its last never indexes off its names
            c += n ? n : 1; if (*c == ',') c++;
        }
    return p < (int)std::size(kParams) ? kParams[p].def : 1.0f;
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) return 2;
        [NSApplication sharedApplication];
        DesignShot *v = [[DesignShot alloc] initWithAU:nullptr];
        frost::hostcheck::shot(v, @(argv[1]));
        printf("%s %.0fx%.0f\n", argv[1], v.bounds.size.width, v.bounds.size.height);
    }
    return 0;
}
