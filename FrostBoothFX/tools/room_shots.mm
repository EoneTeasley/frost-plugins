// room_shots: FROST REVERB's room (au/BoothView.mm drawRoom), photographed from the BUILT bundle the way a host opens
// it: the whole window at its default, then the room alone with each knob at LOW and HIGH (the rest at default), the
// factory presets, and the room while sound plays through the plugin (the live rings). It lays the rooms out as one
// sheet, LOW left of HIGH, each pair under the knob's name, and writes every picture on its own too.
//   room_shots <FrostBoothFX.component> <out-dir>
// Build: clang++ -std=c++17 -fobjc-arc tools/room_shots.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -o build/room_shots
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../au/fx_params.h"
#include <vector>
#include <string>
#include <cmath>
#include "../../FrostSuite/kit/host_check.h"

static const double SR = 48000;
static double gT = 0; static bool gLoud = false;
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 i = 0; i < n; i++, gT += 1 / SR) {
        float x = gLoud ? (float)(0.6 * std::sin(2 * M_PI * 220 * gT)) : 0.f;
        for (UInt32 c = 0; c < io->mNumberBuffers; c++) static_cast<float *>(io->mBuffers[c].mData)[i] = x;
    }
    return noErr;
}
static void spin(double s) { [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:s]]; }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) return 2;
        [NSApplication sharedApplication];
        NSString *out = @(argv[2]);
        [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
        AudioComponentDescription d{kAudioUnitType_Effect, 'FBRv', 'FrML', 0, 0};
        AudioComponent comp = frost::hostcheck::registerBundle(argv[1], CFSTR("BoothReverbAUFactory"), d, CFSTR("Frost: Booth Reverb (test)"));
        if (!comp) { printf("cannot load the bundle\n"); return 1; }
        const FxSpec &S = kSpecs[kReverb];
        AudioUnit au; AudioComponentInstanceNew(comp, &au);
        AudioStreamBasicDescription f{SR, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f);
        AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f);
        UInt32 mx = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mx, sizeof mx);
        AURenderCallbackStruct cb{feed, nullptr}; AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb);
        if (AudioUnitInitialize(au)) { printf("cannot initialise\n"); return 1; }
        NSView *v = frost::hostcheck::openWindow(au);
        if (!v) { printf("no window\n"); return 1; }
        const CGFloat H = v.bounds.size.height;
        const NSRect room = NSMakeRect(16, 64, 450 - 22, H - 62 - 14);           // BoothView.mm: BAR + 2, ROOMW - 22, _H - BAR - 14
        auto idx = [&](const char *k) { for (int i = 0; i < S.nParams; i++) if (!strcmp(S.p[i].key, k)) return i; return -1; };
        auto set = [&](const char *k, double b) { int i = idx(k); AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, (Float32)fxToHost(S.p[i], b), 0); };
        auto home = [&] { for (int i = 0; i < S.nParams; i++) AudioUnitSetParameter(au, i, kAudioUnitScope_Global, 0, (Float32)fxToHost(S.p[i], S.p[i].def), 0); };
        auto grab = [&](NSString *name) {
            [v setNeedsDisplay:YES]; [v displayIfNeeded];
            for (NSView *s in v.subviews) { [s setNeedsDisplay:YES]; [s displayIfNeeded]; }
            NSBitmapImageRep *rep = frost::hostcheck::snapshot(v, 2);
            frost::hostcheck::writePNG(rep, [out stringByAppendingPathComponent:[name stringByAppendingString:@"-window.png"]]);
            CGImageRef crop = CGImageCreateWithImageInRect(rep.CGImage, CGRectMake(room.origin.x * 2, room.origin.y * 2, room.size.width * 2, room.size.height * 2));
            NSBitmapImageRep *c = [[NSBitmapImageRep alloc] initWithCGImage:crop]; CGImageRelease(crop);
            frost::hostcheck::writePNG(c, [out stringByAppendingPathComponent:[name stringByAppendingString:@".png"]]);
            return c;
        };
        home(); spin(0.1);
        grab(@"default");

        struct Pair { const char *label, *key; double lo, hi; const char *loWord, *hiWord; };
        const Pair pairs[] = {
            {"ROOM SIZE", "size", 0, 1, "LOW", "HIGH"}, {"DECAY", "decay", 0.05, 0.95, "LOW", "HIGH"},
            {"WET", "wet", 0, 1, "LOW", "HIGH"},          {"PRE-DELAY", "pre", 0, 0.7, "LOW", "HIGH"},
            {"DIFFUSION", "diff", 0.05, 1, "LOW", "HIGH"}, {"HIGH DAMP", "damp", 1, 0.15, "OFF", "ON"},
            {"EARLY", "er", 0, 1, "LOW", "HIGH"},          {"SEP", "sep", 0, 1, "MONO", "WIDE"},
            {"LOW CUT", "locut", 0, 0.7, "OFF", "ON"},     {"HIGH CUT", "hicut", 1, 0.2, "OFF", "ON"},
            {"DRY", "dry", 0, 1, "LOW", "HIGH"},
        };
        std::vector<NSBitmapImageRep *> lo, hi;
        for (const Pair &p : pairs) {
            home(); set(p.key, p.lo); lo.push_back(grab([NSString stringWithFormat:@"%s-%s", p.key, p.loWord]));
            home(); set(p.key, p.hi); hi.push_back(grab([NSString stringWithFormat:@"%s-%s", p.key, p.hiWord]));
        }
        // the factory presets
        for (int i = 0; i < S.nPresets; i++) {
            AUPreset pr{i, CFSTR("x")}; AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
            grab([[NSString stringWithFormat:@"preset-%s", S.presets[i].name] stringByReplacingOccurrencesOfString:@" " withString:@"-"]);
        }
        // live: sound through the plugin, the window's own clock ticking; rings at many ages, then the room after
        home(); set("decay", 0.6);
        std::vector<float> oL(512), oR(512); AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid; double st = 0;
        auto render = [&](int blocks) {
            for (int b = 0; b < blocks; b++) {
                struct { AudioBufferList l; AudioBuffer extra; } bl;
                bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, 512 * 4, oL.data()}; bl.l.mBuffers[1] = {1, 512 * 4, oR.data()};
                AudioUnitRenderActionFlags fl = 0; ts.mSampleTime = st; st += 512;
                AudioUnitRender(au, &fl, &ts, 0, 512, &bl.l);
            }
        };
        for (int beat = 0; beat < 8; beat++) { gLoud = beat % 2 == 0; render(4); spin(0.12); }
        gLoud = false; render(2); spin(0.05);
        grab(@"live-playing");
        spin(1.2); grab(@"live-tail");

        // the sheet: the knob's name, then LOW and HIGH side by side; 4 knobs across
        const int cols = 3, np = (int)lo.size();
        const CGFloat tw = lo[0].pixelsWide, th = lo[0].pixelsHigh, pad = 24, head = 70, gap = 12;
        const CGFloat cw = 2 * tw + gap, ch = head + th;
        const int rows = (np + cols - 1) / cols;
        const CGFloat SW = pad + cols * (cw + pad), SH = 110 + rows * (ch + pad);
        NSBitmapImageRep *sheet = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:(NSInteger)SW pixelsHigh:(NSInteger)SH
            bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:sheet]; [NSGraphicsContext setCurrentContext:gc];
        [[NSColor colorWithSRGBRed:0.024 green:0.063 blue:0.12 alpha:1] setFill]; NSRectFill(NSMakeRect(0, 0, SW, SH));
        NSDictionary *big = @{NSFontAttributeName: [NSFont fontWithName:@"ArialRoundedMTBold" size:44] ?: [NSFont boldSystemFontOfSize:44], NSForegroundColorAttributeName: NSColor.whiteColor};
        NSDictionary *mid = @{NSFontAttributeName: [NSFont fontWithName:@"ArialRoundedMTBold" size:32] ?: [NSFont boldSystemFontOfSize:32], NSForegroundColorAttributeName: NSColor.whiteColor};
        NSDictionary *sm = @{NSFontAttributeName: [NSFont fontWithName:@"ArialRoundedMTBold" size:22] ?: [NSFont boldSystemFontOfSize:22], NSForegroundColorAttributeName: [NSColor colorWithWhite:0.85 alpha:1]};
        [@"FROST REVERB · WHAT EACH KNOB DOES TO THE ROOM (the real window, built)" drawAtPoint:NSMakePoint(pad, SH - 80) withAttributes:big];
        for (int i = 0; i < np; i++) {
            CGFloat x = pad + (i % cols) * (cw + pad), yTop = SH - 110 - (i / cols) * (ch + pad);   // (not flipped: y up)
            [@(pairs[i].label) drawAtPoint:NSMakePoint(x, yTop - 44) withAttributes:mid];
            [lo[i] drawInRect:NSMakeRect(x, yTop - ch, tw, th)];
            [hi[i] drawInRect:NSMakeRect(x + tw + gap, yTop - ch, tw, th)];
            [@(pairs[i].loWord) drawAtPoint:NSMakePoint(x + 8, yTop - head + 2) withAttributes:sm];
            [@(pairs[i].hiWord) drawAtPoint:NSMakePoint(x + tw + gap + 8, yTop - head + 2) withAttributes:sm];
        }
        [NSGraphicsContext restoreGraphicsState];
        frost::hostcheck::writePNG(sheet, [out stringByAppendingPathComponent:@"SHEET-knobs.png"]);
        printf("wrote %s\n", [out UTF8String]);
        AudioUnitUninitialize(au);
        return 0;
    }
}
