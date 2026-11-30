// close_check: what happens to Frost Compressor's window when a host closes a song with the window still open.
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with Frost Trap's window open; the compressor's window had the same timer: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// The test itself is the suite's one close test, frost::hostcheck::closeCheckMain (FrostSuite/kit/host_check.h): the control and
// the three host modes. This folder's own copy of the body (2026-11-20) is in attic/close_check.mm.own-body-2026-11-22.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I third_party -I au tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o close_check
// Run:   ./close_check au/build/FrostCompressor.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("CompAUFactory"), {kAudioUnitType_Effect, 'FrCp', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Compressor (close test)"));
}
