// hosttest: the BUILT FrostSynthBass.component, loaded and used the way a host does. Nothing is played aloud.
//   tools/hosttest au/build/FrostSynthBass.component <folder for the photographs>
// Build:
//   clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//           -framework AppKit -framework CoreAudio -framework QuartzCore -o tools/hosttest
// The window's word checks have a failing control: a bundle built with EXTRA=-DSB_TEXT_CONTROL must fail "no word is
// printed on top of another" (README "Build and check").
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/synth.hpp"
#include "../au/sb_params.h"
namespace hc = frost::hostcheck;

namespace {
constexpr double kRate = 48000;
constexpr UInt32 kBlock = 208;   // FL's buffer on this Mac

struct Plugin {
    AudioUnit unit = nullptr;
    std::vector<float> left, right;
    void press(int key, int velocity) { MusicDeviceMIDIEvent(unit, 0x90, (UInt32)key, (UInt32)velocity, 0); }
    void letGo(int key) { MusicDeviceMIDIEvent(unit, 0x80, (UInt32)key, 0, 0); }
    // run for `seconds`; with `window` the run loop turns between blocks so an open window keeps up
    void run(double seconds, bool window = false) {
        long left_ = (long)(seconds * kRate);
        while (left_ > 0) { const UInt32 n = (UInt32)std::min<long>(kBlock, left_); hc::render(unit, n, left, &right); left_ -= n; if (window) hc::pump(0.001); }
    }
    void forget() { left.clear(); right.clear(); }
    double loudest() const { double p = 0; for (float v : left) p = std::max(p, (double)std::fabs(v)); return p; }
    SbLook look() const { SbLook l; std::memset(&l, 0, sizeof l); UInt32 n = sizeof l; AudioUnitGetProperty(unit, kSbLookProperty, kAudioUnitScope_Global, 0, &l, &n); return l; }
    float knob(int p) const { AudioUnitParameterValue v = NAN; AudioUnitGetParameter(unit, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }
    void turn(int p, float v) { AudioUnitSetParameter(unit, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, v, 0); }
    int sound() const { UInt32 place = 999, n = sizeof place; AudioUnitGetProperty(unit, kSbSoundProperty, kAudioUnitScope_Global, 0, &place, &n); return (int)place; }
    OSStatus choose(int place) { UInt32 p = (UInt32)place; return AudioUnitSetProperty(unit, kSbSoundProperty, kAudioUnitScope_Global, 0, &p, sizeof p); }
    void close() { if (unit) { AudioUnitUninitialize(unit); AudioComponentInstanceDispose(unit); unit = nullptr; } }
};

// the window's own word counters (kit/view_ink.h), asked through the view
template <class T> T ask(NSView *v, const char *selector) { return ((T (*)(id, SEL))objc_msgSend)(v, sel_registerName(selector)); }

// where the window puts things (au/SynthBassView.mm): the same numbers, so a moved panel fails here
constexpr CGFloat kCheek = 26, kWide = 1180, kTall = 562;
const CGRect kScope = {{kCheek + 242, 16}, {kWide - 2 * kCheek - 256, 232}};
NSPoint knobCentre(int group, int place) { const CGFloat wide = (kScope.size.width - 24) / 3; return NSMakePoint(kScope.origin.x + group * (wide + 12) + wide * (place + 0.5) / 4, 352); }
NSPoint lowestKey() { return NSMakePoint(kCheek + 6 + 5, 436 + 96); }   // C0, near its foot: a hard press
NSPoint card(int i) { return NSMakePoint(kCheek + 14 + 10 + 30, 16 + 42 + 50 * i + 20); }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { puts("hosttest <FrostSynthBass.component> <folder for the photographs>"); return 2; }
        [NSApplication sharedApplication];
        NSString *folder = @(argv[2]);
        auto photo = [&](NSView *v, NSString *name) { hc::shot(v, [folder stringByAppendingPathComponent:name]); };
        AudioComponent bundle = hc::registerBundle(argv[1], CFSTR("SynthBassAUFactory"), {kAudioUnitType_MusicDevice, 'FSyB', 'FrML', 0, 0}, CFSTR("Frost: Frost Synth Bass (host test)"));
        Plugin p; p.unit = bundle ? hc::openInstrument(bundle, kRate, 2, 1024) : nullptr;
        hc::check(bundle && p.unit, "the built bundle loads and opens as a stereo instrument at 48 kHz");
        if (!p.unit) return 1;

