// Plays the Bassbreaker measurement signal (tools/bbmeasure.hpp) out of the interface's LEFT line output only and
// records both of its inputs, for one take of the dial sheet (measure/README.md). LEFT only: the right output may still
// have a monitor speaker on it. It refuses to play unless the Mac's default output AND input are the Scarlett at
// 48 kHz, so the test tones can never come out of the laptop's own speakers. Nothing is monitored: the inputs are only
// written to disk, so the amp is never in a loop with itself.
//   clang++ -std=c++17 -O2 -arch arm64 -x objective-c++ -fobjc-arc tools/bbmeasure-run.mm -framework AVFoundation \
//     -framework CoreAudio -framework Foundation -o build/bbmeasure-run
//   build/bbmeasure-run <signal.wav> <out-prefix> [seconds of the file to play]
// Writes "<out-prefix> in1.wav" (the XLR input: the amp's DIRECT OUT) and "<out-prefix> in2.wav", then says what it
// heard on each: level, whether the interface clipped, whether the sync chirp is there and how late.
#import <AVFoundation/AVFoundation.h>
#import <CoreAudio/CoreAudio.h>
#include "bbmeasure.hpp"
#include "../../PedalCircuits/src/audio.hpp"
#include <cstdio>
#include <mutex>
#include <libproc.h>
#include <unistd.h>

// every OTHER program that has sound going out right now: whatever it plays leaves the same line output and goes into
// the amp with the test file (2026-11-23: a browser tab and FL Studio were both on the interface during a run)
static std::vector<std::string> othersPlaying() {
    std::vector<std::string> names;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyProcessObjectList, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 sz = 0; if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &a, 0, nullptr, &sz)) return names;
    std::vector<AudioObjectID> ps(sz / sizeof(AudioObjectID)); AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &sz, ps.data());
    for (AudioObjectID p : ps) {
        pid_t pid = 0; UInt32 s = sizeof pid, out = 0;
        AudioObjectPropertyAddress pa = {kAudioProcessPropertyPID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain}; AudioObjectGetPropertyData(p, &pa, 0, nullptr, &s, &pid);
        pa.mSelector = kAudioProcessPropertyIsRunningOutput; s = sizeof out; AudioObjectGetPropertyData(p, &pa, 0, nullptr, &s, &out);
        if (!out || pid == getpid()) continue;
        char path[PROC_PIDPATHINFO_MAXSIZE] = ""; proc_pidpath(pid, path, sizeof path);
        const char *b = strrchr(path, '/'); names.push_back(b ? b + 1 : path);
    }
    return names;
}
// the default output device's sample rate; set48 puts it at 48 kHz (FL Studio left it at 44.1 kHz mid-run)
static double deviceRate(bool set48) {
    AudioDeviceID dev = 0; UInt32 sz = sizeof dev;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &sz, &dev);
    a.mSelector = kAudioDevicePropertyNominalSampleRate; Float64 r = 0; sz = sizeof r;
    if (set48) { r = 48000; AudioObjectSetPropertyData(dev, &a, 0, nullptr, sz, &r); for (int i = 0; i < 30; i++) { usleep(100000); Float64 q = 0; sz = sizeof q; AudioObjectGetPropertyData(dev, &a, 0, nullptr, &sz, &q); if (q == 48000) break; } }
    r = 0; sz = sizeof r; AudioObjectGetPropertyData(dev, &a, 0, nullptr, &sz, &r);
    return r;
}

