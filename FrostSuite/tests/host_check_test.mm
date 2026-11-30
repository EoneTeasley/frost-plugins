// Self-test for kit/host_check.h. Every check has a control that must read differently. Nothing is installed and
// nothing is played aloud: the plugins are BUILT bundles registered in this process only, and their sound is read as
// numbers. Build and run: see tests/README.md.
//   Usage: host_check_test <out-dir> [<FrostChip.component> <FrostCompressor.component>]
// (the two bundles default to ~/RiderProjects/FrostChip/au/build and ~/RiderProjects/FrostCompressor/au/build)
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../kit/host_check.h"
#include <unistd.h>
#include <fcntl.h>
#include <string>

namespace hc = frost::hostcheck;

// a picture whose every pixel is known: four coloured quarters and a diagonal
@interface HCPattern : NSView
@end
@implementation HCPattern
- (void)drawRect:(NSRect)r {
    NSSize s = self.bounds.size;
    [[NSColor colorWithDeviceRed:0.9 green:0.1 blue:0.1 alpha:1] setFill]; NSRectFill(NSMakeRect(0, 0, s.width / 2, s.height / 2));
    [[NSColor colorWithDeviceRed:0.1 green:0.8 blue:0.2 alpha:1] setFill]; NSRectFill(NSMakeRect(s.width / 2, 0, s.width / 2, s.height / 2));
    [[NSColor colorWithDeviceRed:0.1 green:0.2 blue:0.9 alpha:1] setFill]; NSRectFill(NSMakeRect(0, s.height / 2, s.width / 2, s.height / 2));
    [[NSColor colorWithDeviceWhite:0.95 alpha:1] setFill]; NSRectFill(NSMakeRect(s.width / 2, s.height / 2, s.width / 2, s.height / 2));
    NSBezierPath *p = [NSBezierPath bezierPath]; [p moveToPoint:NSZeroPoint]; [p lineToPoint:NSMakePoint(s.width, s.height)];
    p.lineWidth = 3; [[NSColor blackColor] setStroke]; [p stroke];
}
@end

// a view that writes down every mouse event it is sent: D/G/U and where (in its own coordinates)
@interface HCRecorder : NSView { @public std::string log; std::vector<NSPoint> at; std::vector<NSInteger> counts; }
@end
@implementation HCRecorder
- (void)note:(char)k event:(NSEvent *)e { log += k; at.push_back([self convertPoint:e.locationInWindow fromView:nil]); counts.push_back(e.clickCount); }
- (void)mouseDown:(NSEvent *)e { [self note:'D' event:e]; }
- (void)mouseDragged:(NSEvent *)e { [self note:'G' event:e]; }
- (void)mouseUp:(NSEvent *)e { [self note:'U' event:e]; }
@end

static NSData *fileBytes(NSString *p) { return [NSData dataWithContentsOfFile:p] ?: [NSData data]; }
static float peak(const std::vector<float> &x) { float m = 0; for (float v : x) m = std::isfinite(v) ? std::max(m, std::fabs(v)) : INFINITY; return m; }

