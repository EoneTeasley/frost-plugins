// The built plugin's saved state for a factory sound, exactly as a host stores it (the Audio Unit's ClassInfo as a
// binary property list), so a project file can be given a channel that opens on that sound without anyone clicking.
//   au_state <bundle> <out-dir> <SOUND> [<SOUND> ...]      writes <out-dir>/<SOUND>.bplist
//   au_state <bundle> --verify <file.bplist> <SOUND>        loads the file into a fresh plugin and compares every control
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../src/chip_params.h"
static int find(const char *n) { for (int i = 0; i < kNumChipPresets; i++) if (!strcasecmp(n, kChipPresets[i].name)) return i; return -1; }
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 4) return 2;
        CFBundleRef b = CFBundleCreate(nullptr, (__bridge CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
        if (!b || !CFBundleLoadExecutable(b)) { printf("cannot load bundle\n"); return 1; }
        auto factory = (AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(b, CFSTR("ChipAUFactory"));
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'FrCh', 'FrML', 0, 0};
        AudioComponent c = AudioComponentRegister(&d, CFSTR("Frost: Frost Chip (state)"), 0x7fff0000, factory);
        AudioUnit u; if (AudioComponentInstanceNew(c, &u)) { printf("cannot open the plugin\n"); return 1; }
        if (!strcmp(argv[2], "--verify")) {
            NSData *data = [NSData dataWithContentsOfFile:@(argv[3])]; int p = find(argv[4]); if (!data || p < 0) { printf("bad arguments\n"); return 1; }
            CFPropertyListRef pl = CFPropertyListCreateWithData(nullptr, (__bridge CFDataRef)data, kCFPropertyListImmutable, nullptr, nullptr);
            if (!pl) { printf("not a property list\n"); return 1; }
            if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, sizeof pl)) { printf("the plugin refused the state\n"); return 1; }
            float want[kcNumParams]; chipPresetValues(p, want); int bad = 0;
            for (int i = 0; i < kcNumParams; i++) { AudioUnitParameterValue v; AudioUnitGetParameter(u, i, kAudioUnitScope_Global, 0, &v); if (v != want[i]) { bad++; printf("  %s: %g, want %g\n", kChipParams[i].name, v, want[i]); } }
            printf("%s: %s\n", argv[4], bad ? "DIFFERS" : "every control matches");
            return bad ? 1 : 0;
        }
        for (int a = 3; a < argc; a++) {
            int p = find(argv[a]); if (p < 0) { printf("no sound called %s\n", argv[a]); return 1; }
            AUPreset pr{p, nullptr};
            if (AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr)) { printf("cannot load %s\n", argv[a]); return 1; }
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) { printf("no state\n"); return 1; }
            NSData *data = CFBridgingRelease(CFPropertyListCreateData(nullptr, st, kCFPropertyListBinaryFormat_v1_0, 0, nullptr)); CFRelease(st);
            NSString *path = [NSString stringWithFormat:@"%s/%s.bplist", argv[2], argv[a]];
            [data writeToFile:path atomically:YES]; printf("%s: %lu bytes -> %s\n", argv[a], (unsigned long)data.length, path.UTF8String);
        }
        return 0;
    }
}
