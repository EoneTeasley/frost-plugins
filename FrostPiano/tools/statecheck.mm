// statecheck: a saved plugin state (the property list an FL project keeps for the plugin) loaded into the BUILT
// FrostPiano.component, and what the plugin then says it is set to: which piano, and every knob. Proves a project file's
// state means what its writer says, without FL. Nothing is played aloud.
//   tools/statecheck <FrostPiano.component> <state.plist> [more.plist ...]          prints the piano and all the knobs
//   tools/statecheck <FrostPiano.component> --fresh <out.plist> [piano-id] [Knob=v] writes a new plugin's own state, with
//                                                                                  that piano chosen and those knobs set ("Volume=6")
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/statecheck.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/statecheck
// The loading, writing and printing are FrostSuite/kit/host_check.h's stateCheckMain (shared with Frost Synth Bass's
// statecheck since 2026-11-29); this file says only what is Frost Piano's own.
#import <Cocoa/Cocoa.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/piano.hpp"
#include "../au/pn_params.h"
namespace hc = frost::hostcheck;

int main(int argc, char **argv) {
    hc::StateCheck c{"statecheck <FrostPiano.component> <state.plist ...> | --fresh <out.plist> [piano-id]",
                     CFSTR("PianoAUFactory"), {kAudioUnitType_MusicDevice, 'FPno', 'FrML', 0, 0},
                     CFSTR("Frost: Frost Piano (state check)")};
    c.fresh = [](AudioUnit unit, int argc, char **argv) {
        if (argc > 4) {
            UInt32 place = 999; for (int i = 0; i < piano::kNumPianos; i++) if (!strcmp(argv[4], piano::kPianos[i].id)) place = i;
            if (place == 999) { printf("no piano called %s\n", argv[4]); return 2; }
            AudioUnitSetProperty(unit, kPnPianoProperty, kAudioUnitScope_Global, 0, &place, sizeof place);
        }
        for (int a = 5; a < argc; a++) {   // knobs by their names as the plugin shows them: "Volume=6"
            const char *eq = strchr(argv[a], '='); int which = -1;
            for (int p = 0; eq && p < kPnNumParams; p++) if (!strncmp(argv[a], kPnParams[p].name, eq - argv[a]) && !kPnParams[p].name[eq - argv[a]]) which = p;
            if (which < 0) { printf("no knob called %s\n", argv[a]); return 2; }
            AudioUnitSetParameter(unit, which, kAudioUnitScope_Global, 0, (AudioUnitParameterValue)atof(eq + 1), 0);
        }
        return 0;
    };
    c.beforeLoad = [](AudioUnit unit) {   // so a state that names no piano reads as the first
        UInt32 first = 0; AudioUnitSetProperty(unit, kPnPianoProperty, kAudioUnitScope_Global, 0, &first, sizeof first);
    };
    c.describe = [](AudioUnit unit) {
        UInt32 place = 999, size = sizeof place; AudioUnitGetProperty(unit, kPnPianoProperty, kAudioUnitScope_Global, 0, &place, &size);
        printf(", piano %s", place < (UInt32)piano::kNumPianos ? piano::kPianos[place].id : "?");
        hc::printParams(unit, kPnParams, kPnNumParams);
    };
    return hc::stateCheckMain(argc, argv, c);
}