// what check() prints, captured from stdout into a string
static std::string captured(void (^f)(void)) {
    fflush(stdout); char path[] = "/tmp/hc_capture_XXXXXX"; int fd = mkstemp(path), keep = dup(1);
    dup2(fd, 1); f(); fflush(stdout); dup2(keep, 1); close(keep);
    std::string s; lseek(fd, 0, SEEK_SET); char b[512]; ssize_t n; while ((n = read(fd, b, sizeof b)) > 0) s.append(b, n);
    close(fd); unlink(path); return s;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        setvbuf(stdout, nullptr, _IONBF, 0);
        if (argc < 2) { printf("usage: host_check_test <out-dir> [<FrostChip.component> <FrostCompressor.component>]\n"); return 2; }
        [NSApplication sharedApplication];
        NSString *out = @(argv[1]); [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
        NSString *home = NSHomeDirectory();
        std::string chipPath = argc > 2 ? argv[2] : [home stringByAppendingString:@"/RiderProjects/FrostChip/au/build/FrostChip.component"].UTF8String;
        std::string compPath = argc > 3 ? argv[3] : [home stringByAppendingString:@"/RiderProjects/FrostCompressor/au/build/FrostCompressor.component"].UTF8String;

        // ---------------- check() and its counters: the exact lines the pasted copies printed
        int ok0 = hc::oks(), bad0 = hc::fails();
        std::string got = captured(^{ hc::check(true, "plain"); hc::check(false, "one value", 1.5); hc::check(true, "with control", 2, 3); });
        int dOk = hc::oks() - ok0, dBad = hc::fails() - bad0;
        hc::oks() = ok0; hc::fails() = bad0;     // the three above were the subject, not results
        hc::check(got == "ok    plain\nFAIL  one value: 1.5\nok    with control: 2 (control 3)\n", "check() prints the three line shapes exactly");
        hc::check(dOk == 2 && dBad == 1, "check() counts 2 ok and 1 FAIL for them", dOk, dBad);

        // ---------------- snapshot / writePNG / shot
        HCPattern *pat = [[HCPattern alloc] initWithFrame:NSMakeRect(0, 0, 120, 80)];
        NSWindow *pw = [[NSWindow alloc] initWithContentRect:pat.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        pw.releasedWhenClosed = NO; [pw.contentView addSubview:pat];
        NSBitmapImageRep *r2 = hc::snapshot(pat), *r1 = hc::snapshot(pat, 1);
        hc::check(r2.pixelsWide == 240 && r2.pixelsHigh == 160, "snapshot is 2x by default: 240 x 160 pixels", r2.pixelsWide, r2.pixelsHigh);
        hc::check(r1.pixelsWide == 120 && r1.pixelsHigh == 80, "snapshot(v, 1) is 1x: 120 x 80 (control for the scale)", r1.pixelsWide, r1.pixelsHigh);
        NSColor *bl = [r2 colorAtX:20 y:20], *tr = [r2 colorAtX:220 y:140];     // bitmap rows run top-down; the view is not flipped
        hc::check(bl.blueComponent > 0.8 && bl.redComponent < 0.3, "top-left of the picture is the blue quarter", bl.blueComponent);
        hc::check(tr.greenComponent > 0.7 && tr.redComponent < 0.3, "bottom-right of the picture is the green quarter", tr.greenComponent);
        NSString *pShot = [out stringByAppendingPathComponent:@"shot.png"], *pW2 = [out stringByAppendingPathComponent:@"writepng-2x.png"],
                 *pW1 = [out stringByAppendingPathComponent:@"writepng-1x.png"];
        hc::shot(pat, pShot);
        bool wrote = hc::writePNG(hc::snapshot(pat, 2), pW2) && hc::writePNG(r1, pW1);
        hc::check(wrote, "writePNG says it wrote both files");
        hc::check([fileBytes(pShot) isEqualToData:fileBytes(pW2)], "shot() writes the same bytes as writePNG(snapshot(v, 2))", fileBytes(pShot).length, fileBytes(pW2).length);
        hc::check(![fileBytes(pShot) isEqualToData:fileBytes(pW1)], "and not the bytes of the 1x picture (control)", fileBytes(pShot).length, fileBytes(pW1).length);
        hc::check(!hc::writePNG(r1, @"/nonexistent-dir/x.png"), "writePNG says false when it cannot write (control)");

        // ---------------- click / clickDrag
        HCRecorder *rec = [[HCRecorder alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
        NSWindow *rw = [[NSWindow alloc] initWithContentRect:rec.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        rw.releasedWhenClosed = NO; [rw.contentView addSubview:rec];
        hc::click(rec, NSMakePoint(30, 40), 0, 2);
        hc::check(rec->log == "DU" && NSEqualPoints(rec->at[0], NSMakePoint(30, 40)) && rec->counts[0] == 2, "click: down and up where asked, with its click count");
        rec->log.clear(); rec->at.clear(); rec->counts.clear();
        hc::clickDrag(rec, NSMakePoint(50, 60), NSMakePoint(50, 60));
        hc::check(rec->log == "DGU" && NSEqualPoints(rec->at[1], NSMakePoint(50, 60)), "clickDrag(v, p, p): down, one drag and up, all at p");
        rec->log.clear(); rec->at.clear(); rec->counts.clear();
        hc::clickDrag(rec, NSMakePoint(170, 252), NSMakePoint(170, 102), 10);
        bool even = rec->log == "DGGGGGGGGGGU";
        for (int k = 1; k <= 10 && even; k++) even = NSEqualPoints(rec->at[k], NSMakePoint(170, 252 - 15 * k));
        hc::check(even && NSEqualPoints(rec->at[11], NSMakePoint(170, 102)), "clickDrag 150 px in 10 steps: a drag every 15 px, up at the end");
        rec->log.clear(); rec->at.clear(); rec->counts.clear();
        hc::clickDrag(rec, NSMakePoint(10.1, 10.3), NSMakePoint(77.7, 33.3), 3);
        hc::check(rec->log == "DGGGU" && NSEqualPoints(rec->at[3], NSMakePoint(77.7, 33.3)) && NSEqualPoints(rec->at[4], NSMakePoint(77.7, 33.3)),
                  "the last drag lands exactly on the end point (no rounding), and so does the up");
        hc::check(rec->log != "DU", "a drag is not a click (control: the recorder tells them apart)");

        // ---------------- floatFormat / Src / feed
        AudioStreamBasicDescription f = hc::floatFormat(48000, 2);
        hc::check(f.mSampleRate == 48000 && f.mFormatID == kAudioFormatLinearPCM && f.mChannelsPerFrame == 2 && f.mBitsPerChannel == 32 &&
                  f.mBytesPerFrame == 4 && (f.mFormatFlags & kAudioFormatFlagIsNonInterleaved) && (f.mFormatFlags & kAudioFormatFlagIsFloat),
                  "floatFormat: 48 kHz, 2 channels, 32-bit float, non-interleaved");
        hc::Src src; src.x[0] = {1, 2, 3}; src.x[1] = {-1, -2, -3}; src.pos = 1;
        float b0[4], b1[4], b2[4];
        struct { AudioBufferList l; AudioBuffer more[2]; } abl; abl.l.mNumberBuffers = 3;
        abl.l.mBuffers[0] = {1, 16, b0}; abl.more[0] = {1, 16, b1}; abl.more[1] = {1, 16, b2};
        hc::feed(&src, nullptr, nullptr, 0, 4, &abl.l);
        hc::check(b0[0] == 2 && b0[1] == 3 && b0[2] == 0 && b0[3] == 0, "feed: channel 0 from pos, silence past the end");
        hc::check(b1[0] == -2 && b2[0] == -2 && b2[1] == -3 && b2[2] == 0, "feed: channel 1 and any after it read the second channel");

        // ---------------- an instrument: Frost Chip's BUILT bundle
        AudioComponent chip = hc::registerBundle(chipPath.c_str(), CFSTR("ChipAUFactory"), {kAudioUnitType_MusicDevice, 'FrCh', 'FrML', 0, 0}, CFSTR("Frost: Frost Chip (kit self-test)"));
        hc::check(chip != nullptr, ("registerBundle: Frost Chip from " + chipPath).c_str());
        if (chip) {
            AudioUnit u = hc::openInstrument(chip, 48000, 2), quiet = hc::openInstrument(chip, 48000, 2);
            hc::check(u && quiet, "openInstrument: two Frost Chips open at 48 kHz stereo");
            std::vector<float> L, R, qL, qR; double t0 = hc::renderClock(); bool rendered = true;
            MusicDeviceMIDIEvent(u, 0x90, 60, 100, 0);
            for (int k = 0; k < 20; k++) rendered &= hc::render(u, 512, L, &R) == noErr;
            for (int k = 0; k < 20; k++) rendered &= hc::render(quiet, 512, qL, &qR) == noErr;
            hc::check(rendered && L.size() == 10240 && R.size() == 10240, "render: 20 blocks of 512 appended to L and R", L.size());
            hc::check(hc::renderClock() - t0 == 40 * 512, "render: the one sample clock moved on by every frame rendered", hc::renderClock() - t0);
            hc::check(peak(L) > 0.01f && std::isfinite(peak(L)), "a key sent as MIDI sounds (peak, control = the Chip with no key)", peak(L), peak(qL));
            hc::check(peak(qL) == 0, "the Chip with no key is silent (the control)", peak(qL));
            AudioUnit mono = hc::openInstrument(chip, 48000, 1);
            std::vector<float> M, M2; MusicDeviceMIDIEvent(mono, 0x90, 60, 100, 0);
            OSStatus em = hc::render(mono, 256, M), e2 = hc::render(u, 256, M2);
            hc::check(em == noErr && M.size() == 256 && peak(M) > 0.01f, "render with no R on a mono Chip: 256 appended, and it sounds", M.size(), peak(M));
            hc::check(e2 != noErr && M2.empty(), "render with no R on a STEREO Chip is refused and appends nothing (control)", e2);
            std::vector<float> big; OSStatus e = hc::render(mono, 4096, big, nullptr);
            hc::check(e != noErr && big.empty(), "render past the frames-per-slice is refused and appends nothing", e);
            AudioComponentInstanceDispose(u); AudioComponentInstanceDispose(quiet); AudioComponentInstanceDispose(mono);
        }

        // ---------------- an effect: Frost Compressor's BUILT bundle, its side chain, and its window closing
        AudioComponent comp = hc::registerBundle(compPath.c_str(), CFSTR("CompAUFactory"), {kAudioUnitType_Effect, 'FrCp', 'FrML', 0, 0}, CFSTR("Frost: Frost Compressor (kit self-test)"));
        hc::check(comp != nullptr, ("registerBundle: Frost Compressor from " + compPath).c_str());
        if (comp) {
            hc::Src tone, none, kick; for (int c = 0; c < 2; c++) { tone.x[c].resize(48000); for (int i = 0; i < 48000; i++) tone.x[c][i] = 0.3f * sinf(2 * M_PI * 220 * i / 48000.0); }
            AudioUnit u = hc::openEffect(comp, 48000, 2, {hc::feed, &tone}), z = hc::openEffect(comp, 48000, 2, {hc::feed, &none});
            hc::check(u && z, "openEffect: two Frost Compressors open, each fed by its own Src");
            std::vector<float> L, R, zL, zR;
            for (int k = 0; k < 40; k++) { hc::render(u, 512, L, &R); tone.pos += 512; hc::render(z, 512, zL, &zR); }
            hc::check(peak(L) > 0.01f && std::isfinite(peak(L)), "the tone comes through (peak, control = fed silence)", peak(L), peak(zL));
            hc::check(peak(zL) < 1e-6f, "fed silence, silence comes out (the control)", peak(zL));
            AURenderCallbackStruct sc{hc::feed, &kick};
            AudioUnit s = hc::openEffect(comp, 48000, 2, {hc::feed, &tone}, &sc);
            hc::check(s != nullptr, "openEffect with a side chain on bus 1 opens");
            AudioUnit nope = hc::openEffect(comp, 48000, 9, {hc::feed, &tone});
            hc::check(nope == nullptr, "openEffect refuses a format the plugin cannot take: 9 channels (control)");
            if (u) AudioComponentInstanceDispose(u); if (z) AudioComponentInstanceDispose(z); if (s) AudioComponentInstanceDispose(s);

            printf("---- closeCheck on Frost Compressor (its lines):\n");
            int passed = 0, failed = hc::closeCheck(comp, @"timer", true, &passed);
            printf("----\n");
            hc::check(failed == 0 && passed == 5, "closeCheck: the control, the three host modes and the at-once line pass", passed, failed);
        }

        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
