// close_check: what happens to Frost Distortion's window when a host closes a song with the window still open.
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with Frost Trap's window open: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// The test itself is the suite's one close test, FrostSuite/kit/host_check.h closeCheckMain (since 2026-11-22; this
// file's own copy, pasted from FrostTrap/tools/close_check.mm, is in attic/close_check-before-closeCheckMain-2026-11-22.mm).
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/close_check.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/close_check
// Run:   tools/close_check au/build/FrostDistortion.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("DistortionAUFactory"), {kAudioUnitType_Effect, 'FDst', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Distortion (close test)"));
}
