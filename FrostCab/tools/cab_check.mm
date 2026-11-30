// Open the BUILT Frost Cab the way FL does, without installing it or opening FL: register its Audio Unit in this
// process only, then check (1) its parameters and presets are the rig's table, (2) what comes out is the offline
// engine's (src/frostcab.hpp), sample for sample, and the delay it reports is the rig's, (3) a saved state comes back,
// (4) the window: every picture it draws is in the bundle, every word is kCabMinTextPt or more and whole for every
// piece and choice, real mouse clicks put a pedal down, swap it, take it off, turn a knob, step the cabinet, the amp,
// the preset and the theme, and a photograph of each wall at 2x. Nothing is played aloud.   Usage: cab_check <FrostCab.component> <out-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../src/frostcab.hpp"
#include "../au/cab_ui.h"
#include "../au/CabLayout.h"
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/plain_words.hpp"
#include <cstdio>

@interface NSView (FrostCabProbe)   // what the window answers (au/CabView.mm)
- (int)themeIndex; - (void)setTheme:(int)t; - (BOOL)pluginGone; - (BOOL)readAll;
- (int)selectedPiece; - (void)selectPiece:(int)s; - (NSRect)rectForKind:(int)k id:(long)id nth:(int)n; - (NSArray *)textReport;
@end

static int fails = 0;
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%s  %-78s %s\n", ok ? "ok  " : "FAIL", what, detail.UTF8String); fails += !ok; }

