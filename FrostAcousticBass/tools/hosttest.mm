// hosttest: the BUILT FrostAcousticBass.component, loaded and used the way a host does. Nothing is played aloud.
//   tools/hosttest au/build/FrostAcousticBass.component <folder for the photographs>
// Build: clang++ -std=c++17 -O2 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/hosttest
// Control: a bundle built with EXTRA=-DAB_TEXT_CONTROL (au/build.sh) must FAIL "no word is printed on another".
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/abass.hpp"
#include "../au/ab_params.h"
namespace hc = frost::hostcheck;
using Wave = std::vector<float>;

// the window's geometry, as au/AcousticBassView.mm lays it out (namespace abv there): where to click
namespace at {
constexpr double kNutX = 1066, kJoinX = 700, kHeadX = 1150, kBridgeX = 430, kMidY = 228, kGap = 22; constexpr int kFrets = 15;
constexpr int kOpen[4] = {43, 38, 33, 28};
inline double fretX(double n) { const double full = (kNutX - kJoinX) / (1 - std::pow(2.0, -kFrets / 12.0)); return kNutX - full * (1 - std::pow(2.0, -n / 12.0)); }
inline double markX(int f) { return f == 0 ? kNutX + 13 : (fretX(f) + fretX(f - 1)) / 2; }
inline double stringY(int s, double x) { const double t = std::min(1.0, std::max(0.0, (kNutX - x) / (kNutX - kBridgeX))); return kMidY + (s - 1.5) * kGap * (1 + 0.35 * t); }
inline NSPoint spot(int s, int f) { return NSMakePoint(markX(f), stringY(s, markX(f))); }
inline NSPoint card(int i) { return NSMakePoint(28 + 115, 18 + 56 + i * 66 + 28); }
inline NSPoint knob(int i) { return i < 10 ? NSMakePoint(286 + (876.0 / 10) * (i + 0.5), 494) : NSMakePoint(18 + (250.0 / 3) * (i - 10 + 0.5), 372); }   // ten under the bass, the hand's three in the shelf
}

struct Host {
    AudioUnit u; Wave l, r;
    void key(int k, int vel) { MusicDeviceMIDIEvent(u, vel ? 0x90 : 0x80, (UInt32)k, (UInt32)vel, 0); }
    void run(double s, bool tick = false) { for (long left = (long)(s * 48000); left > 0; left -= 208) { hc::render(u, (UInt32)std::min(208L, left), l, &r); if (tick) hc::pump(0.001); } }
    double peak() const { double p = 0; for (float v : l) p = std::max(p, (double)std::fabs(v)); return p; }
    void clear() { l.clear(); r.clear(); }
    AbLook look() { AbLook k{}; UInt32 n = sizeof k; AudioUnitGetProperty(u, kAbLookProperty, kAudioUnitScope_Global, 0, &k, &n); return k; }
    float knob(int p) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }
    void set(int p, float v) { AudioUnitSetParameter(u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, v, 0); }
    UInt32 sound() { UInt32 i = 99, n = sizeof i; AudioUnitGetProperty(u, kAbSoundProperty, kAudioUnitScope_Global, 0, &i, &n); return i; }
    OSStatus choose(UInt32 i) { return AudioUnitSetProperty(u, kAbSoundProperty, kAudioUnitScope_Global, 0, &i, sizeof i); }
};

