// hosttest: loads the BUILT FrostAcoustic.component the way a host does, plays it from MIDI, opens its window and plays the
// 3D guitar by clicking a string, and photographs the window. Nothing is played aloud: every sample stays in this process.
//   checks: it loads his recordings; a key sounds and lets go; the window's page loads three.js and the model through the
//   bundle's own scheme; a click on the A string at fret 5 plays D3 (key 50), lights it (the photograph changes where the
//   string is), and a click away from the strings plays nothing and turns the guitar instead (the control); a knob moved on
//   the page reaches the plugin; an extra's button plays its key; a mono output works; the window closes cleanly.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework WebKit -o tools/hosttest
// Run:   tools/hosttest au/build/FrostAcoustic.component <outdir for the photographs>
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include "ac_params.h"
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/web_check.h"
#include <cmath>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double SR = 48000;
static AudioUnit gU;
static WKWebView *gWeb;
static std::vector<float> gL, gR;

// render `secs` in 512-frame slices, the window ticking between them; returns the loudest sample
static double run(double secs) {
    double pk = 0;
    for (double t = 0; t < secs; t += 512 / SR) {
        size_t at = gL.size();
        if (render(gU, 512, gL, &gR)) { check(false, "render"); return -1; }
        for (size_t i = at; i < gL.size(); i++) pk = std::max(pk, (double)std::fabs(gL[i]));
        pump(512 / SR);
    }
    return pk;
}
// asking the page, waiting on it and photographing it: kit/web_check.h, with this tool's render loop as the wait
static NSString *page(NSString *expr) { return frost::webcheck::page(gWeb, expr, run); }
static bool until(NSString *expr, double secs) { return frost::webcheck::until(gWeb, expr, secs, run); }
static NSBitmapImageRep *photo(NSString *path) { return frost::webcheck::photo(gWeb, path, run); }
static int changed(NSBitmapImageRep *a, NSBitmapImageRep *b, double x, double y, double r) { return frost::webcheck::changed(gWeb, a, b, x, y, r); }
static std::string infoState() {
    AcInfo info{}; UInt32 sz = sizeof info;
    if (AudioUnitGetProperty(gU, kAcInfoProperty, kAudioUnitScope_Global, 0, &info, &sz)) return "";
    return info.json;
}
static float level(int key) {
    AcLevels lv{}; UInt32 sz = sizeof lv;
    return AudioUnitGetProperty(gU, kAcLevelsProperty, kAudioUnitScope_Global, 0, &lv, &sz) ? -1 : lv.key[key];
}
static void pointer(NSString *type, double x, double y) {
    page([NSString stringWithFormat:@"document.querySelector('#stage canvas').dispatchEvent(new PointerEvent('%@', {clientX: %g, clientY: %g, pointerId: 7, bubbles: true}))", type, x, y]);
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { printf("usage: hosttest <bundle> <outdir>\n"); return 2; }
    [NSApplication sharedApplication];
    NSString *out = @(argv[2]);
    [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
    AudioComponent c = registerBundle(argv[1], CFSTR("AcousticAUFactory"), {kAudioUnitType_MusicDevice, 'FAco', 'FrML', 0, 0}, CFSTR("Frost: Frost Acoustic (host test)"));
    check(c != nullptr, "the built bundle loads and registers");
    if (!c) return 1;
    gU = openInstrument(c, SR, 2);
    check(gU != nullptr, "opens as an instrument, stereo at 48 kHz");
    if (!gU) return 1;

    printf("sound\n");
    bool ready = false;
    for (int k = 0; k < 100 && !ready; k++) { ready = infoState().find("\"state\":\"ready\"") != std::string::npos; if (!ready) run(0.05); }
    check(ready, ("his recordings load: " + infoState().substr(0, 160)).c_str());
    double quiet = run(0.2);
    check(quiet == 0, "control: nothing sounds before a key", quiet);
    MusicDeviceMIDIEvent(gU, 0x90, 40, 90, 0);
    double pk = run(0.4); float lit = level(40);
    check(pk > 0.05 && lit > 0.01, "MIDI E2 sounds and lights its key", pk, lit);
    MusicDeviceMIDIEvent(gU, 0x80, 40, 0, 0);
    run(1.0); double after = run(0.2);
    check(after < 1e-3 && level(40) < 0.01, "let go, it is silent a second later (Release 0.35 s)", after);
    UInt32 sz = 0; Boolean w = false;
    AudioUnitGetPropertyInfo(gU, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, &w);
    check(sz / sizeof(AudioUnitParameterID) == kAcNumParams, "it shows FL its 4 knobs", sz / (double)sizeof(AudioUnitParameterID));

    printf("window\n");
    NSView *v = openWindow(gU);
    check(v != nil, "the window opens as a host opens it");
    if (!v) return 1;
    gWeb = [v performSelector:@selector(webView)];
    check(until(@"!!(window.frostAcousticState && frostAcousticState.modelOk)", 20), "the page loads three.js, the shared neck code and the model from the bundle");
    printf("  page errors: %s\n", page(@"window.__errs").UTF8String);
    check(until(@"document.getElementById('status').textContent.includes('recordings, ')", 5), ("the page says what it loaded: " + std::string(page(@"document.getElementById('status').textContent").UTF8String)).c_str());
    check([page(@"document.querySelectorAll('#extras button').length") isEqualToString:@"11"] && [page(@"document.querySelectorAll('#harmonics button').length") isEqualToString:@"7"],
          "the window has a button for each of the 11 sounds and 7 harmonics");
    run(0.3);
    NSBitmapImageRep *still = photo([out stringByAppendingPathComponent:@"window.png"]);
    check(still && still.pixelsWide > 1000, "photographed the window", still.pixelsWide);

    // play the A string at fret 5 (D3, key 50) by clicking it
    NSString *spot = page(@"frostAcousticTest.spot(1, 5)");
    NSArray *xy = [NSJSONSerialization JSONObjectWithData:[spot dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
    double x = [xy[0] doubleValue], y = [xy[1] doubleValue];
    int notesBefore = [page(@"frostAcousticState.plays") intValue];
    pointer(@"pointerdown", x, y);
    run(0.25);
    check([page(@"frostAcousticState.lastKey") isEqualToString:@"50"] && level(50) > 0.01, "a click on the A string at fret 5 plays D3 (key 50)", [page(@"frostAcousticState.lastKey") doubleValue], level(50));
    NSBitmapImageRep *ringing = photo([out stringByAppendingPathComponent:@"window-playing-D3.png"]);
    int diff = changed(still, ringing, x, y, 18);
    check(diff > 30, "the string lights where it was clicked (pixels changed by the dot and the white string)", diff);
    pointer(@"pointerup", x, y);
    run(1.2);
    check(level(50) < 0.01, "let go, it stops", level(50));
    for (NSArray *c in @[@[@5, @12, @76], @[@0, @3, @43], @[@3, @7, @62]]) {   // the high E at the painted 12th, the low E at the 3rd, G at the 7th
        NSArray *p = [NSJSONSerialization JSONObjectWithData:[page([NSString stringWithFormat:@"frostAcousticTest.spot(%@, %@)", c[0], c[1]]) dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        pointer(@"pointerdown", [p[0] doubleValue], [p[1] doubleValue]); run(0.1); int got = [page(@"frostAcousticState.lastKey") intValue];
        pointer(@"pointerup", [p[0] doubleValue], [p[1] doubleValue]); run(0.1); notesBefore++;
        check(got == [c[2] intValue], [NSString stringWithFormat:@"string %@ at fret %@ plays key %@", c[0], c[1], c[2]].UTF8String, got);
    }
    run(1.0);
    // control: a click well above the guitar plays nothing and turns it
    NSString *turnWas = page(@"frostAcousticTest.turn()");
    int plays = [page(@"frostAcousticState.plays") intValue];
    pointer(@"pointerdown", 600, 90); pointer(@"pointermove", 680, 120); pointer(@"pointerup", 680, 120);
    run(0.2);
    check([page(@"frostAcousticState.plays") intValue] == plays && plays == notesBefore + 1 && ![page(@"frostAcousticTest.turn()") isEqualToString:turnWas],
          "control: a drag away from the strings plays nothing and turns the guitar");
    page(@"document.querySelector('#stage canvas').dispatchEvent(new MouseEvent('dblclick', {bubbles: true}))");
    run(0.1);
    photo([out stringByAppendingPathComponent:@"window-turned-back.png"]);

    // a knob moved on the page reaches the plugin; an extra's button plays its key
    page(@"(()=>{const i=document.querySelector('input[data-param=\"0\"]'); i.value=-6; i.dispatchEvent(new Event('input')); return 1})()");
    run(0.2);
    float vol = 99; AudioUnitGetParameter(gU, kAcVolume, kAudioUnitScope_Global, 0, &vol);
    check(std::fabs(vol + 6) < 0.01, "VOLUME moved on the page to -6 dB reaches the plugin", vol);
    page(@"document.querySelector('#extras button[data-key=\"24\"]').dispatchEvent(new PointerEvent('pointerdown', {bubbles: true}))");
    double palm = run(0.2);
    check(palm > 0.01 && level(24) > 0.01, "the PALM E button plays its key (C1)", palm);
    photo([out stringByAppendingPathComponent:@"window-palm-E.png"]);
    page(@"document.querySelector('#extras button[data-key=\"24\"]').dispatchEvent(new PointerEvent('pointerup', {bubbles: true}))");
    run(0.6);

    // the painted frets the window plays by are the ones read off the model now: every wire found is within 0.004 of the table
    NSString *worst = page(@"(()=>{const m=frostAcousticTest.painted(), T=frostAcousticTest.table(); let w=0, n=0; for (const x of m.wires) { if (x < T.nut + 0.02 || x > T.end - 0.005) continue; w=Math.max(w, Math.min(...T.wires.map(y=>Math.abs(y-x)))); n++; } return [w, n]})()");
    NSArray *wn = [NSJSONSerialization JSONObjectWithData:[worst dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
    check([wn[0] doubleValue] < 0.004 && [wn[1] intValue] >= 18, "the frets the window plays by match the frets painted on the model (worst gap, wires found)", [wn[0] doubleValue], [wn[1] doubleValue]);
    if (getenv("FROST_ACOUSTIC_FRETS")) { page(@"(frostAcousticTest.face(0, 0), frostAcousticTest.marks(), 1)"); run(0.3); photo([out stringByAppendingPathComponent:@"window-frets.png"]); }
    // FROST_ACOUSTIC_PLAY="string,fret" (0 = low E): also photograph the window playing that spot, as
    // window-playing-s<string>-f<fret>.png (Frost Sampler's plan pictures use it). Checks nothing.
    if (const char *pf = getenv("FROST_ACOUSTIC_PLAY")) {
        int ps = 0, pfret = 0;
        if (sscanf(pf, "%d,%d", &ps, &pfret) == 2) {
            NSArray *q = [NSJSONSerialization JSONObjectWithData:[page([NSString stringWithFormat:@"frostAcousticTest.spot(%d, %d)", ps, pfret]) dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
            pointer(@"pointerdown", [q[0] doubleValue], [q[1] doubleValue]);
            run(0.25);
            photo([out stringByAppendingPathComponent:[NSString stringWithFormat:@"window-playing-s%d-f%d.png", ps, pfret]]);
            pointer(@"pointerup", [q[0] doubleValue], [q[1] doubleValue]);
            run(1.2);
        }
    }
    printf("closing\n");
    [v.window close]; pump(0.3);
    AudioUnitUninitialize(gU); AudioComponentInstanceDispose(gU); pump(0.3);
    printf("  (the window closed and the plugin was freed; a crash would have ended the run here)\n");
    AudioUnit mono = openInstrument(c, SR, 1);
    check(mono != nullptr, "it also opens with a mono output");
    if (mono) { gU = mono; ready = false;
        for (int k = 0; k < 100 && !ready; k++) { ready = infoState().find("\"state\":\"ready\"") != std::string::npos; if (!ready) pump(0.05); }
        MusicDeviceMIDIEvent(gU, 0x90, 64, 100, 0); double m = 0; std::vector<float> L;
        for (int k = 0; k < 20; k++) { render(gU, 512, L); } for (float s : L) m = std::max(m, (double)std::fabs(s));
        check(m > 0.02, "and sounds there (high E, mono)", m);
        AudioUnitUninitialize(mono); AudioComponentInstanceDispose(mono); }
    printf("\n%d ok, %d failed\n", oks(), fails());
    return fails() ? 1 : 0;
}
