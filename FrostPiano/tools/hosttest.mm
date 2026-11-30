// hosttest: loads the BUILT FrostPiano.component the way a host does, plays it from MIDI, opens its window, clicks its
// keys, knobs and shelf, and photographs it. Nothing is played aloud: every sample stays in this process.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest
// Run:   tools/hosttest au/build/FrostPiano.component <folder for the photographs>
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/piano.hpp"
#include "../au/pn_params.h"
#include <string>

namespace hc = frost::hostcheck;
using Buf = std::vector<float>;

static void midi(AudioUnit u, int status, int a, int b) { MusicDeviceMIDIEvent(u, (UInt32)status, (UInt32)a, (UInt32)b, 0); }
static double peakOf(const Buf &x, size_t from = 0) { double p = 0; for (size_t i = from; i < x.size(); i++) p = std::max(p, (double)std::fabs(x[i])); return p; }
static void play(AudioUnit u, double seconds, Buf &L, Buf &R, bool tick = false) {
    for (long left = std::lround(seconds * 48000); left > 0; left -= 208) { hc::render(u, (UInt32)std::min(208L, left), L, &R); if (tick) hc::pump(0.001); }
}
static PnLevels levels(AudioUnit u) { PnLevels l{}; UInt32 sz = sizeof l; AudioUnitGetProperty(u, kPnLevelsProperty, kAudioUnitScope_Global, 0, &l, &sz); return l; }
static float param(AudioUnit u, int p) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("hosttest <FrostPiano.component> <folder for the photographs>\n"); return 2; }
        [NSApplication sharedApplication];
        std::string shots = argv[2];
        AudioComponentDescription d = {kAudioUnitType_MusicDevice, 'FPno', 'FrML', 0, 0};
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("PianoAUFactory"), d, CFSTR("Frost: Frost Piano (host test)"));
        hc::check(c != nullptr, "the built bundle loads and gives its factory");
        if (!c) return 1;
        AudioUnit u = hc::openInstrument(c, 48000, 2, 1024);
        hc::check(u != nullptr, "it opens as a stereo instrument at 48 kHz");
        if (!u) return 1;

        // ---- silent until played; a key sounds, lights, and lets go (Release at its shortest: the default piano's own
        // dampers barely work, by design)
        AudioUnitSetParameter(u, kPnRelease, kAudioUnitScope_Global, 0, kPnParams[kPnRelease].min, 0);
        Buf L, R; play(u, 0.2, L, R);
        hc::check(peakOf(L) < 1e-6, "silent before any key (peak)", peakOf(L));
        midi(u, 0x90, 60, 100); L.clear(); R.clear(); play(u, 0.3, L, R);
        PnLevels lit = levels(u);
        hc::check(peakOf(L) > 0.01, "middle C sounds (peak)", peakOf(L));
        hc::check(lit.key[60] > 0.05f && lit.key[61] == 0, "its key is lit and its neighbour is not (key 60, control key 61)", lit.key[60], lit.key[61]);
        midi(u, 0x80, 60, 0); L.clear(); R.clear(); play(u, 2.5, L, R);
        hc::check(peakOf(L, L.size() - 4800) < 1e-3, "let go, 2.5 s later it is quiet (peak of the last 0.1 s)", peakOf(L, L.size() - 4800));

        // ---- the built plugin is the offline engine, sample for sample
        {
            AudioUnitReset(u, kAudioUnitScope_Global, 0);
            piano::Engine e; e.prepare(48000, piano::kDefaultPiano);
            Buf al, ar, el, er; int keys[] = {36, 55, 60, 63, 67, 84};
            for (int k : keys) {
                midi(u, 0x90, k, 90); e.noteOn(k, 90);
                for (int b = 0; b < 40; b++) { hc::render(u, 208, al, &ar); size_t at = el.size(); el.resize(at + 208); er.resize(at + 208); e.process(el.data() + at, er.data() + at, 208); }
            }
            double worst = 0; for (size_t i = 0; i < al.size(); i++) worst = std::max({worst, (double)std::fabs(al[i] - el[i]), (double)std::fabs(ar[i] - er[i])});
            // (not bit for bit: the soundboard and the room are FFT convolvers, and two copies of one round differently in their
            // last bits, measured 5e-5 at most between two offline engines. A wrong piano or knob reads 0.3: that is the control.)
            hc::check(worst < 2e-4 && peakOf(el) > 0.01, "six notes through the plugin are the offline engine's samples to 2e-4 (largest difference, the engine's peak)", worst, peakOf(el));
            for (int k : keys) midi(u, 0x80, k, 0);
        }
        // ---- the pedal
        {
            AudioUnitReset(u, kAudioUnitScope_Global, 0);
            auto after = [&](bool pedal) { Buf a, b; midi(u, 0xB0, 64, pedal ? 127 : 0); midi(u, 0x90, 57, 100); play(u, 0.3, a, b); midi(u, 0x80, 57, 0); a.clear(); b.clear(); play(u, 0.7, a, b);
                double p = peakOf(a, a.size() - 4800); midi(u, 0xB0, 64, 0); Buf x, y; play(u, 1.5, x, y); return p; };
            double held = after(true), let = after(false);
            hc::check(held > 3 * let && held > 1e-3, "with the pedal down (CC 64) a let-go key rings on (its level 0.7 s later, and with the pedal up; the default piano squeezes, so the let-go tail is turned up too)", held, let);
        }
        AudioUnitSetParameter(u, kPnRelease, kAudioUnitScope_Global, 0, kPnParams[kPnRelease].def, 0);
        // ---- which piano: asked for by the window, saved in the project by id
        {
            UInt32 one = (UInt32)piano::kNumPianos, zero = 0, got = 99, sz = sizeof got;
            AudioUnitGetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &got, &sz);
            hc::check(got == (UInt32)piano::kDefaultPiano, "a new plugin opens on the default piano (its place in the list)", got);
            OSStatus bad = AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &one, sizeof one);
            OSStatus good = AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &zero, sizeof zero);
            AudioUnitGetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &got, &sz);
            hc::check(good == noErr && got == 0 && bad != noErr, "the first piano can be chosen, and one past the end of the list is refused (status, control status)", good, bad);
            // every piano in the list plays through the plugin: switched while it runs, its recordings read by the helper
            for (int i = 0; i < piano::kNumPianos; i++) {
                UInt32 index = (UInt32)i; AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &index, sizeof index);
                Buf a, b; for (int tries = 0; tries < 60; tries++) { play(u, 0.05, a, b); if (levels(u).state < 0.5f) break; hc::pump(0.05); }
                midi(u, 0x90, 60, 100); a.clear(); b.clear(); play(u, 0.3, a, b); midi(u, 0x80, 60, 0);
                char what[160]; snprintf(what, sizeof what, "%s plays through the plugin (peak, its state: 0 is ready)", piano::kPianos[i].id);
                hc::check(peakOf(a) > 0.01 && levels(u).state < 0.5f, what, peakOf(a), levels(u).state);
                a.clear(); b.clear(); play(u, 1.5, a, b);
            }
            CFPropertyListRef state = nullptr; sz = sizeof state;
            AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &sz);
            NSDictionary *dict = (__bridge NSDictionary *)state;
            hc::check([dict[@"frost-piano"] isEqual:@(piano::kPianos[piano::kNumPianos - 1].id)], "a saved project names its piano by id");
            { AudioUnit third = hc::openInstrument(c, 48000, 2, 1024); UInt32 its = 99, s3 = sizeof its;
              AudioUnitSetProperty(third, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state);
              AudioUnitGetProperty(third, kPnPianoProperty, kAudioUnitScope_Global, 0, &its, &s3);
              hc::check(its == (UInt32)(piano::kNumPianos - 1), "a second plugin opening that state is on the same piano (its place, the default's)", its, piano::kDefaultPiano);
              AudioUnitUninitialize(third); AudioComponentInstanceDispose(third); }
            { UInt32 back = (UInt32)piano::kDefaultPiano; AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &back, sizeof back); Buf a, b; play(u, 0.3, a, b); }
            AudioUnit second = hc::openInstrument(c, 48000, 2, 1024);
            AudioUnitSetParameter(u, kPnTone, kAudioUnitScope_Global, 0, 0.5f, 0);
            CFPropertyListRef state2 = nullptr; sz = sizeof state2; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state2, &sz);
            OSStatus r = AudioUnitSetProperty(second, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state2, sizeof state2);
            hc::check(r == noErr && std::fabs(param(second, kPnTone) - 0.5f) < 1e-6, "a second plugin opens that saved state: its Tone knob came with it (Tone, control: the default 0)", param(second, kPnTone), kPnParams[kPnTone].def);
            AudioUnitSetParameter(u, kPnTone, kAudioUnitScope_Global, 0, 0, 0);
            AudioUnitUninitialize(second); AudioComponentInstanceDispose(second);
            if (state) CFRelease(state); if (state2) CFRelease(state2);
        }
        // ---- mono out
        {
            AudioUnit m = hc::openInstrument(c, 48000, 1, 1024);
            Buf a; if (m) { midi(m, 0x90, 64, 100); for (int b = 0; b < 40; b++) hc::render(m, 208, a); }
            hc::check(m && peakOf(a) > 0.01, "it opens and sounds with one output channel (peak)", peakOf(a));
            if (m) { AudioUnitUninitialize(m); AudioComponentInstanceDispose(m); }
        }

        // ---- the window
        // (the plugin's helper reads a piano's recordings in real time and these renders take none: wait for it, or the
        // first photograph shows "READING ITS RECORDINGS" in place of the piano's name, as it did until 2026-11-25)
        { Buf a, b; for (int tries = 0; tries < 60; tries++) { play(u, 0.05, a, b); if (levels(u).state < 0.5f) break; hc::pump(0.05); } }
        AudioUnitReset(u, kAudioUnitScope_Global, 0);
        NSView *v = hc::openWindow(u);
        hc::check(v != nil, "it has a window");
        if (!v) return 1;
        hc::check(v.bounds.size.width == 1100 && v.bounds.size.height == 660, "the window is drawn at 1100 x 660 (width, height)", v.bounds.size.width, v.bounds.size.height);
        hc::pump(0.2);
        hc::shot(v, [NSString stringWithFormat:@"%s/window.png", shots.c_str()]);
        // a click on middle C's key plays middle C. Keys: 20 wide from x 30, 23 whites below C4, y 456..626.
        {
            NSPoint onC4 = NSMakePoint(30 + 23 * 20 + 10, 456 + 150);
            [v mouseDown:hc::mouseEvent(v, NSEventTypeLeftMouseDown, onC4)];
            Buf a, b; play(u, 0.25, a, b, true);
            PnLevels l = levels(u);
            hc::check(peakOf(a) > 0.01 && l.key[60] > 0.05f, "a click on the middle C key plays it (peak, the key's light)", peakOf(a), l.key[60]);
            hc::pump(0.15);
            hc::shot(v, [NSString stringWithFormat:@"%s/window-key-lit.png", shots.c_str()]);
            [v mouseUp:hc::mouseEvent(v, NSEventTypeLeftMouseUp, onC4)];
            a.clear(); b.clear(); play(u, 6.0, a, b, true);
            NSPoint wall = NSMakePoint(311, 440);   // the control: a click between the shelf, the piano and the keys plays nothing
            hc::click(v, wall); a.clear(); b.clear(); play(u, 0.25, a, b, true);
            hc::check(peakOf(a) < 1e-3, "control: a click on the wall plays nothing (peak)", peakOf(a));
        }
        // a knob dragged up turns up, reaches the plugin, and a double-click puts it back. TONE is the second knob.
        {
            NSPoint tone = NSMakePoint(318 + 12 + 74 * 1 + 37, 356);
            float before = param(u, kPnTone);
            hc::clickDrag(v, tone, NSMakePoint(tone.x, tone.y - 60), 6);
            float up = param(u, kPnTone);
            hc::click(v, tone, 0, 2);
            float back = param(u, kPnTone);
            hc::check(up > before + 0.3f && std::fabs(back - kPnParams[kPnTone].def) < 1e-6, "TONE dragged up 60 points goes up, and a double-click puts it back (after the drag, after the double-click)", up, back);
        }
        // the shelf: a click on a card chooses that piano (cards are 116 apart from y 76); then back to the default
        {
            UInt32 got = 99, sz = sizeof got;
            hc::click(v, NSMakePoint(18 + 10 + 60, 18 + 58 + 2 * 116 + 40));
            AudioUnitGetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &got, &sz);
            UInt32 third = got;
            hc::click(v, NSMakePoint(18 + 10 + 60, 18 + 58 + piano::kDefaultPiano * 116 + 40));
            AudioUnitGetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &got, &sz);
            hc::check(third == 2 && got == (UInt32)piano::kDefaultPiano, "a click on the third piano's card chooses it, and one on the default's card chooses that (after each click)", third, got);
            Buf a, b; play(u, 0.3, a, b, true);
        }
        // a chord held with the pedal: the photograph for him
        {
            midi(u, 0xB0, 64, 127);
            for (int k : {36, 48, 55, 60, 63, 67, 72}) midi(u, 0x90, k, 100);
            Buf a, b; play(u, 0.3, a, b, true); hc::pump(0.15);
            hc::shot(v, [NSString stringWithFormat:@"%s/window-chord.png", shots.c_str()]);
            PnLevels l = levels(u);
            hc::check(l.pedal > 0.5f, "the window is told the pedal is down");
            for (int k : {36, 48, 55, 60, 63, 67, 72}) midi(u, 0x80, k, 0);
            midi(u, 0xB0, 64, 0);
        }
        // every word 13 pt or more and none cut off (the view counts them as it draws)
        {
            CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit"));
            int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
            if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
            hc::check(worst >= 13 && cut == 0, "every word in the window is 13 pt or more and fits (smallest size a word needed, words that did not fit)", worst, cut);
        }
        // no word printed on another, with each piano chosen in turn (the kit's overlap sweep; its control is this same
        // test on a build made with EXTRA=-DPN_TEXT_CONTROL, which must fail here: README "The gates")
        {
            for (UInt32 i = 0; i < (UInt32)piano::kNumPianos; i++) { AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &i, sizeof i); Buf a, b; play(u, 0.1, a, b, true); hc::pump(0.12); [v display]; }
            const int over = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
            if (over) printf("      words printed on each other: %s\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlapPair")) UTF8String]);
            hc::check(over == 0, "no word is printed on top of another with each piano chosen in turn (pairs sharing ink)", over);
            UInt32 back = (UInt32)piano::kDefaultPiano; AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &back, sizeof back); Buf a, b; play(u, 0.1, a, b, true); hc::pump(0.12);
        }
        // the ORGAN chosen (its own picture: drawbars and two manuals), an F minor chord held: the photograph, and its words
        {
            UInt32 org = 0; for (int i = 0; i < piano::kNumPianos; i++) if (piano::kPianos[i].organ) { org = (UInt32)i; break; }
            AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &org, sizeof org);
            Buf a, b; play(u, 0.1, a, b, true);
            for (int k : {53, 56, 60}) midi(u, 0x90, k, 100);
            play(u, 0.3, a, b, true); hc::pump(0.15);
            hc::shot(v, [NSString stringWithFormat:@"%s/window-organ.png", shots.c_str()]);
            CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit"));
            int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
            if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
            PnLevels l = levels(u);
            hc::check(worst >= 13 && cut == 0 && l.key[56] > 0.3f && l.key[57] == 0, "the organ chosen: its keys light, and every word is 13 pt or more and fits (smallest size, words that did not fit)", worst, cut);
            for (int k : {53, 56, 60}) midi(u, 0x80, k, 0);
        }
        // the CLAVINET chosen (its own picture: the rocker tabs, one manual, the mute slider), a chord held: the photograph,
        // its words, and no knob greyed "not used" (a Clavinet turns all ten)
        {
            UInt32 cl = 0; for (int i = 0; i < piano::kNumPianos; i++) if (piano::kPianos[i].clav) { cl = (UInt32)i; break; }
            AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &cl, sizeof cl);
            Buf a, b; play(u, 0.1, a, b, true);
            for (int k : {37, 59, 63, 66}) midi(u, 0x90, k, 100);
            play(u, 0.3, a, b, true); hc::pump(0.15);
            hc::shot(v, [NSString stringWithFormat:@"%s/window-clavinet.png", shots.c_str()]);
            CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit"));
            int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
            if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
            const int over = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
            PnLevels l = levels(u);
            double peak = 0; for (float s2 : a) peak = std::max(peak, (double)std::fabs(s2));
            printf("      Clavinet: peak %.4f, key lights C#2 %.2f B3 %.2f Eb4 %.2f E4 %.2f, overlaps %d\n", peak, l.key[37], l.key[59], l.key[63], l.key[64], over);
            hc::check(cl > 0 && worst >= 13 && cut == 0 && over == 0 && l.key[37] > 0.3f && l.key[63] > 0.3f && l.key[64] == 0 && peak > 0.01, "the Clavinet chosen: it sounds, its keys light, every word is 13 pt or more, fits, and none is on another (smallest size, words that did not fit)", worst, cut);
            // ITS TABS AND MUTE SLIDER WORK (his pick 2026-11-25, "Make them work"). Where they are: the body is (318, 18)
            // 764 x 416 and the drawing is 100 units each way; tab i stands at x 8 + 4.7 i (+2.2 for the two pickup tabs),
            // 3.8 wide, from y 34.1 to 41.3; the slider's knob travels 15.6 units from x 72.6 (+1.6 to its middle)
            {
                auto at = [](CGFloat ux, CGFloat uy) { return NSMakePoint(318 + ux * 7.64, 18 + uy * 4.16); };
                auto tab = [&](int i) { return at(8 + 4.7 * i + (i >= 4 ? 2.2 : 0) + 1.9, 37.7); };
                hc::click(v, tab(2)); const float medium = param(u, kPnClavMedium);
                hc::click(v, tab(2)); const float again = param(u, kPnClavMedium);
                hc::click(v, at(27.45, 37.7));   // the control: between Soft and A/B, no tab
                float anyTab = 0; for (int t = kPnFirstTab; t < kPnFirstTab + piano::kTabs; t++) anyTab += param(u, t);
                hc::check(medium == 1 && again == 0 && anyTab == 0, "a click on the Medium tab flips it (its knob 1), a second click flips it back (0); control: a click between two tabs flips none (Medium after each click; all six after the control)", medium, anyTab);
                hc::clickDrag(v, at(74.2, 37.3), at(74.2 + 15.6 * 0.6, 37.3), 6); const float slid = param(u, kPnClavMute);
                hc::check(std::fabs(slid - 0.6f) < 0.06f, "the mute slider dragged 60% of its way: the Mute knob reads 0.6 (it)", slid);
                // the longest words they can say: three tone tabs down, the pickups out of phase, mute 40%; the photograph
                AudioUnitSetParameter(u, kPnClavTreble, kAudioUnitScope_Global, 0, 1, 0); AudioUnitSetParameter(u, kPnClavAB, kAudioUnitScope_Global, 0, 1, 0);
                AudioUnitSetParameter(u, kPnClavMute, kAudioUnitScope_Global, 0, 0.4f, 0);
                play(u, 0.1, a, b, true); hc::pump(0.15); [v display];
                hc::shot(v, [NSString stringWithFormat:@"%s/window-clavinet-tabs.png", shots.c_str()]);
                CGFloat w2 = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit"));
                int c2 = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
                const int o2 = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
                if (c2) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
                hc::check(w2 >= 13 && c2 == 0 && o2 == 0, "the tabs' longest words (three tone tabs, out of phase, mute 40%): 13 pt or more, they fit, none on another (smallest size, words cut)", w2, c2);
                // the overlap sweep passes two words that touch ("BRILLIANTMEDIUM" read as one word and passed it): side by
                // side on one line, no two words closer than 4 points. Control: the same measure across the whole window must
                // find a real pair (it is finite, so the measure ran)
                const CGFloat g2 = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"tightestGap"));
                printf("      the tightest two words side by side: %s, %.1f pt apart\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"tightPair")) UTF8String], g2);
                hc::check(g2 >= 4 && g2 < 1e8, "no two words side by side are closer than 4 points (the tightest pair's gap, pt)", g2);
                for (int t = kPnFirstTab; t < kPnNumParams; t++) AudioUnitSetParameter(u, t, kAudioUnitScope_Global, 0, kPnParams[t].def, 0);
            }
            for (int k : {37, 59, 63, 66}) midi(u, 0x80, k, 0);
            play(u, 0.4, a, b, true);
            UInt32 back = (UInt32)piano::kDefaultPiano; AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &back, sizeof back); play(u, 0.1, a, b, true); hc::pump(0.12);
        }
        // the BOOMER chosen (2026-11-29, "can you make a piano that sounds like the boomers piano ... add it to the piano
        // plugin"): THE SPECIALS' Boomer sting's first note held (C2), its picture with the bile, its words, and it sounds
        // in the middle (the game's piano is one channel: left and right the same)
        {
            UInt32 bm = 0; for (int i = 0; i < piano::kNumPianos; i++) if (!strcmp(piano::kPianos[i].id, "boomer")) { bm = (UInt32)i; break; }
            AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &bm, sizeof bm);
            Buf a, b; play(u, 0.2, a, b, true);
            midi(u, 0x90, 36, 100);
            play(u, 0.6, a, b, true); hc::pump(0.15);
            hc::shot(v, [NSString stringWithFormat:@"%s/window-boomer.png", shots.c_str()]);
            CGFloat worst = ((CGFloat (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"worstFit"));
            int cut = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWords"));
            const int over = ((int (*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"overlaps"));
            if (cut) printf("      a word that did not fit: \"%s\"\n", [((NSString *(*)(id, SEL))objc_msgSend)(v, NSSelectorFromString(@"cutWord")) UTF8String]);
            double peak = 0, ll = 0, rr = 0, lr = 0;
            for (size_t i = 0; i < a.size(); i++) { peak = std::max(peak, (double)std::fabs(a[i])); ll += (double)a[i] * a[i]; rr += (double)b[i] * b[i]; lr += (double)a[i] * b[i]; }
            const double alike = lr / std::sqrt(ll * rr + 1e-30);
            PnLevels l = levels(u);
            printf("      Boomer: peak %.4f, left/right alike %.3f, key light C2 %.2f C#2 %.2f, overlaps %d\n", peak, alike, l.key[36], l.key[37], over);
            hc::check(bm > 0 && worst >= 13 && cut == 0 && over == 0 && peak > 0.01 && alike > 0.9 && l.key[36] > 0.2f && l.key[37] == 0,
                      "the Boomer chosen: it sounds nearly mono, its key lights, every word is 13 pt or more, fits, and none is on another (smallest size, words cut)", worst, cut);
            midi(u, 0x80, 36, 0); play(u, 0.3, a, b, true);
            UInt32 back = (UInt32)piano::kDefaultPiano; AudioUnitSetProperty(u, kPnPianoProperty, kAudioUnitScope_Global, 0, &back, sizeof back); play(u, 0.1, a, b, true); hc::pump(0.12);
        }
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
        hc::pump(0.3);
        // ---- closing a song with the window open
        int closed = 0; int bad = hc::closeCheck(c, @"timer", false, &closed);
        hc::oks() += closed; hc::fails() += bad;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
