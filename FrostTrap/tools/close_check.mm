// close_check: what happens to Frost Trap's window when a host closes a song with the window still open.
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with Frost Trap's window open: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -x objective-c++ tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o close_check
// Run:   ./close_check au/build/FrostTrap.component [--at-once]
// The test itself is the suite's one close test, frost::hostcheck::closeCheckMain (FrostSuite/kit/host_check.h).
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("TrapAUFactory"), {kAudioUnitType_MusicDevice, 'FrTr', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Trap (close test)"));
}