        // ---- silence, a note, its light, the filter, the let-go
        p.run(0.2);
        hc::check(p.loudest() < 1e-6, "silent before any key (peak)", p.loudest());
        p.forget(); p.press(34, 110); p.run(0.04); const SbLook early = p.look();
        float widest = 0; for (int i = 0; i < 30; i++) { p.run(0.01); widest = std::max(widest, p.look().cutoffHz); }
        hc::check(p.loudest() > 0.02 && early.key[34] > 0.05f && early.key[35] == 0, "B-flat 1 sounds and its key is lit, the next key is not (peak, the key's light)", p.loudest(), early.key[34]);
        p.run(1.4); const SbLook settled = p.look();
        hc::check(widest > 1.2f * settled.cutoffHz && std::fabs(settled.cutoffHz - settled.restHz) < 0.06f * settled.restHz,
                  "the window is told the filter swept open and then fell back to rest (Hz at its widest in the first 0.34 s, Hz 1.7 s in)", widest, settled.cutoffHz);
        hc::check(std::fabs(settled.pitchKey - 34) < 0.01f, "... and that the pitch is on the key played (the key it reports)", settled.pitchKey);
        p.letGo(34); p.run(0.6); p.forget(); p.run(0.2);
        hc::check(p.loudest() < 1e-4, "let go, 0.6 s later it is silent (peak of the next 0.2 s)", p.loudest());

        // ---- the built plugin is the offline engine, sample for sample: separate notes, a note pressed over a held one,
        // the held one coming back, and a knob moved
        {
            AudioUnitReset(p.unit, kAudioUnitScope_Global, 0); p.forget();
            fsyn::Engine twin; twin.prepare(kRate, 0); std::vector<float> tl, tr;
            auto both = [&](int blocks) { for (int b = 0; b < blocks; b++) { hc::render(p.unit, kBlock, p.left, &p.right); const size_t at = tl.size(); tl.resize(at + kBlock); tr.resize(at + kBlock); twin.process(tl.data() + at, tr.data() + at, kBlock); } };
            auto down = [&](int k, int v) { p.press(k, v); twin.noteOn(k, v); };
            auto up = [&](int k) { p.letGo(k); twin.noteOff(k); };
            down(34, 100); both(60); up(34); both(20);
            down(31, 80); both(30); down(33, 120); both(30); up(33); both(30); up(31); both(25);   // 33 over a held 31, then back to 31
            p.turn(kSbGlide, 0.2f); twin.knobs.glide = 0.2f; down(22, 100); both(30); down(46, 100); both(50); up(22); up(46); both(30);   // a two-octave slide
            p.turn(kSbGlide, 0); twin.knobs.glide = 0;
            double apart = 0; for (size_t i = 0; i < tl.size(); i++) apart = std::max(apart, (double)std::fabs(tl[i] - p.left[i]));
            hc::check(apart < 1e-6 && p.loudest() > 0.02, "notes, a note over a held one, and a slide through the plugin are the offline engine's samples (largest difference, the peak)", apart, p.loudest());
            p.run(0.5);
        }

        // ---- which sound: every one can be chosen and plays; past the end is refused; a project keeps it by id
        {
            for (int i = 0; i < fsyn::kNumSounds; i++) {
                p.choose(i); p.forget(); p.press(34, 110); p.run(0.3); p.letGo(34);
                hc::check(p.sound() == i && p.loudest() > 0.02, [[NSString stringWithFormat:@"the sound \"%s\" can be chosen and plays (peak)", fsyn::kSounds[i].id] UTF8String], p.loudest());
                p.run(0.5);
            }
            hc::check(p.choose(fsyn::kNumSounds) != noErr && p.sound() == fsyn::kNumSounds - 1, "a sound past the end of the list is refused and the choice stays (the sound's place)", p.sound());
            p.turn(kSbPeak, 1.5f);
            CFPropertyListRef state = nullptr; UInt32 n = sizeof state;
            AudioUnitGetProperty(p.unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &n);
            Plugin other; other.unit = hc::openInstrument(bundle, kRate, 2, 1024);
            const float fresh = other.knob(kSbPeak);
            AudioUnitSetProperty(other.unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state);
            NSString *named = ((__bridge NSDictionary *)state)[@"frost-synth-bass-sound"];
            hc::check([named isEqualToString:@(fsyn::kSounds[fsyn::kNumSounds - 1].id)] && other.sound() == fsyn::kNumSounds - 1 && other.knob(kSbPeak) == 1.5f && fresh == 1.0f,
                      "a saved project names its sound by id, and a second plugin opens on it with its knobs (Peak after loading, Peak of a fresh plugin)", other.knob(kSbPeak), fresh);
            other.close(); if (state) CFRelease(state);
            p.turn(kSbPeak, 1); p.choose(0); p.run(0.2);
        }