static const double kSr = 48000;
static std::vector<float> gIn;   // the guitar: a decaying low-E sawtooth, guitar volts
static size_t gAt = 0;
static OSStatus feed(void *, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
    for (UInt32 b = 0; b < io->mNumberBuffers; b++) {
        float *d = (float *)io->mBuffers[b].mData;
        for (UInt32 i = 0; i < n; i++) d[i] = gAt + i < gIn.size() ? gIn[gAt + i] : 0.f;
    }
    gAt += n;
    return noErr;
}
static AudioUnit openAU(AudioComponent c) {
    AudioUnit u; if (AudioComponentInstanceNew(c, &u)) return nullptr;
    AudioStreamBasicDescription in{kSr, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 1, 32, 0};
    AudioStreamBasicDescription out = in; out.mChannelsPerFrame = 2;
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &in, sizeof in)) return nullptr;
    if (AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &out, sizeof out)) return nullptr;
    UInt32 mf = 1024; AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
    AURenderCallbackStruct cb{feed, nullptr};
    if (AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb)) return nullptr;
    if (AudioUnitInitialize(u)) return nullptr;
    return u;
}
static bool renderAll(AudioUnit u, std::vector<float> &L, std::vector<float> &R, UInt32 block) {
    static float a[1024], b[1024];
    gAt = 0; L.clear(); R.clear();
    AudioUnitReset(u, kAudioUnitScope_Global, 0);
    for (double t = 0; L.size() < gIn.size(); t += block) {
        struct { AudioBufferList l; AudioBuffer b2; } bl; bl.l.mNumberBuffers = 2;
        bl.l.mBuffers[0] = {1, block * 4, a}; bl.b2 = {1, block * 4, b};
        AudioTimeStamp ts{}; ts.mSampleTime = t; ts.mFlags = kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags fl = 0;
        if (AudioUnitRender(u, &fl, &ts, 0, block, &bl.l)) return false;
        L.insert(L.end(), a, a + block); R.insert(R.end(), b, b + block);
    }
    return true;
}
using frost::hostcheck::shot;
using frost::hostcheck::click;
static float param(AudioUnit u, unsigned id) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &v); return v; }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { printf("usage: cab_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        NSString *prefix = @(argv[2]);
        AudioComponentDescription d{kAudioUnitType_Effect, 'FCab', 'FrML', 0, 0};
        AudioComponent comp = frost::hostcheck::registerBundle(argv[1], CFSTR("FrostCabAUFactory"), d, CFSTR("Frost: Frost Cab (test)"));
        check("the bundle loads and exports FrostCabAUFactory (the Info.plist's factoryFunction)", comp != nullptr);
        if (!comp) return 1;
        AudioUnit u = openAU(comp);
        check("it opens, mono in, stereo out, at 48 kHz", u != nullptr);
        if (!u) return 1;

        // ---- 1 parameters and presets
        auto table = frostcab::buildParams();
        UInt32 sz = 0; AudioUnitGetPropertyInfo(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, nullptr);
        std::vector<AudioUnitParameterID> ids(sz / sizeof(AudioUnitParameterID));
        AudioUnitGetProperty(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &sz);
        check("the host sees every knob of the rig's table", ids.size() == table.size(), [NSString stringWithFormat:@"%zu of %zu", ids.size(), table.size()]);
        bool namesOk = true; NSString *firstBad = @"";
        for (auto &t : table) {
            AudioUnitParameterInfo info{}; UInt32 isz = sizeof info;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, t.id, &info, &isz)) { namesOk = false; continue; }
            NSString *n = info.cfNameString ? (__bridge NSString *)info.cfNameString : @"";
            if (![n isEqualToString:@(t.name.c_str())]) { namesOk = false; if (!firstBad.length) firstBad = n; }
            if (info.cfNameString && (info.flags & kAudioUnitParameterFlag_CFNameRelease)) CFRelease(info.cfNameString);
        }
        check("every knob the host sees has the piece's own name", namesOk, firstBad);
        CFArrayRef plist = nullptr; sz = sizeof plist;
        AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &plist, &sz);
        check("the presets are FL's factory presets", plist && CFArrayGetCount(plist) == (CFIndex)frostcab::presets().size(),
              [NSString stringWithFormat:@"%ld", plist ? (long)CFArrayGetCount(plist) : -1L]);
        if (plist) CFRelease(plist);

        // ---- 2 sound: the plugin is the offline rig, sample for sample, on EVERY preset (so every pedal on the board,
        // the oversampled ones included, is compared; build this tool with the plugin's -O3, see build-cab-check.sh)
        gIn.assign((size_t)(kSr * 1.5), 0.f);
        { double ph = 0; for (size_t i = 0; i < gIn.size(); i++) { double t = i / kSr; ph += 82.4 / kSr; if (ph >= 1) ph -= 1;
            gIn[i] = (float)(0.5 * (2 * ph - 1) * std::exp(-t * 1.8) * std::min(1.0, t * 2000)); } }
        for (size_t p = 0; p < frostcab::presets().size(); p++) {
            AUPreset pre{(SInt32)p, CFSTR("")};
            AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pre, sizeof pre);
            std::vector<float> L, R;
            bool rendered = renderAll(u, L, R, 208);
            frostcab::Engine off; off.load(frostcab::presets()[p]); off.prepare(kSr, 1024); off.reset();
            std::vector<float> oL = gIn, oR(gIn.size());
            for (size_t at = 0; at < oL.size(); at += 208) off.process(oL.data() + at, oR.data() + at, (int)std::min<size_t>(208, oL.size() - at));
            double diff = 0, pk = 0;
            for (size_t i = 0; i < gIn.size(); i++) { diff = std::max(diff, (double)std::fabs(L[i] - oL[i]) + std::fabs(R[i] - oR[i])); pk = std::max(pk, (double)std::fabs(L[i])); }
            check([NSString stringWithFormat:@"preset %zu (%s) through the plugin == the offline rig, sample for sample", p,
                   frostcab::presets()[p].name].UTF8String, rendered && diff == 0 && pk > 0.01,
                  [NSString stringWithFormat:@"max diff %.2g, peak %.2f", diff, pk]);
            Float64 lat = -1; sz = sizeof lat; AudioUnitGetProperty(u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &sz);
            check([NSString stringWithFormat:@"preset %zu: the delay it reports is the rig's", p].UTF8String,
                  std::fabs(lat * kSr - off.latency()) < 0.5, [NSString stringWithFormat:@"%.0f samples", lat * kSr]);
        }
        { AUPreset pre{1, CFSTR("")};   // the steps below start from preset 1, as before
          AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pre, sizeof pre); }

        // ---- 3 a saved state comes back
        unsigned drive = 0; for (auto &t : table) if (t.name == std::string(tubescreamer::kInfo.name) + ": Drive") drive = t.id;
        AudioUnitSetParameter(u, drive, kAudioUnitScope_Global, 0, 77, 0);
        CFPropertyListRef state = nullptr; sz = sizeof state;
        AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &sz);
        AudioUnitSetParameter(u, drive, kAudioUnitScope_Global, 0, 5, 0);
        AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state);
        check("a saved state comes back (Tube Screamer Drive 77 -> 5 -> restored)", drive && param(u, drive) == 77.f,
              [NSString stringWithFormat:@"%.1f", param(u, drive)]);
        if (state) CFRelease(state);

        // ---- 4 the window: the stage, the pieces, the strip; every word big enough and whole, for every piece
        NSView *v = frost::hostcheck::openWindow(u);
        check("it offers its own window", v != nil);
        if (v) {
            check("the window is 1280 x 800 (Frost Room's size)", v.bounds.size.width == 1280 && v.bounds.size.height == 800);
            NSBundle *vb = [NSBundle bundleForClass:[v class]];
            int missing = 0; NSString *firstMissing = @"";
            auto need = [&](NSString *name) { if (![vb URLForResource:name withExtension:nil]) { if (!missing++) firstMissing = name; } };
            for (int t = 0; t < 3; t++) need(@[@"wall-hendrix.jpg", @"wall-blues.jpg", @"wall-oasis.jpg"][t]);
            for (int k = 0; k < kCabArtCount; k++) need([NSString stringWithFormat:@"cab-%d.png", k]);
            for (int j = 0; j < frostcab::kAmpCount; j++) for (int k = 0; k < kSeatCount; k++) need([NSString stringWithFormat:@"head-%d-%d.png", j, k]);
            int noArt = 0;
            for (auto &r : frostcab::kBoard) {
                bool has = false;
                for (int k = 0; k < kPedalArtCount; k++) has |= !strcmp(kPedalArtCode[k], r.info.subtype);
                noArt += !has;
                need([NSString stringWithFormat:@"pedal-%s.png", r.info.subtype]);
            }
            check("every board pedal has its own 3D picture, by its own code", noArt == 0, [NSString stringWithFormat:@"%d without", noArt]);
            check("every picture the window draws is in the bundle", missing == 0, [NSString stringWithFormat:@"%d missing %@", missing, firstMissing]);

            // the words, for every piece the strip can show: no word under kCabMinTextPt, none cut off or broken
            auto setp = [&](unsigned id, float val) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, val, 0); };
            int frames = 0, words = 0, bad = 0, spec = 0; NSString *firstBad = @"", *firstSpec = @"";
            CGFloat smallest = 1e9;
            // a spec-sheet word still on the window: any FrostSuite/kit/plain_words.hpp "from", a name ending " circuit", a value in cm or °C
            auto specWord = [](NSString *w) {
                for (const frost::PlainWord &pw : frost::kPlainWords) if ([w caseInsensitiveCompare:@(pw.from)] == NSOrderedSame) return true;
                return (bool)([w hasSuffix:@" circuit"] || [w hasSuffix:@" cm"] || [w hasSuffix:@"°C"] || [w containsString:@"volts at 0 dBFS"]);
            };
            auto sweep = [&](NSString *what) {
                frost::hostcheck::cachedSnapshot(v); frames++;
                for (NSDictionary *t in [v textReport]) {
                    if (specWord(t[@"text"]) && !spec++) firstSpec = [NSString stringWithFormat:@"%@: \"%@\"", what, t[@"text"]];
                    words++; smallest = std::min<CGFloat>(smallest, [t[@"size"] doubleValue]);
                    if ([t[@"size"] doubleValue] < kCabMinTextPt - 1e-3 || ![t[@"fits"] boolValue])
                        if (!bad++) firstBad = [NSString stringWithFormat:@"%@: \"%@\" at %.1f pt%@", what, t[@"text"], [t[@"size"] doubleValue], [t[@"fits"] boolValue] ? @"" : @", does not fit"];
                }
            };
            for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 1);
            [v readAll];
            for (int a = 0; a <= frostcab::kAmpCount; a++) { setp(frostcab::kAmp, a); [v readAll]; [v selectPiece:kPieceHead]; sweep([NSString stringWithFormat:@"amp %d", a]); }
            unsigned rotCab = 0;
            for (auto &dd : table) if (dd.owner == 200 && dd.index == 0) rotCab = dd.id;
            for (int c = 0; c <= frostcab::kCabNone; c++)
                for (int rc = 0; rc < (c == frostcab::kCabRotary ? 2 : 1); rc++) {
                    setp(frostcab::kCab, c); setp(rotCab, rc); [v readAll]; [v selectPiece:kPieceCab];
                    sweep([NSString stringWithFormat:@"cabinet %d.%d", c, rc]);
                }
            for (int b = 0; b < frostcab::kBoardCount; b++) {   // every choice of each pedal's choices, too
                [v selectPiece:b];
                std::vector<const frostcab::ParamDesc *> chs;
                for (auto &dd : table) if (dd.owner == b && dd.index >= 0 && dd.p.unit == frost::Unit::Indexed) chs.push_back(&dd);
                sweep([NSString stringWithFormat:@"pedal %s", frostcab::kBoard[b].info.subtype]);
                for (auto *ch : chs) {
                    for (int i = 0; i <= (int)(ch->p.max - ch->p.min); i++) { setp(ch->id, ch->p.min + i); [v readAll]; sweep(@(ch->name.c_str())); }
                    setp(ch->id, ch->p.def);
                }
            }
            for (int j = 0; j < frostcab::kAmpCount; j++) {   // every choice of the amps' choices
                setp(frostcab::kAmp, j + 1); [v readAll]; [v selectPiece:kPieceHead];
                for (auto &dd : table) if (dd.owner == 100 + j && dd.p.unit == frost::Unit::Indexed) {
                    for (int i = 0; i <= (int)(dd.p.max - dd.p.min); i++) { setp(dd.id, dd.p.min + i); [v readAll]; sweep(@(dd.name.c_str())); }
                    setp(dd.id, dd.p.def);
                }
            }
            check([NSString stringWithFormat:@"every word is %.0f pt or more and whole, for every piece and choice", kCabMinTextPt].UTF8String,
                  bad == 0 && words > 1000, [NSString stringWithFormat:@"%d frames, %d words, smallest %.1f pt; %d bad %@", frames, words, smallest, bad, firstBad]);
            check("plain words for every piece and choice: no spec-sheet name (FrostSuite/kit/plain_words.hpp), no cm or °C on the window",
                  spec == 0 && words > 1000, [NSString stringWithFormat:@"%d spec words, first %@", spec, firstSpec]);
            {   // PLAIN WORDS (2026-11-27): every pedal picked in turn, its frame says the pedal's name without " circuit" and no
                // "volts at 0 dBFS"; the Tube Screamer's says "Tube Screamer" and "Input level". The control: the engine's own table
                // still files them under the real names (au/CabView.mm plainName changes the window only).
                int plainBad = 0, realNamed = 0; NSString *firstPlain = @""; BOOL tsSaid = NO;
                for (int b = 0; b < frostcab::kBoardCount; b++) {
                    [v selectPiece:b]; frost::hostcheck::cachedSnapshot(v);
                    NSArray *ws = [[v textReport] valueForKey:@"text"];
                    for (NSString *w in ws) if ([w hasSuffix:@" circuit"] || [w containsString:@"volts at 0 dBFS"]) if (!plainBad++) firstPlain = w;
                    if (&frostcab::kBoard[b].info == &tubescreamer::kInfo) { tsSaid = [ws containsObject:@"Tube Screamer"] && [ws containsObject:@"Input level"]; shot(v, [NSString stringWithFormat:@"%@-tube-screamer-picked.png", prefix]); }
                }
                for (auto &dd : table) if (strstr(dd.name.c_str(), "volts at 0 dBFS") || strstr(dd.name.c_str(), " circuit:")) realNamed++;
                check("plain words: no pedal's frame says \"circuit\" or \"volts at 0 dBFS\"; the Tube Screamer's says \"Tube Screamer\" and \"Input level\"; the engine keeps the real names (control)",
                      plainBad == 0 && tsSaid && realNamed > 10, [NSString stringWithFormat:@"%d plain-word misses %@; TS said %d; %d real names in the table", plainBad, firstPlain, tsSaid, realNamed]);
            }

            // the clicks, as a person makes them
            using frost::hostcheck::clickDrag;
            for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 0);
            setp(frostcab::kAmp, 1); setp(frostcab::kCab, 0); [v readAll]; [v selectPiece:kPieceHead];
            unsigned on0 = frostcab::slotBase(frostcab::kBoard[0].slot) + frostcab::kOnId, on1 = frostcab::slotBase(frostcab::kBoard[1].slot) + frostcab::kOnId;
            NSRect r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotAdd id:-1 nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("the empty spot on the floor puts the first pedal down (it turns on) and picks it", !NSIsEmptyRect(r) && param(u, on0) == 1 && [v selectedPiece] == 0);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotSwap id:-1 nth:1];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("the strip's right arrow swaps it for the next pedal (the first off, the second on, picked)",
                  !NSIsEmptyRect(r) && param(u, on0) == 0 && param(u, on1) == 1 && [v selectedPiece] == 1);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotTakeOff id:-1 nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("TAKE IT OFF THE BOARD turns it off and the floor is empty again", !NSIsEmptyRect(r) && param(u, on1) == 0 && [v selectedPiece] == kPieceHead);
            setp(on1, 1); [v readAll];
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotSelect id:1 nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r) - 20));
            check("a click on a pedal on the floor brings its knobs up", [v selectedPiece] == 1);
            NSRect kr = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotKnob id:frostcab::slotBase(frostcab::kBoard[1].slot) + 1 nth:0];   // its first knob
            float k0 = param(u, frostcab::slotBase(frostcab::kBoard[1].slot) + 1);
            clickDrag(v, NSMakePoint(NSMidX(kr), NSMidY(kr)), NSMakePoint(NSMidX(kr), NSMidY(kr) + 60), 4);
            check("dragging that knob down in the strip turns it down in the plugin", !NSIsEmptyRect(kr) && param(u, frostcab::slotBase(frostcab::kBoard[1].slot) + 1) < k0,
                  [NSString stringWithFormat:@"%.1f -> %.1f", k0, param(u, frostcab::slotBase(frostcab::kBoard[1].slot) + 1)]);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotSelect id:kPieceCab nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("a click on the cabinet picks the cabinet", [v selectedPiece] == kPieceCab);
            float cab0 = param(u, frostcab::kCab);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotStep id:frostcab::kCab nth:1];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("the cabinet's right arrow steps the cabinet", param(u, frostcab::kCab) == cab0 + 1, [NSString stringWithFormat:@"%.0f -> %.0f", cab0, param(u, frostcab::kCab)]);
            float amp0 = param(u, frostcab::kAmp);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotStep id:frostcab::kAmp nth:1];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("the head's right arrow steps the amp and picks the head", param(u, frostcab::kAmp) == amp0 + 1 && [v selectedPiece] == kPieceHead);
            { AUPreset p1{1, CFSTR("")}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p1, sizeof p1); }
            setp(frostcab::kAmp, 1); setp(frostcab::kCab, 0); [v readAll];
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotPreset id:-1 nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));   // the left arrow, from preset 1 to 0: the amp and cabinet preset 0 itself sets
            frostcab::Engine p0; p0.load(frostcab::presets()[0]);
            check("the preset arrow loads a preset", param(u, frostcab::kAmp) == p0.get(frostcab::kAmp) && param(u, frostcab::kCab) == p0.get(frostcab::kCab),
                  [NSString stringWithFormat:@"amp %.0f cab %.0f", param(u, frostcab::kAmp), param(u, frostcab::kCab)]);
            r = [(frost::hostcheck::cachedSnapshot(v), v) rectForKind:kHotTheme id:2 nth:0];
            click(v, NSMakePoint(NSMidX(r), NSMidY(r)));
            check("the theme words switch the wall", [v themeIndex] == 2);

            // the pictures: each wall with a preset's rig, and the pieces chosen in turn
            const char *names[] = {"hendrix", "blues", "oasis"};
            int shotPreset[] = {3, 1, 5};
            for (int t = 0; t < 3; t++) {
                AUPreset p{(SInt32)shotPreset[t], CFSTR("")};
                AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p);
                [v readAll]; [v setTheme:t]; [v selectPiece:t == 0 ? kPieceHead : t == 1 ? kPieceCab : 7];
                shot(v, [NSString stringWithFormat:@"%@-%s.png", prefix, names[t]]);
            }
            for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 1);
            setp(frostcab::kAmp, 2); setp(frostcab::kCab, 1); [v readAll]; [v setTheme:1]; [v selectPiece:8];
            shot(v, [NSString stringWithFormat:@"%@-all-pedals.png", prefix]);
            for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 0);
            {   // 2026-11-24: his Bassbreaker 15 as the head, on the Deluxe 1x12, with the two pedals added that day
                setp(frostcab::kAmp, frostcab::kAmpCount); setp(frostcab::kCab, 3);
                for (int b = 0; b < frostcab::kBoardCount; b++)
                    if (!strcmp(frostcab::kBoard[b].info.subtype, "BsMk") || !strcmp(frostcab::kBoard[b].info.subtype, "BBP9"))
                        setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 1);
                AudioUnitParameterValue out = -1;
                AudioUnitGetParameter(u, frostcab::slotBase(frostcab::kAmps[frostcab::kAmpCount - 1].slot) + 1 + bassbreaker15::pOutput,
                                      kAudioUnitScope_Global, 0, &out);
                check("the Bassbreaker 15 in the cab starts on its own Head only output", out == (float)bassbreaker15::kHeadOut,
                      [NSString stringWithFormat:@"Output %.0f", out]);
                [v readAll]; [v setTheme:0]; [v selectPiece:kPieceHead];
                shot(v, [NSString stringWithFormat:@"%@-bassbreaker.png", prefix]);
                for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 0);
            }
            {   // 2026-11-24: the "Bass: louder in the mix" preset, Bass Presence picked so its own knobs fill the bottom bar
                int pi = -1, bp = -1;
                for (size_t p = 0; p < frostcab::testRigs().size(); p++) if (!strcmp(frostcab::testRigs()[p].name, "Bass: louder in the mix")) pi = (int)p;
                for (int b = 0; b < frostcab::kBoardCount; b++) if (!strcmp(frostcab::kBoard[b].info.subtype, "BsPr")) bp = b;
                check("the Bass test rig and the Bass Presence pedal are there", pi >= 0 && bp >= 0);
                if (pi >= 0 && bp >= 0) {
                    frostcab::Engine rig; rig.load(frostcab::testRigs()[pi]);   // a test rig, not in FL's menu: set its knobs as FL would
                    for (auto &d : rig.table()) setp(d.id, rig.get(d.id));
                    AudioUnitParameterValue on = 0;
                    AudioUnitGetParameter(u, frostcab::slotBase(frostcab::kBoard[bp].slot) + frostcab::kOnId, kAudioUnitScope_Global, 0, &on);
                    check("the Bass test rig puts Bass Presence on the board", on == 1);
                    [v readAll]; [v setTheme:2]; [v selectPiece:bp];
                    shot(v, [NSString stringWithFormat:@"%@-bass-preset.png", prefix]);
                    for (int b = 0; b < frostcab::kBoardCount; b++) setp(frostcab::slotBase(frostcab::kBoard[b].slot) + frostcab::kOnId, 0);
                }
            }
            setp(frostcab::kAmp, 0); setp(frostcab::kCab, frostcab::kCabNone); [v readAll]; [v selectPiece:kPieceHead];
            shot(v, [NSString stringWithFormat:@"%@-empty.png", prefix]);
            AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
            [v display];
            check("after the plugin is freed the window knows and draws, and does not crash", [v pluginGone]);
            shot(v, [NSString stringWithFormat:@"%@-closed.png", prefix]);
        }
        printf("\n%s (%d failed)\n", fails ? "RED" : "GREEN", fails);
        return fails ? 1 : 0;
    }
}
