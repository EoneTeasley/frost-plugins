// A real-speed film of the plugin's window while a tune plays through the built plugin: 12 pictures a second (the
// window's own rate) with the plugin's own sound as the soundtrack. Also saves one still of each scene's band.
// Nothing is played aloud.   scene_movie <bundle> <out.mp4> <stills-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AVFoundation/AVFoundation.h>
#include "../src/chip_params.h"
#include <vector>
#include <cmath>

static void wav(NSString *path, const std::vector<float> &x) {
    FILE *f = fopen(path.UTF8String, "wb"); uint32_t n = (uint32_t)x.size(), bytes = n * 2, rate = 48000, br = rate * 2, riff = 36 + bytes, fmt = 16; uint16_t pcm = 1, ch = 1, al = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&al, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f); for (float v : x) { int16_t w = (int16_t)std::lround(std::fmax(-1, std::fmin(1, v)) * 32767); fwrite(&w, 2, 1, f); } fclose(f);
}
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 4) return 2;
        [NSApplication sharedApplication];
        CFBundleRef b = CFBundleCreate(nullptr, (__bridge CFURLRef)[NSURL fileURLWithPath:@(argv[1])]);
        if (!b || !CFBundleLoadExecutable(b)) { printf("cannot load bundle\n"); return 1; }
        auto factory = (AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(b, CFSTR("ChipAUFactory"));
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'FrCh', 'FrML', 0, 0};
        AudioComponent c = AudioComponentRegister(&d, CFSTR("Frost: Frost Chip (film)"), 0x7fff0000, factory);
        AudioUnit u; AudioComponentInstanceNew(c, &u);
        AudioStreamBasicDescription f{48000, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 1, 32, 0};
        AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
        if (AudioUnitInitialize(u)) { printf("cannot start the plugin\n"); return 1; }
        AudioUnitCocoaViewInfo info; UInt32 sz = sizeof info;
        AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &sz);
        Class fc = [[NSBundle bundleWithURL:(__bridge NSURL *)info.mCocoaAUViewBundleLocation] classNamed:(__bridge NSString *)info.mCocoaAUViewClass[0]];
        NSView *v = [[fc new] uiViewForAudioUnit:u withSize:NSZeroSize];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:v.bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO]; win.contentView = v;
        int Wp = (int)v.bounds.size.width, Hp = (int)v.bounds.size.height; Hp -= Hp % 2;

        NSString *tmpV = [@(argv[2]) stringByAppendingString:@".video.mp4"], *tmpA = [@(argv[2]) stringByAppendingString:@".audio.wav"];
        [[NSFileManager defaultManager] removeItemAtPath:tmpV error:nil]; [[NSFileManager defaultManager] removeItemAtPath:@(argv[2]) error:nil];
        AVAssetWriter *w = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:tmpV] fileType:AVFileTypeMPEG4 error:nil];
        AVAssetWriterInput *in = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:@{AVVideoCodecKey: AVVideoCodecTypeH264, AVVideoWidthKey: @(Wp), AVVideoHeightKey: @(Hp),
            AVVideoCompressionPropertiesKey: @{AVVideoAverageBitRateKey: @(6000000)}}];
        AVAssetWriterInputPixelBufferAdaptor *ad = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:in
            sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA), (id)kCVPixelBufferWidthKey: @(Wp), (id)kCVPixelBufferHeightKey: @(Hp)}];
        [w addInput:in]; [w startWriting]; [w startSessionAtSourceTime:kCMTimeZero];

        std::vector<float> audio; static std::vector<float> buf(1024); double st = 0; int frame = 0;
        auto render = [&](UInt32 n) { AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {1, n * 4, buf.data()}; AudioTimeStamp ts{}; ts.mSampleTime = st; ts.mFlags = kAudioTimeStampSampleTimeValid; st += n;
            AudioUnitRenderActionFlags fl = 0; AudioUnitRender(u, &fl, &ts, 0, n, &bl); audio.insert(audio.end(), buf.begin(), buf.begin() + n); };
        auto picture = [&]() {                       // one row of ground, one film frame
            for (int k = 0; k < 8; k++) render(500);
            [v performSelector:@selector(tick)];
            NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:Wp pixelsHigh:Hp bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
            [v cacheDisplayInRect:NSMakeRect(0, 0, Wp, Hp) toBitmapImageRep:rep];
            CVPixelBufferRef pb = nullptr; CVPixelBufferPoolCreatePixelBuffer(nullptr, ad.pixelBufferPool, &pb);
            CVPixelBufferLockBaseAddress(pb, 0);
            uint8_t *dst = (uint8_t *)CVPixelBufferGetBaseAddress(pb); size_t stride = CVPixelBufferGetBytesPerRow(pb); const uint8_t *src = rep.bitmapData;
            for (int y = 0; y < Hp; y++) for (int x = 0; x < Wp; x++) { const uint8_t *s = src + y * rep.bytesPerRow + x * 4; uint8_t *q = dst + y * stride + x * 4; q[0] = s[2]; q[1] = s[1]; q[2] = s[0]; q[3] = 255; }
            CVPixelBufferUnlockBaseAddress(pb, 0);
            while (!in.readyForMoreMediaData) [NSThread sleepForTimeInterval:0.01];
            [ad appendPixelBuffer:pb withPresentationTime:CMTimeMake(frame++, 12)]; CVPixelBufferRelease(pb);
        };
        auto still = [&](NSString *path) {
            NSRect r = NSMakeRect(0, 0, Wp, 198); NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:Wp * 2 pixelsHigh:396 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
            rep.size = r.size; [v cacheDisplayInRect:r toBitmapImageRep:rep]; [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES]; printf("wrote %s\n", path.UTF8String);
        };
        auto load = [&](const char *name) { AUPreset pr{0, nullptr}; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, name)) pr.presetNumber = i;
            AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr); return (int)pr.presetNumber; };
        // an original little tune (scale steps of C major, in twelfths of a second): rise, turn, fall, rest
        static const int tune[][2] = {{0, 3}, {4, 3}, {7, 3}, {12, 6}, {11, 2}, {9, 2}, {7, 5}, {4, 3}, {5, 3}, {7, 3}, {2, 6}, {0, 3}, {-5, 3}, {0, 8}, {-99, 10}};
        const char *names[3] = {"meadow", "fireside", "old-map"}, *sounds[3][2] = {{"HERO LEAD", "WHISTLE"}, {"WHISTLE", "FOUNTAIN HARP"}, {"FOUNTAIN HARP", "SQUARE LEAD"}};
        for (int sc = 0; sc < 3; sc++) {
            AudioUnitSetParameter(u, kcScene, kAudioUnitScope_Global, 0, (float)sc, 0);
            for (int k = 0; k < 6; k++) picture();                                   // a breath of quiet land first
            for (int pass = 0; pass < 2; pass++) {
                int base = kChipPresets[load(sounds[sc][pass])].note - 12;
                for (const auto &n : tune) {
                    if (n[0] > -90) MusicDeviceMIDIEvent(u, 0x90, base + n[0], 105, 0);
                    for (int k = 0; k < n[1]; k++) { if (k == n[1] - 1 && n[0] > -90) MusicDeviceMIDIEvent(u, 0x80, base + n[0], 0, 0); picture(); }
                    if (pass == 0 && &n == &tune[6]) still([@(argv[3]) stringByAppendingFormat:@"-%s.png", names[sc]]);
                }
            }
        }
        [in markAsFinished];
        dispatch_semaphore_t done = dispatch_semaphore_create(0); [w finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }]; dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        wav(tmpA, audio);
        // the film and its sound into one file
        AVMutableComposition *comp = [AVMutableComposition composition];
        AVURLAsset *va = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:tmpV]], *aa = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:tmpA]];
        AVAssetTrack *vt = [va tracksWithMediaType:AVMediaTypeVideo].firstObject, *at = [aa tracksWithMediaType:AVMediaTypeAudio].firstObject;
        if (!vt || !at) { printf("missing track (video %d audio %d)\n", vt != nil, at != nil); return 1; }
        [[comp addMutableTrackWithMediaType:AVMediaTypeVideo preferredTrackID:kCMPersistentTrackID_Invalid] insertTimeRange:CMTimeRangeMake(kCMTimeZero, va.duration) ofTrack:vt atTime:kCMTimeZero error:nil];
        [[comp addMutableTrackWithMediaType:AVMediaTypeAudio preferredTrackID:kCMPersistentTrackID_Invalid] insertTimeRange:CMTimeRangeMake(kCMTimeZero, CMTimeMinimum(va.duration, aa.duration)) ofTrack:at atTime:kCMTimeZero error:nil];
        AVAssetExportSession *ex = [[AVAssetExportSession alloc] initWithAsset:comp presetName:AVAssetExportPresetHighestQuality];
        ex.outputURL = [NSURL fileURLWithPath:@(argv[2])]; ex.outputFileType = AVFileTypeMPEG4;
        dispatch_semaphore_t d2 = dispatch_semaphore_create(0); [ex exportAsynchronouslyWithCompletionHandler:^{ dispatch_semaphore_signal(d2); }]; dispatch_semaphore_wait(d2, DISPATCH_TIME_FOREVER);
        printf("film: %s, %d pictures (%.1f s), %.1f s of sound, export %s\n", argv[2], frame, frame / 12.0, audio.size() / 48000.0, ex.status == AVAssetExportSessionStatusCompleted ? "ok" : ex.error.localizedDescription.UTF8String);
        [[NSFileManager defaultManager] removeItemAtPath:tmpV error:nil]; [[NSFileManager defaultManager] removeItemAtPath:tmpA error:nil];
        return ex.status == AVAssetExportSessionStatusCompleted ? 0 : 1;
    }
}
