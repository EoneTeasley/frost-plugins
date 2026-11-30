// statecheck: a saved plugin state (the property list an FL project keeps for the plugin) loaded into the BUILT
// FrostSynthBass.component, and what the plugin then says it is set to. Proves a project file's state means what its
// writer says, without FL.   Nothing is played aloud.
//   tools/statecheck <FrostSynthBass.component> <state.plist> [more.plist ...]     prints the sound and all 12 knobs of each
//   tools/statecheck <FrostSynthBass.component> --fresh <out.plist>                writes a new plugin's own state (what
//                                                                                 tools/fl_project.py starts from)
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/statecheck.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -o tools/statecheck     (rebuild after adding a sound)
// The loading, writing and printing are FrostSuite/kit/host_check.h's stateCheckMain (shared with Frost Piano's
// statecheck since 2026-11-29); this file says only what is Frost Synth Bass's own.
#import <Cocoa/Cocoa.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/sounds.hpp"
#include "../au/sb_params.h"
namespace hc = frost::hostcheck;

int main(int argc, char **argv) {
    hc::StateCheck c{"statecheck <FrostSynthBass.component> <state.plist ...> | --fresh <out.plist>",
                     CFSTR("SynthBassAUFactory"), {kAudioUnitType_MusicDevice, 'FSyB', 'FrML', 0, 0},
                     CFSTR("Frost: Frost Synth Bass (state check)")};
    c.describe = [](AudioUnit unit) {
        UInt32 place = 999, size = sizeof place; AudioUnitGetProperty(unit, kSbSoundProperty, kAudioUnitScope_Global, 0, &place, &size);
        printf(", sound %s", place < (UInt32)fsyn::kNumSounds ? fsyn::kSounds[place].id : "?");
        hc::printParams(unit, kSbParams, kSbNumParams);
    };
    return hc::stateCheckMain(argc, argv, c);
}
