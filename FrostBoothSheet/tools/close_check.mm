// close_check: what happens to Frost Booth Sheet's window when a host closes a song with the window still open (the
// suite's one close test, FrostSuite/kit/host_check.h closeCheckMain).
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/close_check.mm -framework AudioToolbox
//        -framework AudioUnit -framework AppKit -framework CoreAudio -o tools/close_check
// Run:   tools/close_check au/build/FrostBoothSheet.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    return frost::hostcheck::closeCheckMain(argc, argv, CFSTR("BoothSheetAUFactory"), {kAudioUnitType_Effect, 'FBSh', 'FrML', 0, 0},
                                            CFSTR("Frost: Frost Booth Sheet (close test)"));
}
