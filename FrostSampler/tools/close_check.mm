// close_check: what happens to each of Frost Sampler's two windows when a host closes a song with the window still open
// (the suite's one close test, FrostSuite/kit/host_check.h closeCheck).
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/close_check.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/close_check
// Run:   tools/close_check au/build/FrostSampler.component [--at-once]
#include "../../FrostSuite/kit/host_check.h"

int main(int argc, char **argv) {
    using namespace frost::hostcheck;
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) { printf("usage: close_check <bundle> [--at-once]\n"); return 2; }
    [NSApplication sharedApplication];
    const bool atOnce = argc > 2 && !strcmp(argv[2], "--at-once");
    AudioComponent mic = registerBundle(argv[1], CFSTR("SamplerMicAUFactory"), {kAudioUnitType_Effect, 'FSmM', 'FrML', 0, 0}, CFSTR("Frost: Frost Sampler Mic (close test)"));
    AudioComponent player = registerBundle(argv[1], CFSTR("SamplerAUFactory"), {kAudioUnitType_MusicDevice, 'FSmp', 'FrML', 0, 0}, CFSTR("Frost: Frost Sampler (close test)"));
    if (!mic || !player) { printf("cannot load bundle\n"); return 1; }
    int passed = 0, failed = 0, p = 0;
    printf("-- the Mic face's window\n"); failed += closeCheck(mic, @"timer", atOnce, &p); passed += p;
    printf("-- the player face's window\n"); failed += closeCheck(player, @"timer", atOnce, &p); passed += p;
    printf("\n%d ok, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