        // ---- the window
        NSView *view = hc::openWindow(p.unit);
        hc::check(view && view.bounds.size.width == kWide && view.bounds.size.height == kTall, "it has a window, drawn at 1180 x 562");
        if (!view) return 1;
        hc::pump(0.2); photo(view, @"window.png");
        {
            [view mouseDown:hc::mouseEvent(view, NSEventTypeLeftMouseDown, lowestKey())];
            p.forget(); p.run(0.12, true); hc::pump(0.1);
            photo(view, @"window-key-down.png");
            hc::check(p.loudest() > 0.02 && p.look().key[12] > 0.02f, "a press on the lowest key plays it (peak, its light)", p.loudest(), p.look().key[12]);
            [view mouseUp:hc::mouseEvent(view, NSEventTypeLeftMouseUp, lowestKey())]; p.run(0.6, true);
            hc::click(view, NSMakePoint(kCheek + 232, 425)); p.forget(); p.run(0.2, true);
            hc::check(p.loudest() < 1e-4, "control: a click between the panels plays nothing (peak)", p.loudest());
        }
        {   // every knob: a drag up raises it, a double-click puts it back; each stands where the window draws it
            const int order[3][4] = {{kSbUnder, kSbApart, kSbTune, kSbGlide}, {kSbCutoff, kSbPeak, kSbSweep, kSbFall}, {kSbDrive, kSbWeight, kSbRelease, kSbVolume}};
            int right = 0;
            for (int g = 0; g < 3; g++) for (int i = 0; i < 4; i++) {
                const int param = order[g][i]; const NSPoint c = knobCentre(g, i); const float before = p.knob(param);
                hc::clickDrag(view, c, NSMakePoint(c.x, c.y - 40), 4); const float raised = p.knob(param);
                hc::click(view, c, 0, 2);
                if (raised > before && p.knob(param) == kSbParams[param].def) right++; else printf("      knob %s: before %g, dragged %g, after the double-click %g\n", kSbParams[param].name, before, raised, p.knob(param));
            }
            hc::check(right == 12, "each of the 12 knobs goes up when dragged up and back to its start on a double-click (knobs that did)", right);
        }
        {
            int right = 0;
            for (int i = fsyn::kNumSounds - 1; i >= 0; i--) { hc::click(view, card(i)); if (p.sound() == i) right++; }
            hc::check(right == fsyn::kNumSounds && p.sound() == 0, "a click on each sound's card chooses it, last to first (cards chosen right, the sound after the last click)", right, p.sound());
        }
        {   // the left column fits: with every sound's card and the six starting points, the last one ends above the FROST plate
            // (the failing control: -DSB_FOURTH_SOUND_CONTROL on the component AND this test, a fourth sound)
            const CGFloat clear = ask<CGFloat>(view, "plateClearance");
            hc::check(clear >= 4, "the sounds' cards and the starting points end at least 4 px above the FROST plate (px clear)", clear);
        }
        {   // the starting points: a click puts every knob where the point says, and "As the record" puts them all back
            int right = 0; bool back = true;
            for (int i = kSbNumStarts - 1; i >= 0; i--) {
                p.turn(kSbTune, 40);   // a knob no starting point names: it must go back to its start too
                hc::click(view, NSMakePoint(kCheek + 14 + 10 + 40, 16 + 42 + 50 * fsyn::kNumSounds + 24 + 23 * i + 10));
                bool all = true; for (int k = 0; k < kSbNumParams; k++) all = all && p.knob(k) == sbStartValue(kSbStarts[i], k);
                if (all) right++; else printf("      starting point \"%s\" left a knob somewhere else\n", kSbStarts[i].name);
            }
            for (int k = 0; k < kSbNumParams; k++) back = back && p.knob(k) == kSbParams[k].def;
            hc::pump(0.1); photo(view, @"window-as-the-record.png");
            hc::check(right == kSbNumStarts && back, "a click on each starting point sets all 12 knobs to what it says, and \"As the record\" (clicked last) leaves every knob at its start (points set right)", right);
        }
        {   // the picture moves when a note is played: the same stretch of the window before a note, as its filter gets to OPEN, and held
            auto picture = [&] { NSBitmapImageRep *b = hc::snapshot(view, 1); const unsigned char *d = b.bitmapData; std::vector<unsigned char> px;
                                 for (int y = 80; y < 216; y++) px.insert(px.end(), d + y * b.bytesPerRow + 300 * b.samplesPerPixel, d + y * b.bytesPerRow + 1100 * b.samplesPerPixel); return px; };
            auto differ = [](const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) { long n = 0; for (size_t i = 0; i < a.size(); i++) n += a[i] != b[i]; return n; };
            p.run(0.3, true); hc::pump(0.1); const auto quiet = picture(), quietAgain = picture();
            p.press(34, 120); p.run(0.0012 * fsyn::kSounds[0].riseMs, true); hc::pump(0.08); const auto struck = picture(); photo(view, @"window-note-struck.png");   // (as the filter gets to OPEN)
            p.run(1.2, true); hc::pump(0.08); photo(view, @"window-note-held.png"); const auto held = picture(); p.letGo(34); p.run(0.5, true);
            hc::check(differ(quiet, struck) > 400 && differ(struck, held) > 400 && differ(quiet, quietAgain) == 0,
                      "the picture shows the filter thrown open by a note and fallen back while it is held (bytes that differ: silent to struck, struck to held; control: silent twice)", (double)differ(quiet, struck), (double)differ(quiet, quietAgain));
        }
        {   // the words: 13 pt or more, none cut, none on top of another, across the settings that move words about
            const CGFloat smallest = ask<CGFloat>(view, "worstFit"); const int cut = ask<int>(view, "cutWords");
            if (cut) printf("      a word that did not fit: \"%s\"\n", [ask<NSString *>(view, "cutWord") UTF8String]);
            int drawn = 0;
            for (int s = 0; s < fsyn::kNumSounds; s++) for (float cutoff : {-2.0f, -1.0f, 0.0f, 1.0f, 2.0f}) for (float sweep : {0.0f, 0.5f, 1.0f, 2.0f, 3.0f}) for (int key : {-1, 12, 34, 60, 84}) {
                p.choose(s); p.turn(kSbCutoff, cutoff); p.turn(kSbSweep, sweep);
                if (key >= 0) p.press(key, 110);
                p.run(0.03, true); hc::pump(0.04); (void)hc::snapshot(view, 1); drawn++;
                if (key >= 0) { p.letGo(key); p.run(0.25); }
            }
            for (int param = 0; param < kSbNumParams; param++) for (float at : {0.0f, 1.0f}) {   // each knob's number at both ends of its travel
                p.turn(param, kSbParams[param].min + at * (kSbParams[param].max - kSbParams[param].min)); p.run(0.02, true); hc::pump(0.04); (void)hc::snapshot(view, 1); drawn++;
                if (param == kSbCutoff && at == 1) photo(view, @"window-cutoff-top.png");
                p.turn(param, kSbParams[param].def);
            }
            for (int i = 0; i < kSbNumStarts; i++) {   // each starting point lit
                for (int k = 0; k < kSbNumParams; k++) p.turn(k, sbStartValue(kSbStarts[i], k));
                p.run(0.02, true); hc::pump(0.04); (void)hc::snapshot(view, 1); drawn++;
                if (i == 3) photo(view, @"window-squelch.png");
            }
            for (int k = 0; k < kSbNumParams; k++) p.turn(k, kSbParams[k].def);
            for (int s = 0; s < fsyn::kNumSounds; s++) if (std::string(fsyn::kSounds[s].id) == "panic") {   // a photo of PANIC!!! on its low D (36.7 Hz)
                p.choose(s); p.press(38, 110); p.run(0.4, true); hc::pump(0.08); photo(view, @"window-panic-held.png"); drawn++;
                p.letGo(38); p.run(0.25);
            }
            p.choose(0); p.run(0.3, true);
            const CGFloat smallestAfter = ask<CGFloat>(view, "worstFit"); const int cutAfter = ask<int>(view, "cutWords"), over = ask<int>(view, "overlaps");
            if (cutAfter) printf("      a word that did not fit: \"%s\"\n", [ask<NSString *>(view, "cutWord") UTF8String]);
            if (over) printf("      words printed on each other: %s\n", [ask<NSString *>(view, "overlapPair") UTF8String]);
            hc::check(std::min(smallest, smallestAfter) >= 13 && cut == 0 && cutAfter == 0, "every word is 13 pt or more and fits, at every setting drawn (smallest size a word needed, pictures drawn)", std::min(smallest, smallestAfter), drawn);
            hc::check(over == 0, "no word is printed on top of another in any of those pictures (pairs sharing ink)", over);
        }
        p.close(); hc::pump(0.3);
        int passed = 0; const int failed = hc::closeCheck(bundle, @"timer", false, &passed);
        hc::oks() += passed; hc::fails() += failed;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
