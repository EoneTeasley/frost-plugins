// hosttest: the BUILT FrostFunkBass.component, loaded and used the way a host does. Nothing is played aloud.
//   tools/hosttest au/build/FrostFunkBass.component <folder for the photographs>
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/bass.hpp"
#include "../au/fb_params.h"
namespace hc = frost::hostcheck;
using Wave = std::vector<float>;

struct Host {
    AudioUnit u; Wave l, r;
    void key(int k, int vel) { MusicDeviceMIDIEvent(u, vel ? 0x90 : 0x80, (UInt32)k, (UInt32)vel, 0); }
    void run(double s, bool tick = false) { for (long left = (long)(s * 48000); left > 0; left -= 208) { hc::render(u, (UInt32)std::min(208L, left), l, &r); if (tick) hc::pump(0.001); } }
    double peak() const { double p = 0; for (float v : l) p = std::max(p, (double)std::fabs(v)); return p; }
    void clear() { l.clear(); r.clear(); }
    FbLook look() { FbLook k{}; UInt32 n = sizeof k; AudioUnitGetProperty(u, kFbLookProperty, kAudioUnitScope_Global, 0, &k, &n); return k; }
    float knob(int p) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }
    UInt32 sound() { UInt32 at = 99, n = sizeof at; AudioUnitGetProperty(u, kFbSoundProperty, kAudioUnitScope_Global, 0, &at, &n); return at; }
    OSStatus choose(UInt32 at) { return AudioUnitSetProperty(u, kFbSoundProperty, kAudioUnitScope_Global, 0, &at, sizeof at); }
};

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { puts("hosttest <FrostFunkBass.component> <folder for the photographs>"); return 2; }
        [NSApplication sharedApplication];
        NSString *shots = @(argv[2]);
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("BassAUFactory"), {kAudioUnitType_MusicDevice, 'FFnk', 'FrML', 0, 0}, CFSTR("Frost: Frost Funk Bass (host test)"));
        Host h{c ? hc::openInstrument(c, 48000, 2, 1024) : nullptr};
        hc::check(c && h.u, "the built bundle loads and opens as a stereo instrument at 48 kHz");
        if (!h.u) return 1;
        h.run(0.2); hc::check(h.peak() < 1e-6, "silent before any key (peak)", h.peak());
        // a key sounds, lights, opens the filter, and lets go
        h.clear(); h.key(27, 120); h.run(0.05); const FbLook open = h.look(); h.run(0.25);
        hc::check(h.peak() > 0.02 && open.key[27] > 0.05f && open.key[28] == 0, "low E-flat sounds and its key is lit, its neighbour not (peak, the key's light)", h.peak(), open.key[27]);
        h.run(0.6); const FbLook shut = h.look();
        hc::check(open.cutoffHz > 2 * shut.cutoffHz && shut.cutoffHz < 1.3f * shut.shutHz, "the window is told the filter opened and then shut (Hz just after the pluck, Hz 0.9 s on)", open.cutoffHz, shut.cutoffHz);
        h.key(27, 0); h.run(0.5); h.clear(); h.run(0.2); hc::check(h.peak() < 0.02, "let go, half a second later it has died (peak of the 0.2 s after that)", h.peak());
        // the built plugin is the offline engine
        { AudioUnitReset(h.u, kAudioUnitScope_Global, 0); fbass::Engine e; e.prepare(48000, 0); Wave el, er; h.clear();
          // each key is played, let go, plucked again while still dying, and let go: so a build without the let-go glide
          // (2026-11-24) or with another engine reads as different, which note-ons alone could not tell (a review found)
          auto blocks = [&](int n) { for (int b = 0; b < n; b++) { hc::render(h.u, 208, h.l, &h.r); const size_t at = el.size(); el.resize(at + 208); er.resize(at + 208); e.process(el.data() + at, er.data() + at, 208); } };
          for (int k : {23, 27, 39, 35}) { h.key(k, 100); e.noteOn(k, 100); blocks(30); h.key(k, 0); e.noteOff(k); blocks(12); h.key(k, 100); e.noteOn(k, 100); blocks(20); }
          double off = 0; for (size_t i = 0; i < el.size(); i++) off = std::max(off, (double)std::fabs(el[i] - h.l[i]));
          hc::check(off < 1e-6 && h.peak() > 0.02, "four notes, let go and plucked again, through the plugin are the offline engine's samples (largest difference, the peak)", off, h.peak());
          for (int k : {23, 27, 39, 35}) h.key(k, 0); h.run(0.5); }
        // which sound: asked for, refused past the end, saved by id, every one plays
        { const OSStatus bad = h.choose((UInt32)fbass::kNumSounds);
          for (UInt32 i = 0; i < (UInt32)fbass::kNumSounds; i++) { h.choose(i); h.clear(); h.key(35, 110); h.run(0.3); h.key(35, 0);
              hc::check(h.sound() == i && h.peak() > 0.02, [[NSString stringWithFormat:@"%s can be chosen and plays (peak)", fbass::kSounds[i].id] UTF8String], h.peak()); h.run(0.5); }
          hc::check(bad != noErr, "a sound past the end of the list is refused (status)", bad);
          CFPropertyListRef saved = nullptr; UInt32 n = sizeof saved; AudioUnitGetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, &n);
          Host second{hc::openInstrument(c, 48000, 2, 1024)}; AudioUnitSetProperty(second.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, sizeof saved);
          hc::check([((__bridge NSDictionary *)saved)[@"frost-funk-bass-sound"] isEqual:@(fbass::kSounds[fbass::kNumSounds - 1].id)] && second.sound() == (UInt32)fbass::kNumSounds - 1,
                    "a saved project names its sound by id and a second plugin opens on it (its place; a new plugin's is 0)", second.sound(), 0);
          AudioUnitUninitialize(second.u); AudioComponentInstanceDispose(second.u); if (saved) CFRelease(saved); h.choose(0); h.run(0.2); }
        // the window
        NSView *v = hc::openWindow(h.u);
        hc::check(v && v.bounds.size.width == 1180 && v.bounds.size.height == 560, "it has a window, drawn at 1180 x 560");
        if (!v) return 1;
        hc::pump(0.2); hc::shot(v, [shots stringByAppendingPathComponent:@"window.png"]);
        { const NSPoint lowKey = NSMakePoint(18 + 6, 446 + 80);   // the first white key, near its foot: a hard pluck
          [v mouseDown:hc::mouseEvent(v, NSEventTypeLeftMouseDown, lowKey)]; h.clear(); h.run(0.06, true); hc::pump(0.1);
          hc::shot(v, [shots stringByAppendingPathComponent:@"window-plucked.png"]);
          hc::check(h.peak() > 0.02 && h.look().key[16] > 0.02f, "a click on the lowest key plays it (peak, its light)", h.peak(), h.look().key[16]);
          [v mouseUp:hc::mouseEvent(v, NSEventTypeLeftMouseUp, lowKey)]; h.run(0.5, true);
          hc::click(v, NSMakePoint(280, 440)); h.clear(); h.run(0.2, true); hc::check(h.peak() < 0.02, "control: a click between the panels plays nothing (peak)", h.peak()); }
        { const NSPoint quack = NSMakePoint(286 + 73 * 1.5, 372); const float before = h.knob(kFbQuack);
          hc::clickDrag(v, quack, NSMakePoint(quack.x, quack.y - 50), 5); const float up = h.knob(kFbQuack); hc::click(v, quack, 0, 2);
          hc::check(up > before + 0.3f && h.knob(kFbQuack) == kFbParams[kFbQuack].def, "QUACK dragged up goes up, and a double-click puts it back (after the drag, after the double-click)", up, h.knob(kFbQuack)); }
        { int right = 0; for (int i = fbass::kNumSounds - 1; i >= 0; i--) { hc::click(v, NSMakePoint(18 + 10 + 40, 18 + 40 + 42 * i + 18)); right += (int)h.sound() == i; }
          hc::check(right == fbass::kNumSounds && h.sound() == 0, "a click on each sound's card chooses it, last to first (cards chosen right, the sound after the last click)", right, h.sound()); }
        { const CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit")); const int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
          if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
          hc::check(worst >= 13 && cut == 0, "every word in the window is 13 pt or more and fits (smallest size a word needed, words that did not fit)", worst, cut); }
        // no word printed on another, at every Sweep setting on both sounds (the kit's overlap sweep; its control is the
        // same test on a build made with -DFB_TEXT_CONTROL, which must fail here: README "Build and check")
        { for (UInt32 s = 0; s < (UInt32)fbass::kNumSounds; s++) for (float sweep : {0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f, 1.3f, 1.6f, 2.0f}) {
              h.choose(s); AudioUnitSetParameter(h.u, kFbSweep, kAudioUnitScope_Global, 0, sweep, 0); h.run(0.05, true); hc::pump(0.08); (void)hc::snapshot(v, 1);
              if (s == 1 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-bare-string.png"]);
              if (s == 2 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-record-match.png"]);
              if (s == 3 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-record-clean.png"]);
              if (s == 4 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-played.png"]);
              if (s == 5 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-played-clean.png"]);
              if (s == 6 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-soft.png"]);
              if (s == 7 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-soft-clean.png"]);
              if (s == 8 && sweep == 1.0f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-soft-deep.png"]);   // (the ninth card, 2026-11-27)
              if (s == 0 && sweep == 0.7f) hc::shot(v, [shots stringByAppendingPathComponent:@"window-sweep-70.png"]); }
          h.choose(0); AudioUnitSetParameter(h.u, kFbSweep, kAudioUnitScope_Global, 0, 1, 0);
          const int over = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
          if (over) printf("      words printed on each other: %s\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlapPair")) UTF8String]);
          hc::check(over == 0, "no word is printed on top of another at 9 Sweep settings on each sound (pairs sharing ink)", over); }
        // the filter's PICTURE follows Quack over the whole knob, as the sound does (a review found it drawing an older
        // rule than the engine played: the same picture at 100, 150 and 200%). Only the picture's own part of the window
        // is compared, so the knob's hand and its number do not count. Control: the same setting twice is the same picture.
        { auto picture = [&](float quack) { AudioUnitSetParameter(h.u, kFbQuack, kAudioUnitScope_Global, 0, quack, 0); h.run(0.05, true); hc::pump(0.08);
              NSBitmapImageRep *b = hc::snapshot(v, 1); std::vector<unsigned char> px; const unsigned char *d = b.bitmapData; const NSInteger row = b.bytesPerRow, each = b.samplesPerPixel;
              for (int y = 84; y < 268; y++) px.insert(px.end(), d + y * row + 300 * each, d + y * row + 1150 * each); return px; };
          auto differ = [](const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) { long n = 0; for (size_t i = 0; i < a.size() && i < b.size(); i++) n += a[i] != b[i]; return n; };
          h.choose(0); const auto q0 = picture(0), q50 = picture(0.5f), q100 = picture(1), q150 = picture(1.5f), q200 = picture(2), again = picture(2);
          const long least = std::min({differ(q0, q50), differ(q50, q100), differ(q100, q150), differ(q150, q200)});
          hc::check(least > 300 && differ(q200, again) == 0, "the filter's picture is a different one at Quack 0, 50, 100, 150 and 200%, and the same one for the same setting (fewest differing bytes between neighbours, between the same setting twice)", (double)least, (double)differ(q200, again));
          AudioUnitSetParameter(h.u, kFbQuack, kAudioUnitScope_Global, 0, 2, 0); h.run(0.05, true); hc::pump(0.08); hc::shot(v, [shots stringByAppendingPathComponent:@"window-quack-200.png"]);
          AudioUnitSetParameter(h.u, kFbQuack, kAudioUnitScope_Global, 0, 1, 0); }
        AudioUnitUninitialize(h.u); AudioComponentInstanceDispose(h.u); hc::pump(0.3);
        int closed = 0; const int bad = hc::closeCheck(c, @"timer", false, &closed); hc::oks() += closed; hc::fails() += bad;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