static std::string deviceName(AudioObjectPropertySelector which) {
    AudioDeviceID dev = 0; UInt32 sz = sizeof dev;
    AudioObjectPropertyAddress a = {which, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &sz, &dev)) return "";
    CFStringRef name = nullptr; sz = sizeof name; a.mSelector = kAudioObjectPropertyName;
    if (AudioObjectGetPropertyData(dev, &a, 0, nullptr, &sz, &name) || !name) return "";
    std::string s = [(__bridge_transfer NSString *)name UTF8String];
    return s;
}
static double dB(double v) { return 20 * std::log10(std::max(v, 1e-12)); }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: bbmeasure-run <signal.wav> <out-prefix> [seconds]\n"); return 2; }
        const std::string out = deviceName(kAudioHardwarePropertyDefaultOutputDevice), inp = deviceName(kAudioHardwarePropertyDefaultInputDevice);
        printf("output: %s   input: %s\n", out.c_str(), inp.c_str());
        if (out.find("Scarlett") == std::string::npos || inp.find("Scarlett") == std::string::npos) { printf("REFUSED: the default output and input must both be the Scarlett (nothing was played)\n"); return 3; }
        const auto others = othersPlaying();
        if (!others.empty()) { printf("REFUSED: other programs have sound going out of the interface (nothing was played):"); for (auto &n : others) printf(" [%s]", n.c_str()); printf("\n"); return 6; }
        if (deviceRate(false) != 48000) printf("the interface was at %.0f Hz: set back to %.0f Hz\n", deviceRate(false), deviceRate(true));
        AVAuthorizationStatus st = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
        printf("recording permission: %s\n", st == AVAuthorizationStatusAuthorized ? "granted" : st == AVAuthorizationStatusNotDetermined ? "not asked yet" : "DENIED");
        if (st == AVAuthorizationStatusNotDetermined) {
            dispatch_semaphore_t sem = dispatch_semaphore_create(0); __block BOOL ok = NO;
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL g) { ok = g; dispatch_semaphore_signal(sem); }];
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 60 * NSEC_PER_SEC));
            printf("asked: %s\n", ok ? "granted" : "not granted");
            if (!ok) return 4;
        } else if (st != AVAuthorizationStatusAuthorized) return 4;

        audio::Wav w = audio::readWav(argv[1]);
        const double secs = argc > 3 ? std::min(atof(argv[3]), w.mono.size() / 48000.0) : w.mono.size() / 48000.0;
        const AVAudioFrameCount n = (AVAudioFrameCount)(secs * 48000);
        AVAudioEngine *eng = [AVAudioEngine new];
        AVAudioInputNode *in = eng.inputNode;
        AVAudioFormat *inFmt = [in outputFormatForBus:0];
        printf("input format: %.0f Hz, %u channels\n", inFmt.sampleRate, (unsigned)inFmt.channelCount);
        if (w.rate != 48000 || inFmt.sampleRate != 48000) { printf("REFUSED: everything must be at 48 kHz (nothing was played)\n"); return 3; }
        AVAudioFormat *fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:2];
        AVAudioPlayerNode *pl = [AVAudioPlayerNode new]; [eng attachNode:pl];
        [eng connect:pl to:eng.mainMixerNode format:fmt];
        eng.mainMixerNode.outputVolume = 1.0;
        AVAudioPCMBuffer *buf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:fmt frameCapacity:n]; buf.frameLength = n;
        for (AVAudioFrameCount i = 0; i < n; i++) { buf.floatChannelData[0][i] = w.mono[i]; buf.floatChannelData[1][i] = 0.f; }   // LEFT only
        __block std::vector<float> r1, r2; std::mutex mx; std::mutex *pm = &mx;
        [in installTapOnBus:0 bufferSize:4096 format:inFmt block:^(AVAudioPCMBuffer *b, AVAudioTime *) {
            std::lock_guard<std::mutex> g(*pm);
            const float *a = b.floatChannelData[0], *c = b.format.channelCount > 1 ? b.floatChannelData[1] : nullptr;
            r1.insert(r1.end(), a, a + b.frameLength); if (c) r2.insert(r2.end(), c, c + b.frameLength);
        }];
        NSError *err = nil; [eng prepare];
        if (![eng startAndReturnError:&err]) { printf("could not start: %s\n", err.localizedDescription.UTF8String); return 5; }
        [NSThread sleepForTimeInterval:0.4];
        [pl scheduleBuffer:buf completionHandler:nil]; [pl play];
        [NSThread sleepForTimeInterval:secs + 1.0];
        [pl stop]; [in removeTapOnBus:0]; [eng stop];
        std::lock_guard<std::mutex> g(mx);
        const std::string pre = argv[2];
        audio::writeWav(pre + " in1.wav", r1, 48000); if (!r2.empty()) audio::writeWav(pre + " in2.wav", r2, 48000);
        const auto chirp = bbmeasure::syncChirp(); double cn = 0; for (float v : chirp) cn += (double)v * v;
        int which = 1;
        for (const auto *r : {&r1, &r2}) {
            if (r->empty()) { which++; continue; }
            double pk = 0, e = 0; long clipped = 0; for (float v : *r) { pk = std::max(pk, (double)std::fabs(v)); e += (double)v * v; if (std::fabs(v) >= 0.999f) clipped++; }
            const long at = bbmeasure::findSync(*r, secs + 1.0);
            double a = 0, b = 0; if (at >= 0) for (size_t i = 0; i < chirp.size() && at + (long)i < (long)r->size(); i++) { a += (double)(*r)[at + i] * chirp[i]; b += (double)(*r)[at + i] * (*r)[at + i]; }
            const double match = b > 0 ? std::fabs(a) / std::sqrt(b * cn) : 0;      // 1 = the chirp exactly, 0 = nothing like it
            printf("input %d: %.2f s, peak %.1f dBFS, rms %.1f dBFS, %ld clipped samples; sync %s (likeness %.2f) at %.3f s, chirp heard at %.1f dB re the file\n",
                   which, r->size() / 48000.0, dB(pk), dB(std::sqrt(e / r->size())), clipped, match > 0.5 ? "FOUND" : "not found", match, at / 48000.0, dB(std::sqrt(b / cn)));
            which++;
        }
    }
    return 0;
}
