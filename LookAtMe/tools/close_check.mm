// close_check: what happens to LOOK AT ME's window when a host closes a song with the window still open.
// FL crashed 2026-11-20 (EBusError, main thread) switching songs with LOOK AT ME's window open: FL frees the window
// without first taking the view out of it, so the view's 30-a-second timer kept running after the plugin was disposed.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -x objective-c++ tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o close_check
// (a tick or a click on the kept window after the plugin is freed does NOT crash even in the build before the fix: macOS
//  answers a freed handle with an error, so that is no test; the timer still running, and FL unloading the binary under
//  it, are what the fix stops)
// Run:   ./close_check au/build/LookAtMe.component [--at-once]   (control: the build before the fix must FAIL)
// The test itself is the suite's one close test, frost::hostcheck::closeCheckMain (FrostSuite/kit/host_check.h).
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("LookAtMeAUFactory"), {kAudioUnitType_MusicDevice, 'LkMe', 'FrML', 0, 0},
                                            CFSTR("Frost: LOOK AT ME (close test)"));
}
