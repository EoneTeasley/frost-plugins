// hosttest: the BUILT FrostStrings.component, opened and played the way a host does it (the kit's host_check.h).
// Nothing is played aloud.
//   clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit \
//           -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest
//   tools/hosttest au/build/FrostStrings.component <folder for the window's photographs>
// Failing control: a bundle built with EXTRA=-DFS_TEXT_CONTROL must fail "no word is printed on top of another".
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/strings.hpp"
#include "../au/fs_params.h"
namespace hc = frost::hostcheck;

namespace {
constexpr double kSr = 48000;
constexpr UInt32 kBuf = 208;   // FL's buffer on this Mac
AudioUnit gU = nullptr;
std::vector<float> gL, gR;
void on(int k, int v) { MusicDeviceMIDIEvent(gU, 0x90, (UInt32)k, (UInt32)v, 0); }
void off(int k) { MusicDeviceMIDIEvent(gU, 0x80, (UInt32)k, 0, 0); }
void play(double s, bool pumpWindow = false) {
    for (long n = (long)(s * kSr); n > 0; n -= kBuf) { hc::render(gU, (UInt32)std::min<long>(kBuf, n), gL, &gR); if (pumpWindow) hc::pump(0.001); }
}
double top() { double p = 0; for (size_t i = 0; i < gL.size(); i++) p = std::max({p, (double)std::fabs(gL[i]), (double)std::fabs(gR[i])}); return p; }
void clear() { gL.clear(); gR.clear(); }
float param(int p) { AudioUnitParameterValue v = NAN; AudioUnitGetParameter(gU, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }
void setParam(int p, float v) { AudioUnitSetParameter(gU, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, v, 0); }
FsLook look(AudioUnit u = gU) { FsLook l; std::memset(&l, 0, sizeof l); UInt32 n = sizeof l; AudioUnitGetProperty(u, kFsLookProperty, kAudioUnitScope_Global, 0, &l, &n); return l; }
int soundOf(AudioUnit u = gU) { UInt32 v = 999, n = sizeof v; AudioUnitGetProperty(u, kFsSoundProperty, kAudioUnitScope_Global, 0, &v, &n); return (int)v; }
OSStatus pickSound(int i) { UInt32 v = (UInt32)i; return AudioUnitSetProperty(gU, kFsSoundProperty, kAudioUnitScope_Global, 0, &v, sizeof v); }
template <class T> T askView(NSView *v, const char *sel) { return ((T (*)(id, SEL))objc_msgSend)(v, sel_registerName(sel)); }
// where the window draws things: the window's own layout (au/StringsView.mm namespace fsv is not visible here, so the
// numbers are written again; a moved panel fails the clicks below, which is the point)
constexpr CGFloat kW = 1200, kH = 588;
NSPoint knobAt(int group, int i) {   // three stone slabs from x 600: one column of 127.5 each, then two; rows 50 apart (the last slab:
                                     //   Volume under Room on the fourth line, the third empty)
    const CGFloat slabX[3] = {600, 600 + 143.5 + 10, 600 + 2 * (143.5 + 10)}; const int cols = group == 2 ? 2 : 1;
    return NSMakePoint(slabX[group] + 8 + (i % cols) * (127.5 + 6) + 6 + 17, 188 + 61 + (group == 2 && i == 4 ? 3 : i / cols) * 50);
}
NSPoint soundAt(int i) { return NSMakePoint(16 + 10 + 40, 16 + 42 + 52 * i + 20); }
NSPoint startAt(int i) { return NSMakePoint(16 + 10 + 60, 16 + 42 + 52 * fstr::kNumSounds + 26 + 36 * i + 16); }
NSPoint lowKeyFoot() { return NSMakePoint(16 + 12 + 12, 462 + 98); }   // C2, low on the key: a hard press
NSPoint inTheWorld() { return NSMakePoint(418, 230); }                  // the stone world between the slabs: nothing to press
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { puts("hosttest <FrostStrings.component> <folder for photographs>"); return 2; }
        [NSApplication sharedApplication];
        NSString *dir = @(argv[2]);
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("StringsAUFactory"), {kAudioUnitType_MusicDevice, 'FStr', 'FrML', 0, 0}, CFSTR("Frost: Frost Strings (host test)"));
        gU = c ? hc::openInstrument(c, kSr, 2, 1024) : nullptr;
        hc::check(c && gU, "the built bundle opens as a stereo instrument at 48 kHz");
        if (!gU) return 1;
        if (argc > 4 && std::string(argv[3]) == "--fresh-state") {   // a fresh plugin's saved state, for tools/fl_project.py
            CFPropertyListRef st = nullptr; UInt32 n = sizeof st;
            AudioUnitGetProperty(gU, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &n);
            NSData *bytes = [NSPropertyListSerialization dataWithPropertyList:(__bridge id)st format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
            const bool wrote = [bytes writeToFile:@(argv[4]) atomically:YES]; if (st) CFRelease(st);
            printf("%s %s\n", wrote ? "wrote" : "could not write", argv[4]); return wrote ? 0 : 1;
        }
        hc::check(param(kFsOctave) == fstr::kOctaveOff && param(kFsVolume) == 0, "it opens with no octave desk and Volume at 0 dB (Octave, Volume)", param(kFsOctave), param(kFsVolume));

        play(0.2); hc::check(top() == 0, "silent before any key (peak)", top());
        clear(); on(62, 100); on(65, 100); on(69, 100); play(0.5);
        const FsLook l1 = look();
        hc::check(top() > 0.01 && l1.key[62] > 0.1f && l1.key[69] > 0.1f && l1.key[63] == 0 && l1.players >= 15,
                  "a three-key chord sounds; its keys are lit and a key between is not; 15 players bow (peak, players)", top(), l1.players);
        off(62); off(65); off(69); play(2.0); clear(); play(0.3);
        hc::check(top() < 1e-3, "let go, 2 s later it is under -60 dBFS (peak of the next 0.3 s)", top());

        // ---- the plugin is the offline engine, sample for sample (notes over held ones, a knob moved, the mod wheel)
        {
            AudioUnitReset(gU, kAudioUnitScope_Global, 0); clear();
            fstr::Engine twin; twin.prepare(kSr, 0); std::vector<float> tl, tr;
            auto run = [&](int bufs) {
                for (int b = 0; b < bufs; b++) {
                    hc::render(gU, kBuf, gL, &gR); const size_t at = tl.size(); tl.resize(at + kBuf); tr.resize(at + kBuf);
                    twin.process(tl.data() + at, tr.data() + at, kBuf);
                }
            };
            auto press = [&](int k, int v) { on(k, v); twin.noteOn(k, v); };
            auto lift = [&](int k) { off(k); twin.noteOff(k); };
            press(74, 112); run(40); press(77, 112); run(40); lift(74); run(30);
            setParam(kFsSpread, 2); twin.knobs.spread = 2; setParam(kFsOctave, -6); twin.knobs.octave = -6;
            press(81, 84); run(60); MusicDeviceMIDIEvent(gU, 0xB0, 1, 100, 0); twin.modWheel(100 / 127.0f); run(60);
            lift(77); lift(81); run(80);
            setParam(kFsSpread, 1); setParam(kFsOctave, fstr::kOctaveOff); MusicDeviceMIDIEvent(gU, 0xB0, 1, 0, 0);
            double most = 0; for (size_t i = 0; i < tl.size(); i++) most = std::max({most, (double)std::fabs(tl[i] - gL[i]), (double)std::fabs(tr[i] - gR[i])});
            hc::check(most < 1e-6 && top() > 0.01, "notes, a note over a held one, two knobs and the mod wheel through the plugin are the engine's own samples (largest difference, peak)", most, top());
            play(2.0);
        }
        // ---- sounds and saved projects
        {
            int good = 0;
            for (int i = 0; i < fstr::kNumSounds; i++) { pickSound(i); clear(); on(69, 100); play(0.3); off(69); play(1.5); good += soundOf() == i && top() > 0.01; }
            hc::check(good == fstr::kNumSounds, "every sound can be chosen and plays (sounds that did)", good);
            hc::check(pickSound(fstr::kNumSounds) != noErr && soundOf() == fstr::kNumSounds - 1, "a sound past the end of the list is refused and the choice stays (the choice)", soundOf());
            setParam(kFsRoom, 1.7f);
            CFPropertyListRef saved = nullptr; UInt32 n = sizeof saved;
            AudioUnitGetProperty(gU, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, &n);
            AudioUnit second = hc::openInstrument(c, kSr, 2, 1024);
            AudioUnitParameterValue fresh = 0; AudioUnitGetParameter(second, kFsRoom, kAudioUnitScope_Global, 0, &fresh);
            AudioUnitSetProperty(second, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &saved, sizeof saved);
            AudioUnitParameterValue loaded = 0; AudioUnitGetParameter(second, kFsRoom, kAudioUnitScope_Global, 0, &loaded);
            NSString *id = ((__bridge NSDictionary *)saved)[@"frost-strings-sound"];
            hc::check([id isEqualToString:@(fstr::kSounds[fstr::kNumSounds - 1].id)] && soundOf(second) == fstr::kNumSounds - 1 && loaded == 1.7f && fresh == 1.0f,
                      "a saved project names its sound by id, and a second plugin opens on it with its knobs (Room loaded, Room of a fresh one)", loaded, fresh);
            AudioUnitUninitialize(second); AudioComponentInstanceDispose(second); if (saved) CFRelease(saved);
            setParam(kFsRoom, 1); pickSound(0);
        }

        // ---- the window
        NSView *v = hc::openWindow(gU);
        hc::check(v && v.bounds.size.width == kW && v.bounds.size.height == kH, "it has a window, drawn at 1200 x 588");
        if (!v) return 1;
        auto photo = [&](NSString *name) { hc::pump(0.08); hc::shot(v, [dir stringByAppendingPathComponent:name]); };
        hc::pump(0.2); photo(@"window.png");
        {
            [v mouseDown:hc::mouseEvent(v, NSEventTypeLeftMouseDown, lowKeyFoot())]; clear(); play(0.3, true); photo(@"window-key-down.png");
            hc::check(top() > 0.01 && look().key[36] > 0.1f, "a press on the lowest key, C2, plays it (peak, its light)", top(), look().key[36]);
            [v mouseUp:hc::mouseEvent(v, NSEventTypeLeftMouseUp, lowKeyFoot())]; play(2.0, true);
            hc::click(v, inTheWorld()); clear(); play(0.3, true);
            hc::check(top() < 1e-3, "control: a click on the stone world between the slabs plays nothing (peak)", top());
            hc::check(askView<int>(v, "vistaWide") == 640, "the stone world's picture came with the bundle and is drawn (pixels across)", askView<int>(v, "vistaWide"));
            const long crackInk = askView<long>(v, "crackInkInWords");   // (control: a bundle built with -DFS_CRACK_CONTROL fails it)
            hc::check(crackInk == 0, "no crack in the stone runs through a word, square, plate, knob, reading box, the well or the keys (pixels of crack inside them)", (double)crackInk);
        }
        {   // every knob: dragged up it rises, a double-click puts it back; each stands where the window draws it
            const int order[3][5] = {{kFsSection, kFsSpread, kFsVibrato, kFsOctave, -1}, {kFsAttack, kFsRelease, kFsBow, kFsBright, -1}, {kFsBody, kFsWidth, kFsRoom, kFsTune, kFsVolume}};
            int good = 0, count = 0;
            for (int g = 0; g < 3; g++) for (int i = 0; i < 5 && order[g][i] >= 0; i++, count++) {
                const int p = order[g][i]; const NSPoint at = knobAt(g, i); const float was = param(p);
                hc::clickDrag(v, at, NSMakePoint(at.x, at.y - 40), 4); const float up = param(p);
                hc::click(v, at, 0, 2);
                if (up > was && param(p) == kFsParams[p].def) good++; else printf("      knob %s: %g, dragged %g, double-clicked %g\n", kFsParams[p].name, was, up, param(p));
            }
            hc::check(good == kFsNumParams && count == kFsNumParams, "each of the 13 knobs rises when dragged up and goes back to its start on a double-click (knobs that did)", good);
        }
        {
            int good = 0;
            for (int i = fstr::kNumSounds - 1; i >= 0; i--) { hc::click(v, soundAt(i)); good += soundOf() == i; }
            hc::check(good == fstr::kNumSounds, "a click on each sound's card chooses it (cards that did)", good);
            good = 0;
            for (int i = kFsNumStarts - 1; i >= 0; i--) {
                setParam(kFsTune, 33);   // a knob no starting point names goes back to its start too
                hc::click(v, startAt(i)); bool all = true;
                for (int p = 0; p < kFsNumParams; p++) all = all && param(p) == fsStartValue(kFsStarts[i], p);
                if (all) good++; else printf("      starting point \"%s\" left a knob elsewhere\n", kFsStarts[i].name);
                if (i == 4) photo(@"window-string-machine.png");
            }
            photo(@"window-as-the-record.png");
            hc::check(good == kFsNumStarts, "a click on each starting point sets all 13 knobs to what it says, and \"As the record\" (clicked last) puts every knob at its start (points right)", good);
        }
        {   // the section picture: silent twice the same; bowing it changes; the octave desk's squares appear with the Octave knob
            auto stage = [&] { NSBitmapImageRep *b = hc::snapshot(v, 1); std::vector<unsigned char> px; const unsigned char *d = b.bitmapData;
                               for (int y = 52; y < 164; y++) px.insert(px.end(), d + y * b.bytesPerRow + 612 * b.samplesPerPixel, d + y * b.bytesPerRow + 1172 * b.samplesPerPixel);   // the section's well
                               return px; };
            auto differ = [](const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) { long n = 0; for (size_t i = 0; i < a.size(); i++) n += a[i] != b[i]; return (double)n; };
            play(0.3, true); hc::pump(0.1); const auto still = stage(), stillAgain = stage();
            on(69, 110); play(0.4, true); hc::pump(0.1); const auto bowing = stage(); photo(@"window-bowing.png");
            const int seatsHeld = askView<int>(v, "bowingSeats");
            setParam(kFsOctave, -6); play(0.1, true); hc::pump(0.1); const auto octave = stage(); photo(@"window-octave-desk-turned-up-while-held.png");
            const int seatsTurnedUp = askView<int>(v, "bowingSeats");   // a desk is seated at the key-down: the held key has none up there
            off(69); play(2.0, true); on(69, 110); play(0.4, true); hc::pump(0.1); photo(@"window-octave-desk.png");   // (a key bowed again
                                                                                                                       // while it still rings keeps its seating)
            const int seatsOctave = askView<int>(v, "bowingSeats"); const FsLook lo = look();
            {   // the sound's own section with the octave desk, widest: the fewest seats, so the longest bows
                setParam(kFsWidth, kFsParams[kFsWidth].max); play(0.05, true); hc::pump(0.1); (void)stage();
                const NSRect ink = askView<NSRect>(v, "seatInk"), well = NSMakeRect(600 + 10, 16 + 34, 584 - 20, 116);
                hc::check(askView<int>(v, "bowingSeats") == 9 && NSContainsRect(well, ink), "with the octave desk, widest, the 9 seats and their long bows are drawn inside the section's well (left edge of their ink, the well's at 610; right edge, the well's at 1174)",
                          ink.origin.x, NSMaxX(ink));
                if (!NSContainsRect(well, ink)) printf("      seats' ink x %.1f..%.1f y %.1f..%.1f\n", ink.origin.x, NSMaxX(ink), ink.origin.y, NSMaxY(ink));
                setParam(kFsWidth, kFsParams[kFsWidth].def);
            }
            off(69); setParam(kFsOctave, fstr::kOctaveOff); play(2.0, true); hc::pump(0.1); (void)stage();
            const int seatsSilent = askView<int>(v, "bowingSeats");
            hc::check(differ(still, stillAgain) == 0 && differ(still, bowing) > 500 && differ(bowing, octave) > 500,
                      "the section picture changes when the players bow and again when the octave desk comes in (bytes that differ; control: silent twice)", differ(still, bowing), differ(still, stillAgain));
            printf("      bowing seats drawn: held A4 %d, Octave turned up while it is held %d, a new A4 with Octave up %d (the engine: %.0f + %.0f), silent %d\n",
                   seatsHeld, seatsTurnedUp, seatsOctave, lo.desk[0], lo.desk[1], seatsSilent);
            hc::check(seatsHeld == 5 && seatsTurnedUp == 5 && seatsOctave == (int)(lo.desk[0] + lo.desk[1]) && seatsOctave == 9 && seatsSilent == 0,
                      "the picture fills only the seats the engine has playing: 5, still 5 when Octave is turned up during the note, 9 on a new note, 0 silent (seats; control: silent)", seatsOctave, seatsSilent);
        }
        {   // the words: 13 pt or more, none cut, none on another, at the settings that move words about
            int drawn = 0;
            auto draw = [&] { play(0.02, true); hc::pump(0.03); (void)hc::snapshot(v, 1); drawn++; };
            for (int p = 0; p < kFsNumParams; p++) for (float q : {0.0f, 0.5f, 1.0f}) {
                setParam(p, kFsParams[p].min + q * (kFsParams[p].max - kFsParams[p].min)); draw();
                if (p == kFsTune && q == 1) photo(@"window-tune-up-100.png");   // the reading that takes two lines
                if (p == kFsSection && q == 1) {   // full desks, the widest room, the octave desk in: every seat and bow inside the well
                    setParam(kFsWidth, kFsParams[kFsWidth].max); setParam(kFsOctave, 0); on(60, 120); play(0.3, true); draw();
                    photo(@"window-full-desks-bowing.png"); const NSRect ink = askView<NSRect>(v, "seatInk"); const int seats = askView<int>(v, "bowingSeats");
                    const NSRect well = NSMakeRect(600 + 10, 16 + 34, 584 - 20, 116);
                    hc::check(seats > 15 && NSContainsRect(well, ink), "at full desks, widest and with the octave desk, every seat and bow is drawn inside the section's well (seats bowing; left edge of their ink, the well's at 610)",
                              seats, ink.origin.x);
                    if (!NSContainsRect(well, ink)) printf("      seats' ink x %.1f..%.1f y %.1f..%.1f\n", ink.origin.x, NSMaxX(ink), ink.origin.y, NSMaxY(ink));
                    off(60); play(1.5, true); setParam(kFsWidth, kFsParams[kFsWidth].def); setParam(kFsOctave, kFsParams[kFsOctave].def);
                }
                setParam(p, kFsParams[p].def);
            }
            for (int i = 0; i < kFsNumStarts; i++) { for (int p = 0; p < kFsNumParams; p++) setParam(p, fsStartValue(kFsStarts[i], p)); draw(); }
            for (int p = 0; p < kFsNumParams; p++) setParam(p, kFsParams[p].def);
            for (int k : {36, 60, 108}) { on(k, 127); play(0.2, true); draw(); off(k); play(0.5, true); }
            const CGFloat smallest = askView<CGFloat>(v, "worstFit"); const int cut = askView<int>(v, "cutWords"), over = askView<int>(v, "overlaps");
            if (cut) printf("      a word that did not fit: \"%s\"\n", [askView<NSString *>(v, "cutWord") UTF8String]);
            if (over) printf("      words on each other: %s\n", [askView<NSString *>(v, "overlapPair") UTF8String]);
            hc::check(smallest >= 13 && cut == 0, "every word is 13 pt or more and fits, at every setting drawn (the smallest size a word had to shrink to, 999 when none had to; pictures)", smallest, drawn);
            hc::check(over == 0, "no word is printed on top of another in any of them (pairs sharing ink)", over);
        }
        AudioUnitUninitialize(gU); AudioComponentInstanceDispose(gU); gU = nullptr; hc::pump(0.3);
        int passed = 0; const int failed = hc::closeCheck(c, @"timer", false, &passed);
        hc::oks() += passed; hc::fails() += failed;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
