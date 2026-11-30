// room_swap: the reverb's room is rebuilt when a knob turns (on the plugin's helper thread, after the knobs hold still
// 0.15 s) and swapped in while it plays. Drive that through the BUILT bundle in real time: a click into the default
// room (2.4 s) dies away by 3 s; turn DECAY to the top (a 20 s room), keep playing silence in real time until the
// new room is in, click again: 3 s later it must still ring. Then time the biggest room: how much of one core it
// takes to play it, at FL's 208-sample buffers.
//   room_swap <FrostBoothFX.component>
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include <vector>
#include <cmath>
#include "../../FrostSuite/kit/host_check.h"   // after <vector>: the kit header uses std::initializer_list without including it
#include <mach/mach_time.h>
#include <unistd.h>

static std::vector<float> gIn; static size_t gAt = 0;
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) for (UInt32 i = 0; i < n; i++) static_cast<float *>(io->mBuffers[b].mData)[i] = gAt + i < gIn.size() ? gIn[gAt + i] : 0;
    return noErr;
}
int main(int argc, char **argv) {
    @autoreleasepool {
        AudioComponentDescription d{kAudioUnitType_Effect, 'FBRv', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("BoothReverbAUFactory"), d, CFSTR("Frost: Booth Reverb (swap test)"));
        if (!c) { printf("cannot load\n"); return 1; }
        AudioUnit au; AudioComponentInstanceNew(c, &au);
        const double SR = 48000;
        AudioStreamBasicDescription fm{SR, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fm, sizeof fm);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fm, sizeof fm);
        UInt32 mx = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mx, sizeof mx);
        AURenderCallbackStruct cb{feed, nullptr}; AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
        AudioUnitSetParameter(au, 9, kAudioUnitScope_Global, 0, 100, 0);   // WET
        AudioUnitSetParameter(au, 10, kAudioUnitScope_Global, 0, 0, 0);    // DRY
        AudioUnitInitialize(au);
        std::vector<float> L(512), R(512); AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid; double t = 0;
        mach_timebase_info_data_t tb; mach_timebase_info(&tb); double busy = 0;
        auto render = [&](size_t n, double *energy) {
            struct { AudioBufferList l; AudioBuffer x; } bl; bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, (UInt32)n * 4, L.data()}; bl.l.mBuffers[1] = {1, (UInt32)n * 4, R.data()};
            AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = t;
            uint64_t a = mach_absolute_time(); AudioUnitRender(au, &fl, &ts, 0, (UInt32)n, &bl.l); busy += (mach_absolute_time() - a) * tb.numer / tb.denom / 1e9;
            t += n; gAt += n;
            if (energy) for (size_t i = 0; i < n; i++) *energy += L[i] * L[i] + R[i] * R[i];
        };
        auto clickThen = [&](double fromS, double toS) {     // a click, then the energy fromS..toS after it
            gIn.assign(1, 1.0f); gAt = 0; double e = 0; size_t from = (size_t)(fromS * SR), to = (size_t)(toS * SR);
            for (size_t done = 0; done < to; done += 208) { double *p = done >= from ? &e : nullptr; render(208, p); }
            return 10 * std::log10(e + 1e-30);
        };
        double near0 = clickThen(0, 0.5), late0 = clickThen(3, 4);
        printf("default room (2.4 s): first 0.5 s %.1f dB, 3-4 s after the click %.1f dB\n", near0, late0);
        AudioUnitSetParameter(au, 3, kAudioUnitScope_Global, 0, 100, 0);   // DECAY to the top: a 20 s room (12 s long)
        gIn.clear(); gAt = 0; busy = 0;
        uint64_t s0 = mach_absolute_time();
        for (int i = 0; i < 115; i++) { render(208, nullptr); usleep(4333); }     // half a second of silence, in real time
        printf("half a second of silence played in real time (%.2f s wall)\n", (mach_absolute_time() - s0) * tb.numer / tb.denom / 1e9);
        busy = 0; double late1 = clickThen(3, 4); double played = 4.0;
        printf("after DECAY 100%%: 3-4 s after the click %.1f dB\n", late1);
        bool ok = late0 < near0 - 50 && late1 > near0 - 25;
        printf("the new room is in and rings (default fell %.0f dB by 3 s, the big room %.0f dB): %s\n", near0 - late0, near0 - late1, ok ? "ok" : "FAIL");
        printf("cost of the biggest room (12 s): %.1f%% of one core at 208-sample buffers\n", 100 * busy / played);
        AudioUnitUninitialize(au); AudioComponentInstanceDispose(au);
        return ok ? 0 : 1;
    }
}
