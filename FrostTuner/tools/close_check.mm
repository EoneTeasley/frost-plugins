// close_check: what happens to Frost Tuner's window when a host closes a song with the window still open.
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with Frost Trap's window open: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// The test itself is the suite's one close test, FrostSuite/kit/host_check.h closeCheckMain (since 2026-11-22; the copy
// this file carried before is attic/close_check.mm).
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/close_check
// Run:   tools/close_check au/build/FrostTuner.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("TunerAUFactory"), {kAudioUnitType_Effect, 'FTun', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Tuner (close test)"));
}
