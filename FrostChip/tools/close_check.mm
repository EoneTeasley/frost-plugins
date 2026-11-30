// close_check: what happens to Frost Chip's window when a host closes a song with the window still open (FL crashed
// 2026-11-20 doing that with Frost Trap's window open; the view's timer must stop however the host lets go).
// Frost Chip borrowed FrostTrap/tools/close_check.mm through a sed until 2026-11-22; this is its own, on the suite's
// one close test, frost::hostcheck::closeCheckMain (FrostSuite/kit/host_check.h).
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -x objective-c++ tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o close_check
// Run:   ./close_check au/build/FrostChip.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("ChipAUFactory"), {kAudioUnitType_MusicDevice, 'FrCh', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Chip (close test)"));
}
