// Open the BUILT plugin the way a host does, without installing it or opening FL: register its Audio Unit in this
// process only, then (1) lifecycle: rates, mono/stereo, keys, sounds, reset, state, re-initialize; (2) sound: keys sent
// as MIDI come out exactly as the offline instrument makes them, for every sound; (3) the window: photographs at 2x
// and real mouse events on its controls. Nothing is played aloud.   Usage: au_check <bundle> <out-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/lookatme.hpp"
#include "../au/LookAtMeShared.h"
#include <cmath>
#include <vector>

static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-84s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }

using frost::hostcheck::shot;   // the suite's one window photograph (FrostSuite/kit/host_check.h)
// open + render: the suite's host helpers (FrostSuite/kit/host_check.h), one sample clock for the whole tool
static AudioUnit open(AudioComponent c, double fs, int channels) { return frost::hostcheck::openInstrument(c, fs, channels); }
static bool render(AudioUnit u, UInt32 n, std::vector<float> &L, std::vector<float> *R = nullptr) {
    if (OSStatus e = frost::hostcheck::render(u, n, L, R)) { static int said = 0; if (!said++) printf("RENDER FAILED (%d): every check that reads sound after this is void\n", (int)e); fails++; return false; }
    return true;
}
static float pk(const std::vector<float> &x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'LkMe', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("LookAtMeAUFactory"), d, CFSTR("Frost: LOOK AT ME (test)"));
        if (!c) { printf("cannot load bundle, or no LookAtMeAUFactory\n"); return 1; }

        // ---------------- lifecycle
        bool life = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) {
            AudioUnit u = open(c, fs, ch); if (!u) { life = false; printf("open failed at %g/%d\n", fs, ch); continue; }
            std::vector<float> L, R;
            MusicDeviceMIDIEvent(u, 0x90, 36, 100, 0); MusicDeviceMIDIEvent(u, 0x90, 43, 100, 100);
            for (int k = 0; k < 60; k++) {
                UInt32 n = 64 + (k * 37) % 960; if (!render(u, n, L, ch == 2 ? &R : nullptr)) life = false;
                if (k % 7 == 3) AudioUnitSetParameter(u, lam::kPlays, kAudioUnitScope_Global, 0, (float)(k % 2), 0);
                if (k % 5 == 2) { AUPreset pr{(SInt32)((k * 7) % lam::kNumPresets), nullptr}; if (AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr)) life = false; }
                if (k % 11 == 5) AudioUnitReset(u, kAudioUnitScope_Global, 0);
                if (k % 6 == 1) MusicDeviceMIDIEvent(u, k % 12 < 6 ? 0x90 : 0x80, 36 + k % 30, 90, k);
                if (k % 9 == 4) MusicDeviceMIDIEvent(u, 0xE0, 0, 64 + k, 0);
            }
            for (float v : L) if (!std::isfinite(v)) life = false;
            for (float v : R) if (!std::isfinite(v)) life = false;
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(u) || AudioUnitInitialize(u)) life = false;       // FL re-initializes on a rate change
            AudioComponentInstanceDispose(u);
        }
        check("lifecycle: 3 rates x mono/stereo, keys, bends, sounds, PLAYS flips, reset, state, re-initialize", life);

        // ---------------- the factory sounds and the saved state
        AudioUnit u = open(c, 48000, 2);
        CFArrayRef list = nullptr; UInt32 sz = sizeof list;
        OSStatus r = AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &sz);
        check("the host is offered every sound (808s and trap sounds)", r == noErr && list && CFArrayGetCount(list) == lam::kNumPresets, [NSString stringWithFormat:@"%ld of %d", list ? (long)CFArrayGetCount(list) : 0, lam::kNumPresets]);
        auto P = [&](int id) { AudioUnitParameterValue x; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &x); return x; };
        auto S = [&](int id, float x) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, x, 0); };
        auto find = [](const char *n) { for (int i = 0; i < lam::kNumPresets; i++) if (!strcmp(lam::presetName(i), n)) return i; return -1; };
        {   // a fresh plugin opens on the song's 808: its WARM drive and long length are on (control: the old first sound)
            AUPreset q{-1, nullptr}; UInt32 s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2);
            NSString *nm = q.presetName ? [(__bridge NSString *)q.presetName copy] : @"?"; if (q.presetName) CFRelease(q.presetName);
            const bool warm = lround(P(lam::k808 + f808::kDriveShape)) == 3 && P(lam::k808 + f808::kLength) > 50;
            float ln[f808::kNumParams]; f808::presetValues(0, ln); const bool controlWarm = lround(ln[f808::kDriveShape]) == 3 && ln[f808::kLength] > 50;
            check("a fresh plugin opens on LOOK AT ME, WARM drive, held (control: LONG NIGHT is not)", [nm isEqualToString:@"LOOK AT ME"] && warm && !controlWarm, nm);
        }
        const int rage = find("RAGE"), horn = find("AIR HORN"), longNight = find("LONG NIGHT");
        { AUPreset pr{horn, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
          float want[lam::kNumParams]; for (int i = 0; i < lam::kNumParams; i++) want[i] = P(i); lam::applyPreset(horn, want); bool same = true; for (int i = 0; i < lam::kNumParams; i++) same &= P(i) == want[i];
          check("choosing AIR HORN: PLAYS goes to TRAP SOUNDS and every sound control is AIR HORN's", same && P(lam::kPlays) == 1); }
        { AUPreset pr{rage, nullptr}; float hornCut = P(lam::kSyn + fsyn::kCutoff); AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
          check("choosing RAGE: PLAYS goes to 808, and the trap sound's controls are left as they were", P(lam::kPlays) == 0 && P(lam::kSyn + fsyn::kCutoff) == hornCut && P(lam::k808 + f808::kDrive) > 0.5f); }
        S(lam::k808 + f808::kDrop, 33); CFPropertyListRef st = nullptr; sz = sizeof st; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz);
        S(lam::k808 + f808::kDrop, 2); S(lam::kPlays, 1);
        AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); CFRelease(st);
        check("a saved project gets its own settings back (808 DROP 33, PLAYS 808)", P(lam::k808 + f808::kDrop) == 33 && P(lam::kPlays) == 0, [NSString stringWithFormat:@"drop %g plays %g", P(lam::k808 + f808::kDrop), P(lam::kPlays)]);

        // ---------------- sound: the plugin's output is the offline instrument's, sample for sample, in both ears
        auto keysFor = [](int preset) { return lam::presetSide(preset) == lam::side808 ? std::vector<int>{36, 43} : std::vector<int>{60, 64, 67}; };
        auto viaAU = [&](int preset, bool breakIt, std::vector<float> &L, std::vector<float> &R) {
            AUPreset q{preset, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
            if (breakIt) { int id = lam::presetSide(preset) == lam::side808 ? lam::k808 + f808::kTune : lam::kSyn + fsyn::kASemi; S(id, P(id) + 1); }
            AudioUnitReset(u, kAudioUnitScope_Global, 0);
            const int hold = 48000, total = hold + 96000; int done = 0; bool off = false; auto keys = keysFor(preset);
            for (size_t k = 0; k < keys.size(); k++) MusicDeviceMIDIEvent(u, 0x90, keys[k], 110, (UInt32)(k * 2400 % 208));
            while (done < total) {                       // FL's 208-sample buffers; the keys come up at their exact sample
                UInt32 n = std::min(208, total - done);
                if (!off && hold < done + (int)n) { for (int k : keys) MusicDeviceMIDIEvent(u, 0x80, k, 0, hold - done); off = true; }
                render(u, n, L, &R); done += n;
            }
        };
        auto offline = [&](int preset, std::vector<float> &L, std::vector<float> &R) {
            lam::Instrument e; lam::defaults(e.p); lam::applyPreset(preset, e.p); e.prepare(48000);
            const int hold = 48000, total = hold + 96000; auto keys = keysFor(preset);
            for (int i = 0; i < total; i++) {
                for (size_t k = 0; k < keys.size(); k++) if (i == (int)(k * 2400 % 208)) e.noteOn(keys[k], 110 / 127.0f);
                if (i == hold) for (int k : keys) e.noteOff(k);
                float l, rr; e.next(l, rr); L.push_back(l); R.push_back(rr);
            }
        };
        double worst = 0; int heard = 0, worstAt = -1;
        for (int i = 0; i < lam::kNumPresets; i++) {
            std::vector<float> aL, aR, oL, oR; viaAU(i, false, aL, aR); offline(i, oL, oR);
            double dmax = aL.size() == oL.size() ? 0 : 9; for (size_t k = 0; k < std::min(aL.size(), oL.size()); k++) dmax = std::max({dmax, (double)std::fabs(aL[k] - oL[k]), (double)std::fabs(aR[k] - oR[k])});
            if (dmax > worst) { worst = dmax; worstAt = i; }
            heard += std::max(pk(aL), pk(aR)) > 0.03f;
        }
        check("every sound through the plugin = the offline instrument, both ears (within a millionth)", worst < 1e-6, [NSString stringWithFormat:@"largest difference %g (%s)", worst, worstAt >= 0 ? lam::presetName(worstAt) : "-"]);
        check("and every one of them makes sound through the plugin", heard == lam::kNumPresets, [NSString stringWithFormat:@"%d of %d", heard, lam::kNumPresets]);
        { std::vector<float> aL, aR, oL, oR; viaAU(rage, true, aL, aR); offline(rage, oL, oR); double dm = 0; for (size_t k = 0; k < aL.size(); k++) dm = std::max(dm, (double)std::fabs(aL[k] - oL[k]));
          check("control: with TUNE moved the plugin's output is NOT the offline one", dm > 0.01, [NSString stringWithFormat:@"largest difference %g", dm]); }
        {   // PLAYS routes the keys: on 808 a C2 is an 808, on TRAP SOUNDS the same key is the trap sound
            auto at = [&](int plays) { AUPreset q{longNight, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
                S(lam::kPlays, (float)plays); AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> L, R; MusicDeviceMIDIEvent(u, 0x90, 36, 110, 0);
                for (int k = 0; k < 100; k++) render(u, 480, L, &R); MusicDeviceMIDIEvent(u, 0x80, 36, 0, 0);
                double side = 0, all = 0; for (size_t i = 0; i < L.size(); i++) { side += (L[i] - R[i]) * (L[i] - R[i]); all += (L[i] + R[i]) * (L[i] + R[i]); } return std::make_pair(side / std::max(1e-20, all), (double)pk(L)); };
            auto on808 = at(0), onSounds = at(1);
            check("PLAYS 808: the 808 is dead centre (no difference between the ears)", on808.first < 1e-12 && on808.second > 0.05, [NSString stringWithFormat:@"side/mid %g, peak %.3f", on808.first, on808.second]);
            check("control: PLAYS TRAP SOUNDS, the same key is a different, stereo sound", onSounds.first > 1e-4, [NSString stringWithFormat:@"side/mid %g", onSounds.first]);
        }
        {   // a stuck note: switch PLAYS with a key down, let go: silence
            S(lam::kPlays, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> L, R; MusicDeviceMIDIEvent(u, 0x90, 36, 110, 0);
            for (int k = 0; k < 20; k++) render(u, 480, L, &R); S(lam::kPlays, 1); MusicDeviceMIDIEvent(u, 0x80, 36, 0, 0);
            for (int k = 0; k < 200; k++) render(u, 480, L, &R); std::vector<float> tail(L.end() - 4800, L.end());
            check("flip PLAYS with a key down, let go: the 808 still stops", pk(tail) < 1e-4, [NSString stringWithFormat:@"tail peak %g", pk(tail)]);
        }

        // ---------------- the window
        NSView *v = frost::hostcheck::openWindow(u);   // the suite's one way of opening a plugin's window (kit/host_check.h)
        if (!v) return 1;
        NSWindow *win = v.window;
        NSString *pre = @(argv[2]);
        auto rectOf = [&](int kind, int id) { return [[v performSelector:@selector(rectOfKind:item:) withObject:@(kind) withObject:@(id)] rectValue]; };
        auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks) { return frost::hostcheck::mouseEvent(v, t, NSMakePoint(x, y), clicks); };
        auto click = [&](CGFloat x, CGFloat y, int n) { frost::hostcheck::click(v, NSMakePoint(x, y), 0, n); };
        auto clickIn = [&](NSRect rr, int n = 1) { click(NSMidX(rr), NSMidY(rr), n); };
        auto preset = [&]() { AUPreset q{-1, nullptr}; UInt32 s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2); if (q.presetName) CFRelease(q.presetName); return (int)q.presetNumber; };
        enum { itPlays = 0, itSound, itBar, itStepL, itStepR, itStepMid, itHear, itShelf, itPage };   // itBar = a knob since window v2
        auto pageOf = [&](int id) { return [[v performSelector:@selector(pageOfControl:) withObject:@(id)] intValue]; };
        auto showPage = [&](int id) { clickIn(rectOf(itPage, pageOf(id))); };
        {   // the amp's pages: every control of each side is on exactly one of them
            for (int side = 0; side < 2; side++) {
                const int np = [[v performSelector:@selector(pageCount:) withObject:@(side)] intValue];
                std::vector<int> seen(lam::kNumParams, 0);
                for (int pg = 0; pg < np; pg++) for (NSNumber *id in [v performSelector:@selector(controlsOnPage:side:) withObject:@(pg) withObject:@(side)]) seen[id.intValue]++;
                int bad = 0, from = side == 0 ? lam::k808 : lam::kSyn, to = side == 0 ? lam::kSyn : lam::kNumParams;
                for (int id = from; id < to; id++) bad += seen[id] != 1;
                for (int id = 0; id < lam::kNumParams; id++) if (id < from || id >= to) bad += seen[id] != 0;
                check(side == 0 ? "every 808 control is on exactly one amp page" : "every trap-sound control is on exactly one amp page", bad == 0, [NSString stringWithFormat:@"%d wrong", bad]);
            }
        }
        auto openCase = [&](int i) { clickIn(rectOf(itShelf, lam::presetShelf(i))); };
        auto tick = [&]() { [v performSelector:@selector(tick)]; };
        { AUPreset q{0, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q); }
        S(lam::kPlays, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0);
        // the 808 side: click RAGE, it loads and plays; photograph it while the speaker pumps
        if (lam::presetShelf(rage) != lam::presetShelf(0)) check("control: before its CD case is opened, RAGE is not listed", rectOf(itSound, rage).size.width == 0);
        openCase(rage);
        NSRect rRage = rectOf(itSound, rage);
        check("click RAGE's CD case: RAGE is in the list", rRage.size.width > 0);
        clickIn(rRage);
        std::vector<float> q, qR; for (int k = 0; k < 20; k++) render(u, 512, q, &qR);
        check("click RAGE: it loads", preset() == rage, [NSString stringWithFormat:@"sound %d", preset()]);
        check("and plays (the click sends its key)", pk(q) > 0.03f, [NSString stringWithFormat:@"peak %.3f", pk(q)]);
        for (int k = 0; k < 4; k++) tick();
        shot(v, [pre stringByAppendingString:@"-808s.png"]);
        // a bar: press a quarter along DRIVE, drag to three quarters, double-click back to its start
        // a knob: DRIVE from 0, drag up 40 points (a quarter of the 160-point turn), then up to 120, then double-click back to its start
        const int drive = lam::k808 + f808::kDrive;
        check("control: before its page is shown, DRIVE's knob is not drawn", rectOf(itBar, drive).size.width == 0);
        showPage(drive); NSRect bar = rectOf(itBar, drive);
        check("click DRIVE's page button: its knob is drawn", bar.size.width > 0);
        S(drive, 0);
        [v mouseDown:ev(NSEventTypeLeftMouseDown, NSMidX(bar), NSMidY(bar), 1)];
        [v mouseDragged:ev(NSEventTypeLeftMouseDragged, NSMidX(bar), NSMidY(bar) - 40, 1)];
        check("drag DRIVE's knob up 40 points: 25%", std::fabs(P(drive) - 0.25f) < 0.02f, [NSString stringWithFormat:@"%g", P(drive)]);
        [v mouseDragged:ev(NSEventTypeLeftMouseDragged, NSMidX(bar), NSMidY(bar) - 120, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, NSMidX(bar), NSMidY(bar) - 120, 1)];
        check("on up to 120 points: 75%", std::fabs(P(drive) - 0.75f) < 0.02f, [NSString stringWithFormat:@"%g", P(drive)]);
        [v mouseDown:ev(NSEventTypeLeftMouseDown, NSMidX(bar), NSMidY(bar), 1)]; [v mouseDragged:ev(NSEventTypeLeftMouseDragged, NSMidX(bar), NSMidY(bar) + 500, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, NSMidX(bar), NSMidY(bar) + 500, 1)];
        check("drag far down: it stops at the bottom (0%)", P(drive) == 0, [NSString stringWithFormat:@"%g", P(drive)]);
        clickIn(bar, 2); check("double-click DRIVE: back to its start (20%)", P(drive) == f808::kParams[f808::kDrive].def, [NSString stringWithFormat:@"%g", P(drive)]);
        const int slide = lam::k808 + f808::kSlideMode; S(slide, 0); showPage(slide);
        clickIn(rectOf(itStepR, slide)); check("SLIDE's right arrow: OVERLAP -> ALWAYS", P(slide) == 1);
        clickIn(rectOf(itStepL, slide)); clickIn(rectOf(itStepL, slide)); check("left arrow twice from there wraps round to CHORDS", P(slide) == 2, [NSString stringWithFormat:@"%g", P(slide)]);
        const int mode = lam::k808 + f808::kMode; S(mode, 0); showPage(mode); clickIn(rectOf(itStepMid, mode)); check("click the middle of 808 WAY: REAL -> LAYERED", P(mode) == 1);
        {   // YEERN 101 (2026-11-25): in RAGE's case; it loads with the fifth DRIVE SHAPE, HARD WARM, which the arrows reach
            const int yn = find("YEERN 101"), shape = lam::k808 + f808::kDriveShape;
            if (rectOf(itSound, yn).size.width == 0) openCase(yn);
            check("YEERN 101 is in the DISTORTED case's list", yn >= 0 && rectOf(itSound, yn).size.width > 0);
            clickIn(rectOf(itSound, yn)); q.clear(); for (int k = 0; k < 20; k++) render(u, 512, q, &qR);
            check("click YEERN 101: it loads with DRIVE SHAPE HARD WARM and DROP 28, and plays", preset() == yn && P(shape) == 4 && P(lam::k808 + f808::kDrop) == 28 && pk(q) > 0.03f,
                  [NSString stringWithFormat:@"sound %d, shape %g, peak %.3f", preset(), P(shape), pk(q)]);
            showPage(shape); for (int k = 0; k < 4; k++) tick();
            shot(v, [pre stringByAppendingString:@"-yeern-101.png"]);
            clickIn(rectOf(itStepR, shape)); check("DRIVE SHAPE's right arrow from HARD WARM wraps round to SOFT", P(shape) == 0, [NSString stringWithFormat:@"%g", P(shape)]);
            clickIn(rectOf(itStepL, shape)); check("and its left arrow goes back to HARD WARM", P(shape) == 4, [NSString stringWithFormat:@"%g", P(shape)]);
            showPage(mode);
        }
        {   // control: clicks on empty places change nothing
            float before[lam::kNumParams]; for (int k = 0; k < lam::kNumParams; k++) before[k] = P(k); int p0 = preset();
            click(672, 200, 1); click(670, 390, 1); click(1330, 790, 1); click(60, 300, 1); click(395, 790, 1);
            bool same = preset() == p0; for (int k = 0; k < lam::kNumParams; k++) same &= before[k] == P(k);
            check("control: clicks on the lid, the title, the sky, the carpet and a corner change nothing", same);
        }
        // the other side: TRAP SOUNDS button, then AIR HORN
        clickIn(rectOf(itPlays, lam::sideSounds)); check("click TRAP SOUNDS: PLAYS flips", P(lam::kPlays) == 1);
        openCase(horn);
        NSRect rHorn = rectOf(itSound, horn); check("open its CD case: AIR HORN is now in the list", rHorn.size.width > 0);
        check("control: RAGE is no longer in the list", rectOf(itSound, rage).size.width == 0);
        clickIn(rHorn); q.clear(); for (int k = 0; k < 20; k++) render(u, 512, q, &qR);
        check("click AIR HORN: it loads and plays", preset() == horn && pk(q) > 0.03f, [NSString stringWithFormat:@"sound %d, peak %.3f", preset(), pk(q)]);
        for (int k = 0; k < 4; k++) tick();
        shot(v, [pre stringByAppendingString:@"-trap-sounds.png"]);
        const int wave = lam::kSyn + fsyn::kAWave; S(wave, 0); showPage(wave); clickIn(rectOf(itStepR, wave)); check("WAVE A's right arrow: SINE -> TRIANGLE", P(wave) == 1);
        const int cut = lam::kSyn + fsyn::kCutoff; S(cut, 30); showPage(cut); NSRect cb = rectOf(itBar, cut);
        [v mouseDown:ev(NSEventTypeLeftMouseDown, NSMidX(cb), NSMidY(cb), 1)]; [v mouseDragged:ev(NSEventTypeLeftMouseDragged, NSMidX(cb), NSMidY(cb) - 80, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, NSMidX(cb), NSMidY(cb) - 80, 1)];
        check("CUTOFF's knob is spread by octaves: half a turn up from 30 Hz is about 735 Hz", std::fabs(P(cut) - 734.8f) < 20, [NSString stringWithFormat:@"%g Hz", P(cut)]);
        // click-to-hear off: a sound loads silently
        AudioUnitReset(u, kAudioUnitScope_Global, 0);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1.8]];     // let the last audition's key come up
        clickIn(rectOf(itHear, 0));
        q.clear(); for (int k = 0; k < 400; k++) render(u, 512, q, &qR); q.clear();
        const int pad = find("DARK PAD"); openCase(pad); clickIn(rectOf(itSound, pad)); for (int k = 0; k < 20; k++) render(u, 512, q, &qR);
        check("control: with CLICK TO HEAR off, clicking DARK PAD loads it silently", preset() == pad && q.size() == 20 * 512 && pk(q) < 1e-4, [NSString stringWithFormat:@"sound %d, peak %g", preset(), pk(q)]);
        // DEAD CENTER BASS sits in the same case; loading it sets the new SWELL and STEREO DELAY controls the window shows
        { const int dc = find("DEAD CENTER BASS"); clickIn(rectOf(itSound, dc)); for (int k = 0; k < 4; k++) render(u, 512, q, &qR); tick();
          check("click DEAD CENTER BASS: it loads with SWELL 11 s and STEREO DELAY 3.2 ms", preset() == dc && P(lam::kSyn + fsyn::kSwell) == 11000 && fabsf(P(lam::kSyn + fsyn::kStereoDelay) - 3.2f) < 1e-4,
                [NSString stringWithFormat:@"sound %d", preset()]);
          shot(v, [pre stringByAppendingString:@"-dead-center.png"]); }
        { const int dc2 = find("DEAD CENTER BASS V2"); clickIn(rectOf(itSound, dc2)); for (int k = 0; k < 4; k++) render(u, 512, q, &qR); tick();
          check("click DEAD CENTER BASS V2: it loads with the REED layer on (0.35, +1 oct)", dc2 >= 0 && preset() == dc2 && fabsf(P(lam::kSyn + fsyn::kReed) - 0.35f) < 1e-4 && P(lam::kSyn + fsyn::kReedOct) == 1,
                [NSString stringWithFormat:@"sound %d", preset()]);
          shot(v, [pre stringByAppendingString:@"-dead-center-v2.png"]); }
        // the speaker: it moves with sound and rests in silence
        auto band = [&]() { NSRect rr = NSMakeRect(300, 50, 744, 290); /* the two subs in the lid */ NSBitmapImageRep *rep = frost::hostcheck::cachedSnapshot(v, rr); return [NSData dataWithBytes:rep.bitmapData length:rep.bytesPerRow * rep.pixelsHigh]; };
        auto differ = [](NSData *a, NSData *b2) { const uint8_t *p = (const uint8_t *)a.bytes, *q2 = (const uint8_t *)b2.bytes; long n = 0; for (NSUInteger i = 0; i < std::min(a.length, b2.length); i += 4) n += p[i] != q2[i] || p[i + 1] != q2[i + 1] || p[i + 2] != q2[i + 2]; return n; };
        S(lam::kPlays, 0); { AUPreset q2{longNight, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q2, sizeof q2); }
        AudioUnitReset(u, kAudioUnitScope_Global, 0); for (int t = 0; t < 40; t++) { std::vector<float> z, zR; render(u, 512, z, &zR); tick(); }
        NSData *quiet = band(); { std::vector<float> z, zR; render(u, 512, z, &zR); tick(); } NSData *quiet2 = band();
        MusicDeviceMIDIEvent(u, 0x90, 36, 120, 0); { std::vector<float> z, zR; for (int k = 0; k < 3; k++) render(u, 512, z, &zR); tick(); } NSData *loud = band();
        MusicDeviceMIDIEvent(u, 0x80, 36, 0, 0);
        check("an 808 hit pushes the subs out (pixels changed)", differ(quiet, loud) > 500, [NSString stringWithFormat:@"%ld pixels", differ(quiet, loud)]);
        check("control: in silence the subs stand still", differ(quiet, quiet2) == 0, [NSString stringWithFormat:@"%ld pixels", differ(quiet, quiet2)]);
        win.contentView = nil; v = nil;
        AudioComponentInstanceDispose(u);
        printf("\n%s\n", fails ? "FAILED" : "all checks pass");
        return fails ? 1 : 0;
    }
}