int main(int argc, char **argv) {
    @autoreleasepool {
        setvbuf(stdout, nullptr, _IONBF, 0);
        if (argc < 3) { puts("hosttest <FrostAcousticBass.component> <folder for the photographs>"); return 2; }
        [NSApplication sharedApplication];
        NSString *shots = @(argv[2]);
        auto shot = [&](NSView *v, NSString *name) { hc::shot(v, [shots stringByAppendingPathComponent:name]); };
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("AcousticBassAUFactory"), {kAudioUnitType_MusicDevice, 'FABs', 'FrML', 0, 0}, CFSTR("Frost: Frost Acoustic Bass (host test)"));
        Host h{c ? hc::openInstrument(c, 48000, 2, 1024) : nullptr};
        hc::check(c && h.u, "the built bundle loads and opens as a stereo instrument at 48 kHz");
        if (!h.u) return 1;
        h.run(0.2); hc::check(h.peak() < 1e-6, "silent before any key (peak)", h.peak());
        // a key sounds, lights, and dies after a let-go
        h.clear(); h.key(33, 110); h.run(0.08); const AbLook lit = h.look(); h.run(0.3);
        hc::check(h.peak() > 0.02 && lit.key[33] > 0.05f && lit.key[34] == 0, "A1 sounds and its key is lit, its neighbour not (peak, the key's light)", h.peak(), lit.key[33]);
        h.key(33, 0); h.run(0.8); h.clear(); h.run(0.2); hc::check(h.peak() < 0.003, "let go, 0.8 s later it has died (peak of the 0.2 s after that)", h.peak());
        // both channels carry the same bass
        { double d = 0; for (size_t i = 0; i < h.l.size(); i++) d = std::max(d, (double)std::fabs(h.l[i] - h.r[i])); hc::check(d == 0, "left and right are the same (largest difference)", d); }
        // the built plugin is the offline engine: notes, let-goes, a pluck again while dying, a chord (the lateness included:
        // both draw it from the same sample clock)
        { AudioUnitReset(h.u, kAudioUnitScope_Global, 0); abass::Engine e; e.prepare(48000, 0); Wave el, er; h.clear();
          auto blocks = [&](int n) { for (int b = 0; b < n; b++) { hc::render(h.u, 208, h.l, &h.r); const size_t a = el.size(); el.resize(a + 208); er.resize(a + 208); e.process(el.data() + a, er.data() + a, 208); } };
          auto both = [&](int k, int v) { h.key(k, v); v ? e.noteOn(k, v) : e.noteOff(k); };
          for (int k : {28, 33, 40, 47}) { both(k, 100); blocks(30); both(k, 0); blocks(12); both(k, 120); blocks(20); both(k, 0); }
          both(28, 100); both(40, 90); blocks(40); both(28, 0); both(40, 0); blocks(30);
          // the pitch wheel: up a whole step's worth and back while a note rings (FL sends a slide this way too)
          both(33, 100); blocks(10); MusicDeviceMIDIEvent(h.u, 0xE0, 0, 0x60, 0); e.bend((0x60 * 128 - 8192) / 8192.0f); blocks(20);
          MusicDeviceMIDIEvent(h.u, 0xE0, 0, 0x40, 0); e.bend(0); blocks(10); both(33, 0); blocks(20);
          double off = 0; for (size_t i = 0; i < el.size(); i++) off = std::max(off, (double)std::fabs(el[i] - h.l[i]));
          hc::check(off < 1e-6 && h.peak() > 0.02, "notes, let-goes, plucks again, a chord and a pitch-wheel bend through the plugin are the offline engine's samples (largest difference, the peak)", off, h.peak());
          h.run(0.6); }
        // which sound: every one plays, past the end refused, saved by id
        { const OSStatus bad = h.choose((UInt32)abass::kNumSounds);
          for (UInt32 i = 0; i < (UInt32)abass::kNumSounds; i++) { h.choose(i); h.clear(); h.key(35, 110); h.run(0.3); h.key(35, 0);
              hc::check(h.sound() == i && h.peak() > 0.02, [[NSString stringWithFormat:@"%s can be chosen and plays (peak)", abass::kSounds[i].id] UTF8String], h.peak()); h.run(0.8); }
          hc::check(bad != noErr, "a sound past the end of the list is refused (status)", bad);
          CFPropertyListRef saved = nullptr; UInt32 n = sizeof saved; AudioUnitGetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, &n);
          Host second{hc::openInstrument(c, 48000, 2, 1024)}; AudioUnitSetProperty(second.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, sizeof saved);
          hc::check([((__bridge NSDictionary *)saved)[@"frost-acoustic-bass-sound"] isEqual:@(abass::kSounds[abass::kNumSounds - 1].id)] && second.sound() == (UInt32)abass::kNumSounds - 1,
                    "a saved project names its sound by id and a second plugin opens on it (its place; a new plugin's is 0)", second.sound(), 0);
          AudioUnitUninitialize(second.u); AudioComponentInstanceDispose(second.u); if (saved) CFRelease(saved); h.choose(0); h.run(0.2); }
        // the knobs are saved too (by index, append-only)
        { h.set(kAbRing, 2.2f); CFPropertyListRef saved = nullptr; UInt32 n = sizeof saved; AudioUnitGetProperty(h.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, &n);
          Host second{hc::openInstrument(c, 48000, 2, 1024)}; AudioUnitSetProperty(second.u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, sizeof saved);
          hc::check(std::fabs(second.knob(kAbRing) - 2.2f) < 1e-4, "a saved project keeps its knobs (Ring in the second plugin)", second.knob(kAbRing));
          AudioUnitUninitialize(second.u); AudioComponentInstanceDispose(second.u); if (saved) CFRelease(saved); h.set(kAbRing, 1); }
        // the window
        NSView *v = hc::openWindow(h.u);
        hc::check(v && v.bounds.size.width == 1180 && v.bounds.size.height == 600, "it has a window, drawn at 1180 x 600");
        if (!v) return 1;
        hc::pump(0.2); shot(v, @"window.png");
        { // the open low E on the head: a click plays it, and its string and marker light
          [v mouseDown:hc::mouseEvent(v, NSEventTypeLeftMouseDown, at::spot(3, 0))]; h.clear(); h.run(0.06, true); hc::pump(0.1);
          hc::check(h.peak() > 0.02 && h.look().key[28] > 0.02f, "a click on the open low E string plays E1 (peak, its light)", h.peak(), h.look().key[28]);
          [v mouseUp:hc::mouseEvent(v, NSEventTypeLeftMouseUp, at::spot(3, 0))]; h.run(0.9, true);
          // the A string at the 5th fret is D2 (38); the G string at the 12th is G3 (55)
          int right = 0;
          for (auto [s, f] : {std::pair{2, 5}, std::pair{0, 12}, std::pair{1, 3}}) {
              const int want = at::kOpen[s] + f;
              [v mouseDown:hc::mouseEvent(v, NSEventTypeLeftMouseDown, at::spot(s, f))]; h.run(0.06, true); hc::pump(0.1);
              const AbLook k = h.look(); int loudest = -1; float most = 0; for (int x = 0; x < 128; x++) if (k.key[x] > most) { most = k.key[x]; loudest = x; }
              right += loudest == want;
              if (s == 0) shot(v, @"window-playing-g3.png");
              [v mouseUp:hc::mouseEvent(v, NSEventTypeLeftMouseUp, at::spot(s, f))]; h.run(0.9, true);
          }
          hc::check(right == 3, "a click at a fret plays that fret's note: A string 5th = D2, G string 12th = G3, D string 3rd = F2 (notes right of 3)", right);
          hc::click(v, NSMakePoint(470, 110)); h.clear(); h.run(0.2, true); hc::check(h.peak() < 0.003, "control: a click on the body's top plays nothing (peak)", h.peak()); }
        { // a chord held through the plugin: E1 with C3 E3 G3 spreads over all four strings (G3 past the drawn neck, an arrowhead)
          for (int k : {28, 48, 52, 55}) h.key(k, 100); h.run(0.08, true); hc::pump(0.1); shot(v, @"window-chord.png");
          for (int k : {28, 48, 52, 55}) h.key(k, 0); h.run(0.9, true); }
        { const NSPoint b = at::knob(kAbBuzz); const float before = h.knob(kAbBuzz);
          hc::clickDrag(v, b, NSMakePoint(b.x, b.y - 50), 5); const float up = h.knob(kAbBuzz); hc::click(v, b, 0, 2);
          hc::check(up > before + 0.3f && h.knob(kAbBuzz) == kAbParams[kAbBuzz].def, "BUZZ dragged up goes up, and a double-click puts it back (after the drag, after the double-click)", up, h.knob(kAbBuzz)); }
        { const NSPoint b = at::knob(kAbLate); hc::clickDrag(v, b, NSMakePoint(b.x, b.y - 40), 5); const float up = h.knob(kAbLate); hc::click(v, b, 0, 2);
          hc::check(up > 5 && h.knob(kAbLate) == 0, "LATE (in the shelf) dragged up goes up, and a double-click puts it back to off (ms after the drag, after the double-click)", up, h.knob(kAbLate)); }
        { int right = 0; for (int i = abass::kNumSounds - 1; i >= 0; i--) { hc::click(v, at::card(i)); hc::pump(0.05); right += (int)h.sound() == i; if (i == 2) shot(v, @"window-pick.png"); }
          hc::check(right == abass::kNumSounds && h.sound() == 0, "a click on each sound's card chooses it, last to first (cards chosen right, the sound after the last click)", right, h.sound()); }
        // no word printed on another and every word fits: each sound, the knobs at their ends and middles, notes sounding
        { const float ends[3] = {0, 0.5f, 1};
          for (UInt32 s = 0; s < (UInt32)abass::kNumSounds; s++) for (float t : ends) {
              h.choose(s); for (int p = 0; p < kAbNumParams; p++) h.set(p, kAbParams[p].min + (kAbParams[p].max - kAbParams[p].min) * t);
              h.key(23, 100); h.key(45, 100); h.key(67, 100); h.run(0.05, true); hc::pump(0.08); (void)hc::snapshot(v, 1);
              if (s == 0 && t == 1) shot(v, @"window-knobs-full.png");
              h.key(23, 0); h.key(45, 0); h.key(67, 0); h.run(0.3, true); }
          h.choose(0); for (int p = 0; p < kAbNumParams; p++) h.set(p, kAbParams[p].def); h.run(1.0, true); hc::pump(0.08); (void)hc::snapshot(v, 1);
          const CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit")); const int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
          if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
          hc::check(worst >= 13 && cut == 0, "every word in the window is 13 pt or more and fits (smallest size a word needed, words that did not fit)", worst, cut);
          const int over = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
          if (over) printf("      words printed on each other: %s\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlapPair")) UTF8String]);
          hc::check(over == 0, "no word is printed on another, each sound with the knobs at both ends and the middle and notes sounding (pairs sharing ink)", over); }
        hc::pump(0.1); shot(v, @"window-at-rest.png");
        AudioUnitUninitialize(h.u); AudioComponentInstanceDispose(h.u); hc::pump(0.3);
        int closed = 0; const int bad = hc::closeCheck(c, @"timer", true, &closed); hc::oks() += closed; hc::fails() += bad;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
