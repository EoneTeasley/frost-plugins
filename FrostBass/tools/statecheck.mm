// statecheck: does a saved state (the property list a host keeps for the plugin, as a file) load into the BUILT plugin,
// and what does the plugin then say it is set to? tools/fl_project.py writes states by hand, so each one is proved here.
//   tools/statecheck <FrostFunkBass.component> <state.plist> [...]      prints: sound id, Volume, Filter
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/statecheck.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/statecheck
#import <Cocoa/Cocoa.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/bass.hpp"
#include "../au/fb_params.h"
namespace hc = frost::hostcheck;
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { puts("statecheck <FrostFunkBass.component> <state.plist> [...]"); return 2; }
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("BassAUFactory"), {kAudioUnitType_MusicDevice, 'FFnk', 'FrML', 0, 0}, CFSTR("Frost: Frost Funk Bass (state check)"));
        int bad = 0;
        for (int i = 2; i < argc; i++) {
            NSData *d = [NSData dataWithContentsOfFile:@(argv[i])];
            id plist = d ? [NSPropertyListSerialization propertyListWithData:d options:0 format:nil error:nil] : nil;
            if (!plist) { printf("%s: not a property list\n", argv[i]); bad++; continue; }
            AudioUnit u = hc::openInstrument(c, 48000, 2, 1024);
            CFPropertyListRef ref = (__bridge CFPropertyListRef)plist;
            OSStatus r = AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &ref, sizeof ref);
            UInt32 at = 99, n = sizeof at; AudioUnitGetProperty(u, kFbSoundProperty, kAudioUnitScope_Global, 0, &at, &n);
            AudioUnitParameterValue vol = 99, filt = 99; AudioUnitGetParameter(u, kFbVolume, kAudioUnitScope_Global, 0, &vol); AudioUnitGetParameter(u, kFbFilter, kAudioUnitScope_Global, 0, &filt);
            printf("%s: load %s, sound %s, Volume %+.1f dB, Filter %.2f\n", argv[i], r == noErr ? "ok" : "REFUSED", at < (UInt32)fbass::kNumSounds ? fbass::kSounds[at].id : "?", vol, filt);
            if (r != noErr) bad++;
            AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
        }
        return bad ? 1 : 0;
    }
}
