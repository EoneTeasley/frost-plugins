// Drive the Audio Unit through what a DAW does to them, many times: open, set the format, initialize, render,
// change knobs, save and restore state (ClassInfo), reset, uninitialize, close -- with two instances alive at once
// and one disposed while the other renders. Built with AddressSanitizer together with an ASan build of the bundle,
// any use-after-free or overflow in the plugin stops it with a report.
//   clang++ -std=c++17 -g -fsanitize=address -framework AudioToolbox -framework CoreFoundation tools/au_lifecycle.cpp -o au_lifecycle
#include <AudioToolbox/AudioToolbox.h>
#include <AudioToolbox/AudioWorkInterval.h>
#include <Block.h>
#include <cstdio>
#include <vector>
#include <cmath>

#define CK(x) do { OSStatus s_ = (x); if (s_) { printf("FAIL %s -> %d (line %d)\n", #x, (int)s_, __LINE__); return 1; } } while (0)

static std::vector<float> src(4096);
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) memcpy(io->mBuffers[b].mData, src.data(), n * sizeof(float));
    return noErr;
}

static int cycle(OSType sub, double fs, int blocks, AudioUnit *keep = nullptr) {
    AudioComponentDescription d{kAudioUnitType_Effect, sub, 'FrML', 0, 0};
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("component not found\n"); return 1; }
    AudioUnit u; CK(AudioComponentInstanceNew(c, &u));
    AudioStreamBasicDescription f{fs, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved,
                                  4, 1, 4, 2, 32, 0};
    CK(AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f));
    CK(AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f));
    UInt32 mf = 1024; CK(AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf));
    AURenderCallbackStruct cb{feed, nullptr};
    CK(AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb));
    // a host reads the parameter list and each parameter's info before it initializes
    UInt32 sz = 0; CK(AudioUnitGetPropertyInfo(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, nullptr));
    std::vector<AudioUnitParameterID> ids(sz / sizeof(AudioUnitParameterID));
    CK(AudioUnitGetProperty(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &sz));
    for (auto id : ids) {
        AudioUnitParameterInfo pi; UInt32 s = sizeof pi;
        CK(AudioUnitGetProperty(u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &pi, &s));
        AudioUnitParameterValue v; CK(AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &v));
        if (keep == nullptr && blocks == 8) printf("  param %u '%s' min %g max %g default %g value %g\n", id, pi.name, pi.minValue, pi.maxValue, pi.defaultValue, v);
        if (pi.flags & kAudioUnitParameterFlag_HasCFNameString) CFRelease(pi.cfNameString);
    }
    CK(AudioUnitInitialize(u));
    {   // a host that supports it hands the plugin its audio workgroup before rendering (the helper threads join it)
        AURenderContextObserver obs = nullptr; UInt32 osz = sizeof obs;
        if (AudioUnitGetProperty(u, kAudioUnitProperty_RenderContextObserver, kAudioUnitScope_Global, 0, &obs, &osz) == noErr && obs) {
            static os_workgroup_interval_t wg = AudioWorkIntervalCreate("au_lifecycle", OS_CLOCK_MACH_ABSOLUTE_TIME, nullptr);
            AudioUnitRenderContext ctx{}; ctx.workgroup = wg; obs(&ctx);
            if (blocks == 8 && keep == nullptr) printf("  render context observer: given a workgroup (%s)\n", wg ? "made" : "none");
            Block_release(obs);
        } else if (blocks == 8 && keep == nullptr) printf("  render context observer: NOT offered\n");
    }
    CFPropertyListRef st = nullptr; sz = sizeof st;
    CK(AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz));
    std::vector<float> L(1024), R(1024);
    struct { AudioBufferList l; AudioBuffer b2; } bl;
    for (int k = 0; k < blocks; k++) {
        UInt32 n = 64 + (k * 37) % 960;
        bl.l.mNumberBuffers = 2;
        bl.l.mBuffers[0] = {1, n * 4, L.data()}; bl.b2 = {1, n * 4, R.data()};
        AudioTimeStamp ts{}; ts.mSampleTime = k * 1024.0; ts.mFlags = kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags fl = 0;
        CK(AudioUnitRender(u, &fl, &ts, 0, n, &bl.l));
        if (k % 7 == 3) { CK(AudioUnitSetParameter(u, 0, kAudioUnitScope_Global, 0, (k % 3) * 40.f, 0)); }
        if (k % 5 == 2) { { OSStatus ps_ = AudioUnitSetParameter(u, (int[]){0, 6, 8, 11}[(k / 5) % 4], kAudioUnitScope_Global, 0, (float)((k / 10) % 2), 0);
          if (ps_ && ps_ != kAudioUnitErr_InvalidParameter) { printf("FAIL set parameter -> %d\n", (int)ps_); return 1; } } }   // stomp a switch (or POLY/MONO): a section sleeps, wakes; a pedal with fewer knobs has no id 6, 8 or 11
        if (k % 11 == 5) { CK(AudioUnitReset(u, kAudioUnitScope_Global, 0)); }
        if (k % 13 == 6) { CK(AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)); }
        for (UInt32 i = 0; i < n; i++) if (!std::isfinite(L[i])) { printf("non-finite output\n"); return 1; }
    }
    CFRelease(st);
    if (keep) { *keep = u; return 0; }
    CK(AudioUnitUninitialize(u));
    CK(AudioComponentInstanceDispose(u));
    return 0;
}

// argv[1], optional: a built (not installed) bundle, registered in this process only.
// argv[2] argv[3], optional: its factory function and four-letter subtype (default PedalAUFactory BBP9), so the same
// test drives every pedal: FrostDS1 DS1AUFactory DS1c, FrostTubeScreamer TubeScreamerAUFactory TS80, FrostBassMaker BassAUFactory BsMk
int main(int argc, char **argv) {
    for (size_t i = 0; i < src.size(); i++) src[i] = 0.08f * std::sin(i * 0.0371f);
    const char *fac = argc > 2 ? argv[2] : "PedalAUFactory", *st = argc > 3 ? argv[3] : "BBP9";
    OSType theSub = ((OSType)st[0] << 24) | ((OSType)st[1] << 16) | ((OSType)st[2] << 8) | (OSType)st[3];
    if (argc > 1) {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)argv[1], strlen(argv[1]), true);
        CFBundleRef b = CFBundleCreate(nullptr, url);
        if (!b || !CFBundleLoadExecutable(b)) { printf("cannot load bundle\n"); return 1; }
        auto factory = (AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(b, CFStringCreateWithCString(nullptr, fac, kCFStringEncodingUTF8));
        if (!factory) { printf("no factory\n"); return 1; }
        AudioComponentDescription d{kAudioUnitType_Effect, theSub, 'FrML', 0, 0};
        AudioComponentRegister(&d, CFSTR("Frost pedal (test)"), 0x7fff0000, factory);
    }
    for (OSType sub : {theSub}) {
        printf("%s\n", st);
        for (double fs : {44100.0, 48000.0}) if (cycle(sub, fs, 8)) return 1;
        AudioUnit held = nullptr;
        if (cycle(sub, 44100, 50, &held)) return 1;                    // one stays open while others come and go
        for (int r = 0; r < 4; r++) if (cycle(sub, 44100, 30)) return 1;
        CK(AudioUnitUninitialize(held)); CK(AudioUnitInitialize(held)); // re-initialize a live one (FL does on a rate change)
        CK(AudioComponentInstanceDispose(held));                       // dispose without uninitializing (allowed)
    }
    printf("lifecycle ok\n");
    return 0;
}
