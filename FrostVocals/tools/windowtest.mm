// windowtest: opens the BUILT FrostVocals.component the way a host does, sings a dry vocal through it (nothing is played
// aloud: every sample stays in this process), opens the ice-cave window and works it the way he would, and photographs it.
//   checks: the page loads three.js and both Meshy models from the bundle; no page errors; five plates; clicking a
//   station picks it (control: a click on empty floor picks nothing); dragging a knob reaches the plugin (control: its
//   neighbour does not move); a double-click on a plate switches that effect (and back); a starting point button sets the
//   plugin's knobs; the mic and the tuner's reading follow the voice; the echo window sends rings while the echo is on and
//   none while it is off; no word on the page is under 13 px; the knob row fits, and every knob word leaves room to its neighbour, in every block at its starting point and with every knob all
//   low and all high; the pane's words in the 3D scene stand 13 px or more (control: the old 38 px font, really drawn,
//   reads under); the mic and the cave are lit in every photograph (they once went black when WebGL dropped its context:
//   control, the context dropped and given back without re-baking the light goes dark, with it stays lit); the ORDER
//   strip, dragged with the mouse, reorders the blocks in the plugin (control: a click does not); the corner grip will
//   not shrink it under the size its words are 13 px at, and grows it; Frost: Tune and Frost: Vocal Double open the
//   same cave with their one station, their knobs and On reaching their own plugin.
//   The clicks, double-clicks and drags on the page are REAL mouse events (NSEvents through the web view, as a person's
//   mouse arrives), not made-up DOM events.
//   photographs: the window, each effect picked, each effect's knobs all LOW and all HIGH, the order changed, the
//   grip at its smallest and grown, and the two one-station windows.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/windowtest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework WebKit -o build/windowtest
// Run:   build/windowtest au/build/FrostVocals.component renders/in/live-vocal-dry-40s.wav <outdir>
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/wav.hpp"
#include "../../FrostSuite/kit/web_check.h"
#include <cmath>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double SR = 48000;
static AudioUnit gU;
static WKWebView *gWeb;
static Src gSrc;
static std::vector<float> gL, gR;

static double run(double secs) {
    double pk = 0;
    for (double t = 0; t < secs; t += 512 / SR) {
        size_t at = gL.size();
        if (render(gU, 512, gL, &gR)) { check(false, "render"); return -1; }
        gSrc.pos += 512;
        for (size_t i = at; i < gL.size(); i++) pk = std::max(pk, (double)std::fabs(gL[i]));
        pump(512 / SR);
    }
    return pk;
}
// asking the page, waiting on it and photographing it: kit/web_check.h, with this tool's render loop as the wait
static NSString *page(NSString *expr) { return frost::webcheck::page(gWeb, expr, run); }
static double num(NSString *expr) { return page(expr).doubleValue; }
static bool until(NSString *expr, double secs) { return frost::webcheck::until(gWeb, expr, secs, run); }
static void lit(const char *where);
static NSBitmapImageRep *photo(NSString *path) {
    NSBitmapImageRep *rep = frost::webcheck::photo(gWeb, path, run);
    if (rep && path) printf("      wrote %s\n", path.UTF8String);
    if (path) lit(path.lastPathComponent.UTF8String);
    return rep;
}
// how much of a station moves on screen: photographs 0.1 s apart, the most pixels that changed in its box over 8 pairs
// (frostVocalsTest.spotOf gives the box). A rotation number can read "moving" on a motion one pixel big (review round 3)
static int gEchoMoves = 0;
static int motion(NSString *which) {
    NSArray *b = nil; int most = 0;
    for (int k = 0; k < 8; k++) {
        NSString *j = page([NSString stringWithFormat:@"frostVocalsTest.spotOf('%@')", which]);
        b = [NSJSONSerialization JSONObjectWithData:[j dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        if (![b isKindOfClass:NSArray.class] || b.count < 3) return -1;
        if (k == 0) printf("      %s box on the page: x %.0f y %.0f half %.0f\n", which.UTF8String, [b[0] doubleValue], [b[1] doubleValue], [b[2] doubleValue]);
        NSBitmapImageRep *a = photo(nil); run(0.1); NSBitmapImageRep *c = photo(nil);
        most = std::max(most, frost::webcheck::changed(gWeb, a, c, [b[0] doubleValue], [b[1] doubleValue], [b[2] doubleValue]));
    }
    return most;
}
static float param(int id, AudioUnit u = nullptr) { float v = 0; AudioUnitGetParameter(u ? u : gU, id, kAudioUnitScope_Global, 0, &v); return v; }
// a REAL mouse: NSEvents into the web view at a page point (client px; the page is drawn 1:1 in the view's bounds)
static void mouse(NSEventType t, double x, double y, NSInteger clicks = 1) {
    NSPoint p = gWeb.isFlipped ? NSMakePoint(x, y) : NSMakePoint(x, gWeb.bounds.size.height - y);
    // the time on each event is the real clock: the kit's mouseEvent stamps 0, and WebKit then now and then let a click
    // or a drag go by unseen (one miss in five runs, 2026-11-25)
    static NSInteger n = 0;
    NSEvent *e = [NSEvent mouseEventWithType:t location:[gWeb convertPoint:p toView:nil] modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
                                windowNumber:gWeb.window.windowNumber context:nil eventNumber:++n clickCount:clicks pressure:t == NSEventTypeLeftMouseUp ? 0 : 1];
    if (t == NSEventTypeLeftMouseDown) [gWeb mouseDown:e]; else if (t == NSEventTypeLeftMouseDragged) [gWeb mouseDragged:e]; else [gWeb mouseUp:e];
    run(0.03);
}
static void realClick(double x, double y) { mouse(NSEventTypeLeftMouseDown, x, y); mouse(NSEventTypeLeftMouseUp, x, y); run(0.15); }
static void realDouble(double x, double y) { mouse(NSEventTypeLeftMouseDown, x, y, 1); mouse(NSEventTypeLeftMouseUp, x, y, 1); mouse(NSEventTypeLeftMouseDown, x, y, 2); mouse(NSEventTypeLeftMouseUp, x, y, 2); run(0.2); }
static void realDrag(double x0, double y0, double x1, double y1, int steps = 10) {
    mouse(NSEventTypeLeftMouseDown, x0, y0);
    for (int k = 1; k <= steps; k++) mouse(NSEventTypeLeftMouseDragged, x0 + (x1 - x0) * k / steps, y0 + (y1 - y0) * k / steps);
    mouse(NSEventTypeLeftMouseUp, x1, y1); run(0.2);
}
// the mic and the cave are lit (not the black mic / dull walls of a lost WebGL context): mean brightness on the canvas
static const double kMicFloor = 35, kWallFloor = 30;
static void lit(const char *where) {
    double mic = num(@"(frostVocalsTest.bright() || {mic: -1}).mic"), wall = num(@"(frostVocalsTest.bright() || {wall: -1}).wall");
    char what[300]; snprintf(what, sizeof what, "%s: the mic and the cave are lit (mic %.0f >= %.0f, wall %.0f >= %.0f)", where, mic, kMicFloor, wall, kWallFloor);
    check(mic >= kMicFloor && wall >= kWallFloor, what);
}
static void setParam(int id, float v) { AudioUnitSetParameter(gU, id, kAudioUnitScope_Global, 0, v, 0); }
static void pointer(NSString *target, NSString *type, double x, double y, int buttons = 1) {
    page([NSString stringWithFormat:@"%@.dispatchEvent(new PointerEvent('%@', {clientX: %g, clientY: %g, pointerId: 7, bubbles: true, buttons: %d}))", target, type, x, y, buttons]);
}
static void clickAt(NSString *target, double x, double y) { pointer(target, @"pointerdown", x, y); pointer(target, @"pointerup", x, y, 0); }
static NSArray *xy(NSString *expr) { NSData *d = [page(expr) dataUsingEncoding:NSUTF8StringEncoding]; id a = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil; return [a isKindOfClass:NSArray.class] ? a : nil; }
static void preset(int n) { AUPreset p{n, CFSTR("")}; AudioUnitSetProperty(gU, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p); }

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 4) { printf("usage: windowtest <bundle> <dry vocal.wav> <outdir>\n"); return 2; }
    [NSApplication sharedApplication];
    NSString *out = @(argv[3]);
    [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
    std::vector<std::vector<float>> ch; double rate = 0;
    check(frost::wav::readChannels(argv[2], ch, rate) && !ch.empty(), "the dry vocal reads");
    gSrc.x[0] = ch[0]; gSrc.x[1] = ch.size() > 1 ? ch[1] : ch[0];
    AudioComponent c = registerBundle(argv[1], CFSTR("FrostVocalsAUFactory"), {kAudioUnitType_Effect, 'FVoc', 'FrML', 0, 0}, CFSTR("Frost: Vocals (window test)"));
    check(c != nullptr, "the built bundle loads and registers");
    if (!c) return 1;
    gU = openEffect(c, SR, 2, {feed, &gSrc});
    check(gU != nullptr, "opens as an effect, stereo at 48 kHz");
    if (!gU) return 1;
    preset(1);   // Drugs hook
    check(std::fabs(param(101) - 330) < 0.5, "the Drugs hook starting point is set (Filter low cut 330 Hz)", param(101));

    printf("window\n");
    NSView *v = openWindow(gU);
    check(v != nil, "the window opens as a host opens it");
    if (!v) return 1;
    gWeb = [v performSelector:@selector(webView)];
    check(until(@"!!(window.frostVocalsState && frostVocalsState.modelOk && frostVocalsState.ready)", 40), "the page loads three.js, the mic and the arch from the bundle and gets the knob table");
    check(until(@"!!frostVocalsState.canyonPic", 10), "the echo window's canyon picture loads from the bundle (web/models/canyon.jpg)");
    NSString *errs = page(@"window.__errs");
    check([errs isEqualToString:@"[]"], ("no errors on the page: " + std::string(errs.UTF8String)).c_str());
    check(num(@"document.querySelectorAll('.plate').length") == 8, "eight plates (TUNE FILTER DOUBLE ECHO REVERB DEEP TELEPHONE COMPRESSOR)", num(@"document.querySelectorAll('.plate').length"));
    check([page(@"[...document.querySelectorAll('.plate .w')].map(e => e.textContent).join(' ')") isEqualToString:@"\"TUNE DEEP COMPRESSOR FILTER TELEPHONE DOUBLE ECHO REVERB\""], ("the plates' words: " + std::string(page(@"[...document.querySelectorAll('.plate .w')].map(e => e.textContent).join(' ')").UTF8String)).c_str());
    run(2.0);   // the voice comes in
    check(num(@"Number(document.getElementById('mIn').querySelector('i').style.width.replace('%',''))") > 20, "the IN meter follows the voice", num(@"Number(document.getElementById('mIn').querySelector('i').style.width.replace('%',''))"));
    bool sawRead = false; for (int k = 0; k < 40 && !sawRead; k++) { run(0.05); sawRead = num(@"document.getElementById('readout').textContent.length") > 0; }
    check(sawRead, ("the tuner's reading shows over the fork: " + std::string(page(@"document.getElementById('readout').textContent").UTF8String)).c_str());
    double rings0 = num(@"frostVocalsState.rings"); run(1.5); double rings1 = num(@"frostVocalsState.rings");
    check(rings1 - rings0 >= 3, "the echo window sends rings while the echo is on and the voice sings", rings1 - rings0);
    {   // the rings themselves, at window size: the window photographed with them drawn and hidden at once
        int most = 0;
        for (int k = 0; k < 10; k++) {
            NSArray *b = [NSJSONSerialization JSONObjectWithData:[page(@"frostVocalsTest.spotOf('echo')") dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
            double alive = num(@"frostVocalsTest.ringsOut()");
            NSBitmapImageRep *a = photo(nil); page(@"frostVocalsTest.showRings(false)"); NSBitmapImageRep *c = photo(nil); page(@"frostVocalsTest.showRings(true)");
            if (b.count >= 3 && alive >= 1) most = std::max(most, (int)(frost::webcheck::changed(gWeb, a, c, [b[0] doubleValue], [b[1] doubleValue], [b[2] doubleValue]) / alive));
            run(0.15);
        }
        check(most >= 1100, "the echo rings stand out of the canyon at window size: pixels each ring changes in the window, drawn vs hidden (the old thin white rings: about 700)", most);
    }
    gEchoMoves = motion(@"echo"); printf("      echo window pixels moving, ECHO on: %d\n", gEchoMoves);
    // the three new stations move with what their block is doing (the Drugs hook has the COMPRESSOR on at HIT 100)
    // the moving jaw stands at x -0.028 open (a 20 cm block of ice) and travels toward the fixed jaw as the block is squeezed
    bool squeezed = false; double jawMax = -1, jaw0 = num(@"frostVocalsTest.jaw()");
    for (int k = 0; k < 60; k++) { run(0.05); double j = num(@"frostVocalsTest.jaw()"); jawMax = std::max(jawMax, j); if (num(@"document.getElementById('squeeze').textContent.length") > 0) squeezed = true; }
    check(squeezed, ("the vise shows how many dB the voice is squeezed: " + std::string(page(@"document.getElementById('squeeze').textContent").UTF8String)).c_str());
    check(jawMax > -0.012, "the vise's moving jaw closes on the ice while the voice is squeezed (1.6 cm or more of travel)", jaw0, jawMax);
    photo([out stringByAppendingPathComponent:@"1-window-drugs-hook.png"]);
    NSString *cov = page(@"JSON.stringify(frostVocalsTest.covers())"); printf("plates over other stations: %s\n", cov.UTF8String);
    check(num(@"Math.max(0, ...frostVocalsTest.covers().map(c => c[2]))") <= 0.05, ("no plate stands over another station's object (5% of its points at most; with ECHO's plate back under its window this read 9%): " + std::string(cov.UTF8String)).c_str());
    setParam(700, 0); run(0.8);
    check(num(@"document.getElementById('squeeze').textContent.length") == 0 && num(@"frostVocalsTest.jaw()") < -0.026, "control: COMPRESSOR off, the jaw opens and the dB goes away", num(@"frostVocalsTest.jaw()"));
    setParam(700, 1);
    setParam(500, 1); setParam(501, -12); run(0.5); double lowRef = num(@"frostVocalsTest.mirror().ref"), lowGlass = num(@"frostVocalsTest.mirror().glass");
    setParam(501, 12); run(0.5); double highRef = num(@"frostVocalsTest.mirror().ref"), highGlass = num(@"frostVocalsTest.mirror().glass");
    check(lowRef < highRef - 0.3 && lowGlass < highGlass - 0.2, "the mirror: an octave down sits the voice's light lower and the glass darker than an octave up", lowRef, highRef);
    setParam(501, -5); run(0.3); photo([out stringByAppendingPathComponent:@"1b-deep-on.png"]); setParam(500, 0);
    setParam(600, 1); double shake = 0; for (int k = 0; k < 30; k++) { run(0.03); shake = std::max(shake, num(@"Math.abs(frostVocalsTest.phone())")); }
    check(shake > 0.01, "the telephone's handset rattles while TELEPHONE is on and the voice sings", shake);
    num(@"frostVocalsTest.handsetPx(true)"); run(3.0); double travel = num(@"frostVocalsTest.handsetPx(true)");
    check(travel >= 8, "the handset's far cup travels 8 px or more on screen at window size (the old 0.05 rad tilt: about 1.5)", travel);
    int phoneMoves = motion(@"phone"); printf("      handset pixels moving, TELEPHONE on: %d\n", phoneMoves);
    photo([out stringByAppendingPathComponent:@"1c-telephone-on.png"]);
    setParam(600, 0); run(0.3); double still = 0; for (int k = 0; k < 10; k++) { run(0.03); still = std::max(still, num(@"Math.abs(frostVocalsTest.phone())")); }
    check(still < 1e-6, "control: TELEPHONE off, the handset lies still", still);
    int phoneStill = motion(@"phone");
    check(phoneMoves >= 150 && phoneMoves >= 5 * std::max(phoneStill, 10), "the handset's rattle shows at window size: pixels that move in its box, on vs off", phoneMoves, phoneStill);
    preset(1); run(0.3);
    // the controls the review found untested (2026-11-25): LIVE SINGING, the footer's ON/OFF, OUTPUT, and dragging the view
    {
        auto centre = [](NSString *sel) { return xy([NSString stringWithFormat:@"(() => { const e = document.querySelector('%@'); if (!e) return null; const r = e.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()", sel]); };
        float live0 = param(9), tune0 = param(0); NSArray *c = centre(@"#live");
        if (c) realClick([c[0] doubleValue], [c[1] doubleValue]); run(0.3);
        check(param(9) != live0 && param(0) == tune0, "a click on LIVE SINGING flips the tuner's Live (and nothing else: TUNE's On stays)", live0, param(9));
        check(num(@"document.getElementById('live').classList.contains('on') ? 1 : 0") == (param(9) >= 0.5 ? 1 : 0), "LIVE SINGING's button shows what the plugin holds (white with a dot when on)");
        if (c) realClick([c[0] doubleValue], [c[1] doubleValue]); run(0.3);
        check(param(9) == live0, "a second click puts it back", param(9));
        page(@"document.querySelector('.plate[data-slot=\"3\"]').click()"); run(0.2);
        float echo0 = param(300); c = centre(@"#bOn");
        if (c) realClick([c[0] doubleValue], [c[1] doubleValue]);
        for (int w = 0; w < 20 && param(300) == echo0; w++) run(0.1);
        check(param(300) != echo0, "the footer's ON/OFF button switches the picked block (ECHO) (it did nothing to a real mouse while the panel rewrote its word 30 times a second)", echo0, param(300));
        check([page(@"document.querySelector('.plate[data-slot=\"3\"] .s').textContent") containsString:(param(300) >= 0.5 ? @"ON" : @"OFF")], "and ECHO's plate says so");
        if (c) realClick([c[0] doubleValue], [c[1] doubleValue]); run(0.3);
        check(param(300) == echo0, "a second click switches it back", param(300));
        page(@"document.querySelector('.plate[data-slot=\"0\"]').click()"); run(0.2);
        c = centre(@".plate[data-slot=\"6\"] .s");
        if (c) realClick([c[0] doubleValue], [c[1] doubleValue]); run(0.3);
        check(num(@"frostVocalsState.selected") == 6, "a real click on TELEPHONE's ON/OFF word picks TELEPHONE (that word is rewritten too)", num(@"frostVocalsState.selected"));
        page(@"document.querySelector('.plate[data-slot=\"0\"]').click()"); run(0.2);
        float out0 = param(900), ord0 = param(901); c = centre(@"#outKnob .knob svg");
        if (c) realDrag([c[0] doubleValue], [c[1] doubleValue], [c[0] doubleValue], [c[1] doubleValue] + 60);
        for (int w = 0; w < 20 && param(900) == out0; w++) run(0.1);
        check(param(900) < out0 && param(901) == ord0, "dragging OUTPUT down lowers the rack's output (and not its order)", out0, param(900));
        setParam(900, out0);
        check(num(@"document.querySelectorAll('#outKnob .knob').length") == 3 && [page(@"document.querySelectorAll('#outKnob .kl')[1].textContent") containsString:@"CLIP"] && [page(@"document.querySelectorAll('#outKnob .kl')[2].textContent") containsString:@"LIMIT"], "CLIP and LIMIT stand beside OUTPUT, in the rack's order");
        float clip0 = param(903), limB = param(902); setParam(903, 0); run(0.3); c = centre(@"#outKnob .knob:nth-child(2) svg");
        if (c) realDrag([c[0] doubleValue], [c[1] doubleValue], [c[0] doubleValue], [c[1] doubleValue] - 60);
        for (int w = 0; w < 20 && param(903) == 0; w++) run(0.1);
        check(param(903) > 0 && param(900) == out0 && param(902) == limB, "dragging CLIP up from 0 raises the rack's clip (and not its output or limit)", 0, param(903));
        // CLIP and LIMIT at 0 say OFF, not "+0.0 dB" (2026-11-26 review: "+0.0 dB" read as an amount); control: CLIP 12 says its dB
        setParam(903, 0); run(0.4); std::string cOff = page(@"document.querySelectorAll('#outKnob .kv')[1].textContent").UTF8String;
        setParam(903, 12); run(0.4); std::string c12 = page(@"document.querySelectorAll('#outKnob .kv')[1].textContent").UTF8String;
        setParam(902, 0); run(0.4); std::string lOff = page(@"document.querySelectorAll('#outKnob .kv')[2].textContent").UTF8String;
        setParam(902, limB); run(0.2);
        check(cOff == "\"OFF\"" && lOff == "\"OFF\"" && c12.find("12.0 dB") != std::string::npos, ("CLIP and LIMIT read OFF at 0 (they read " + cOff + ", " + lOff + "; control: CLIP 12 reads " + c12 + ")").c_str());
        setParam(903, clip0);
        float lim0 = param(902); setParam(902, 0); run(0.3); c = centre(@"#outKnob .knob:nth-child(3) svg");
        if (c) realDrag([c[0] doubleValue], [c[1] doubleValue], [c[0] doubleValue], [c[1] doubleValue] - 60);
        for (int w = 0; w < 20 && param(902) == 0; w++) run(0.1);
        check(param(902) > 0 && param(900) == out0, "dragging LIMIT up from 0 raises the rack's limit (and not its output)", 0, param(902));
        setParam(902, lim0);
        NSArray *v0 = xy(@"frostVocalsTest.view()"); c = centre(@"#stage canvas");
        if (c) realDrag([c[0] doubleValue] + 200, [c[1] doubleValue] - 120, [c[0] doubleValue] + 320, [c[1] doubleValue] - 120);
        run(0.3); NSArray *v1 = xy(@"frostVocalsTest.view()");
        check(v0 && v1 && fabs([v1[0] doubleValue] - [v0[0] doubleValue]) > 0.05, "dragging the cave turns the view", v0 ? [v0[0] doubleValue] : -9, v1 ? [v1[0] doubleValue] : -9);
        page(@"frostVocalsTest.look(0, 0)");
    }
    // FILM=<seconds>: the cave singing at real speed, every station that moves switched on, one photo every 1/FPS s of
    // the voice (so the frames ARE the audio's clock; FPS 30 by default); film/NNNN.png + film.wav, made into a video with ffmpeg at that rate
    if (const char *f = getenv("FILM")) {
        NSString *dir = [out stringByAppendingPathComponent:@"film"];
        [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        setParam(500, 1); setParam(501, -5); setParam(600, 1);   // DEEP and TELEPHONE on beside the hook's vise and echo
        page(@"frostVocalsTest.look(0, 0)"); run(0.5);
        double fps = getenv("FPS") ? atof(getenv("FPS")) : 30;   // 30: at 10 it looked choppy (review round 2)
        size_t at = gL.size(); int n = (int)(atof(f) * fps);
        double base = num(@"performance.now() / 1000");   // between frames the waits pump the page but render no sound
        for (int k = 0; k < n; k++) { while ((double)(gL.size() - at) < (k + 1) * SR / fps) run(256 / SR);   // whole 512 blocks, up to the frame's time
            frost::webcheck::page(gWeb, [NSString stringWithFormat:@"(window.__filmT = %.4f, 0)", base + (gL.size() - at) / SR], [](double s) { pump(s); }); pump(0.05); frost::webcheck::photo(gWeb, [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%04d.png", k]], [](double s) { pump(s); }); }
        std::vector<std::vector<float>> film = {std::vector<float>(gL.begin() + at, gL.end()), std::vector<float>(gR.begin() + at, gR.end())};
        frost::wav::writeChannels24([out stringByAppendingPathComponent:@"film.wav"].UTF8String, film, SR);
        printf("film: %d frames, %.1f s of sound\n", n, film[0].size() / SR);
        page(@"(window.__filmT = null, 0)");
        setParam(500, 0); setParam(600, 0); preset(1); run(0.3);
    }
    if (getenv("QUICK")) { printf("\n(QUICK: stopped after the first photos)\n%d ok, %d failed\n", oks(), fails()); return fails() ? 1 : 0; }

    printf("picking\n");
    NSArray *fs = xy(@"frostVocalsTest.station(1)");
    realClick([fs[0] doubleValue], [fs[1] doubleValue]);
    check(num(@"frostVocalsTest.selected()") == 1, "a real mouse click on the frosted pane picks FILTER", num(@"frostVocalsTest.selected()"));
    realClick(300, 110);   // the roof, clear of the ORDER strip: nothing there to pick
    check(num(@"frostVocalsTest.selected()") == 1, "control: a click on the roof picks nothing");
    check([page(@"document.getElementById('bWord').textContent") isEqualToString:@"\"FILTER\""], "the panel shows FILTER");
    // drag the LOW CUT knob up by 60 px
    double lo0 = param(101), hi0 = param(102);
    NSArray *kp = xy(@"frostVocalsTest.knob(101)");
    NSString *k101 = @"document.querySelector('.knob[data-id=\"101\"]')";
    (void)k101; realDrag([kp[0] doubleValue], [kp[1] doubleValue], [kp[0] doubleValue], [kp[1] doubleValue] - 60);
    check(param(101) > lo0 + 100, "dragging LOW CUT up with the mouse raises the plugin's low cut", lo0, param(101));
    check(param(102) == hi0, "control: HIGH CUT did not move", param(102));
    photo([out stringByAppendingPathComponent:@"2-filter-picked.png"]);
    {   // BOOM, BOX and HONK (2026-11-26): FILTER's knob row offers them; the pane draws BOOM as a rise over its 0 dB line
        // (canvas y 150) and HONK as a dip, read off the pane's own pixels; control: at 0 the line lies on y 150
        check(num(@"['BOOM', 'BOX', 'HONK'].every(w => [...document.querySelectorAll('#knobs .knob .kl')].some(e => e.textContent === w)) ? 1 : 0") == 1
              && [page(@"document.getElementById('more') ? document.getElementById('more').textContent : ''") containsString:@"MORE (4)"],
              ("FILTER's knob row shows BOOM, BOX and HONK and a MORE (4) for their Hz and the slope: " + std::string(page(@"[...document.querySelectorAll('#knobs .knob .kl')].map(e => e.textContent).join('|')").UTF8String)).c_str());
        // each reading waits (up to 2 s) for the pane to redraw: a fixed 0.4 s once read the old LOW CUT's slope at load 8
        // (2026-11-26); a real defect still fails, it just fails after 2 s
        setParam(101, 20); setParam(104, 0); setParam(106, 0); setParam(108, 0);
        until(@"(r => r >= 146 && r <= 154)(frostVocalsTest.paneRise(120, 300))", 2);
        double flat = num(@"frostVocalsTest.paneRise(120, 300)"), flatH = num(@"frostVocalsTest.paneRise(1650, 1850)");
        setParam(104, 9); setParam(105, 180); until([NSString stringWithFormat:@"frostVocalsTest.paneRise(120, 300) <= %f", flat - 25], 2);
        double up = num(@"frostVocalsTest.paneRise(120, 300)");
        setParam(106, -9); setParam(107, 1750); until([NSString stringWithFormat:@"frostVocalsTest.paneRise(1650, 1850) >= %f", flatH + 25], 2);
        double dip = num(@"frostVocalsTest.paneRise(1650, 1850)");   // the dip's floor, not its shoulders
        check(flat >= 146 && flat <= 154 && flatH >= 146 && flatH <= 154, "control: with the bells at 0 the pane's line lies on its 0 dB line (y 150)", flat, flatH);
        check(up <= flat - 25, "BOOM +9 at 180 Hz draws a rise over the 0 dB line on the pane (pixels)", flat, up);
        check(dip >= flatH + 25, "HONK -9 at 1750 Hz draws a dip under it", flatH, dip);
        photo([out stringByAppendingPathComponent:@"2b-filter-boom-honk.png"]);
        setParam(104, 0); setParam(106, 0); setParam(101, lo0); run(0.2);
    }

    printf("switching\n");
    NSArray *ep = xy(@"frostVocalsTest.plate(3)"); float e0 = param(300);
    NSString *pl3 = @"document.querySelector('.plate[data-slot=\"3\"]')";
    (void)pl3; realDouble([ep[0] doubleValue], [ep[1] doubleValue]);
    check(param(300) != e0, "double-clicking the ECHO plate with the mouse switches the echo", e0, param(300));
    check([page(@"document.querySelector('.plate[data-slot=\"3\"]').querySelector('.s').textContent") containsString:@"OFF"], "the ECHO plate says OFF");
    run(0.6); double r0 = num(@"frostVocalsState.rings"); run(1.5);
    check(num(@"frostVocalsState.rings") == r0, "control: no rings while the echo is off", num(@"frostVocalsState.rings") - r0);
    { int still = motion(@"echo"); check(gEchoMoves >= 300 && gEchoMoves >= 5 * std::max(still, 10), "the echo rings show at window size: pixels that move in the window, ECHO on vs off", gEchoMoves, still); }
    photo([out stringByAppendingPathComponent:@"3-echo-off.png"]);
    realDouble([ep[0] doubleValue], [ep[1] doubleValue]);
    check(param(300) == e0, "and back on");

    printf("starting points\n");
    page(@"document.querySelectorAll('#starts button')[0].click()"); run(0.3);
    check(param(300) < 0.5 && param(100) < 0.5 && param(0) > 0.5, "CLEAN TUNE from the window: only TUNE is on", param(100), param(300));
    page(@"document.querySelectorAll('#starts button')[3].click()"); run(0.3);
    check(std::fabs(param(102) - 1240) < 1, "DRUGS INTRO from the window: high cut 1240 Hz", param(102));
    check(until(@"document.querySelectorAll('#starts button')[3].classList.contains('on')", 2), "its button shows it is the one in use");
    page(@"document.querySelectorAll('#starts button')[4].click()"); run(0.3);
    check(std::fabs(param(104) - 7.5) < 0.01 && std::fabs(param(106) + 6) < 0.01 && std::fabs(param(903) - 12) < 0.01 && param(500) < 0.5 && param(400) > 0.5 && param(700) > 0.5,
          ("GAUNTLET (the Gauntlet narrator) from the window: BOOM +7.5, HONK -6, CLIP 12, REVERB and COMPRESSOR on, DEEP off (" + std::string(page(@"document.querySelectorAll('#starts button')[4].textContent").UTF8String) + ")").c_str(), param(104), param(106));
    { NSArray *r = xy(@"(() => { const b = document.querySelectorAll('#starts button')[4], p = b.parentElement.getBoundingClientRect(), q = b.getBoundingClientRect(); return [q.right - p.right, b.scrollWidth - b.clientWidth]; })()");
      check(r && [r[0] doubleValue] <= 0.5 && [r[1] doubleValue] <= 0, "its button's words fit inside the button and the row", r ? [r[0] doubleValue] : -1, r ? [r[1] doubleValue] : -1); }
    page(@"document.querySelector('.plate[data-slot=\"1\"]').click()"); run(0.4);
    photo([out stringByAppendingPathComponent:@"2c-gauntlet-narrator.png"]);

    printf("words and fit\n");
    {   // nothing on the page stands past the window's edge (2026-11-26: a fifth starting point's long word widened the top
        // row, the page grew past the window and LIMIT went out of reach; no check saw it until a drag missed)
        NSString *over = @"Math.max(...[...document.querySelectorAll('body *')].filter(e => e.offsetParent !== null).map(e => e.getBoundingClientRect().right)) - innerWidth";
        double o = num(over); check(o <= 1, "nothing on the page stands past the window's right edge (px over)", o);
        page(@"(() => { const b = document.createElement('button'); b.id = 'wideCtl'; b.textContent = 'A STARTING POINT FAR TOO LONG TO FIT'; document.getElementById('starts').appendChild(b); })()"); run(0.2);
        double oc = num(over); page(@"document.getElementById('wideCtl').remove()"); run(0.2);
        check(oc > 1, "control: a sixth, far too long starting point button does stand past the edge", oc); }
    double minFont = num(@"Math.min(...[...document.querySelectorAll('body *')].filter(e => e.childNodes.length && [...e.childNodes].some(n => n.nodeType === 3 && n.textContent.trim()) && e.offsetParent !== null).map(e => parseFloat(getComputedStyle(e).fontSize)))");
    check(minFont >= 13, "no word in the page's own text is under 13 px", minFont);
    page(@"document.querySelector('.plate[data-slot=\"1\"]').click()"); run(0.3);
    check(num(@"frostVocalsTest.paneTextPx()") >= 13, "the filter pane's reading, drawn in the 3D cave, stands 13 px or more on screen", num(@"frostVocalsTest.paneTextPx()"));
    // control: the pane drawn again with the old 38 px font, and measured the same way, reads under 13
    check(num(@"frostVocalsTest.setPaneFont(38)") == 38 && num(@"frostVocalsTest.paneTextPx()") < 13, "control: the pane redrawn with the old 38 px font reads under 13 px", num(@"frostVocalsTest.paneTextPx()"));
    check(num(@"frostVocalsTest.setPaneFont(70)") == 70 && num(@"frostVocalsTest.paneTextPx()") >= 13, "and redrawn at 70 px, 13 px or more again", num(@"frostVocalsTest.paneTextPx()"));
    for (int s : {0, 1, 2, 3, 4, 5, 6, 7}) {
        page([NSString stringWithFormat:@"frostVocalsTest.plate(%d) && document.querySelector('.plate[data-slot=\"%d\"]').click()", s, s]); run(0.15);
        double over = num(@"(() => { const b = document.getElementById('knobs'); return b.scrollHeight - b.clientHeight + Math.max(0, b.scrollWidth - b.clientWidth); })()");
        NSString *wide = page(@"frostVocalsTest.tooWide()");
        char what[400]; snprintf(what, sizeof what, "block %d: the knob row fits (%g px over) and every knob word leaves 12 px to its neighbour (too wide: %s)", s, over, wide.UTF8String);
        check(over <= 0 && [wide isEqualToString:@"[]"], what);
        snprintf(what, sizeof what, "block %d: its name (%s) fits the panel's left column", s, page(@"document.getElementById('bWord').textContent").UTF8String);
        check(num(@"frostVocalsTest.wordFits() ? 1 : 0") == 1, what, num(@"document.getElementById('bWord').scrollWidth"));
        photo([out stringByAppendingPathComponent:[NSString stringWithFormat:@"4-block%d-picked.png", s]]);
        // a block with more than five knobs shows its five main ones and a MORE button; a real click on MORE shows the rest
        double shown = num(@"document.querySelectorAll('#knobs .knob').length"), hasMore = num(@"document.getElementById('more') ? 1 : 0");
        if (s == 0 || s == 1 || s == 3 || s == 4 || s == 7) {   // FILTER (1) since BOOM, BOX and HONK (2026-11-26)
            int all = s == 0 ? 8 : s == 1 ? 9 : s == 3 ? 7 : s == 4 ? 11 : 6;
            check(shown == 5 && hasMore == 1, [NSString stringWithFormat:@"block %d: five main knobs and a MORE button (not all %d)", s, all].UTF8String, shown);
            NSArray *mb = xy(@"(() => { const r = document.getElementById('more').getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()");
            if (mb) realClick([mb[0] doubleValue], [mb[1] doubleValue]);
            double opened = num(@"document.querySelectorAll('#knobs .knob').length");
            double over2 = num(@"(() => { const b = document.getElementById('knobs'); return b.scrollHeight - b.clientHeight + Math.max(0, b.scrollWidth - b.clientWidth); })()");
            check(opened == all && over2 <= 0 && [page(@"frostVocalsTest.tooWide()") isEqualToString:@"[]"], [NSString stringWithFormat:@"block %d: a click on MORE shows all %d knobs, and they fit", s, all].UTF8String, opened);
            // each value must read with its OWN knob: the space from a top-row value down to the word under it at least 20 px,
            // and at least 3x the space from that knob's own word to its dial (2026-11-25: 2 px of row gap read ECHO's
            // FEEDBACK 45% as DRY 45%)
            NSArray *gp = xy(@"(() => { const k = [...document.querySelectorAll('#knobs .knob')], a = k[0], b = k.find((e, i) => i > 0 && Math.abs(e.getBoundingClientRect().left - a.getBoundingClientRect().left) < 2); if (!b) return null; const v = a.querySelector('.kv').getBoundingClientRect(), l = b.querySelector('.kl').getBoundingClientRect(), al = a.querySelector('.kl').getBoundingClientRect(), as = a.querySelector('svg').getBoundingClientRect(); return [l.top - v.bottom, as.top - al.bottom]; })()");
            check(gp && [gp[0] doubleValue] >= 20 && [gp[0] doubleValue] >= 3 * [gp[1] doubleValue], [NSString stringWithFormat:@"block %d open: a top-row value stands clear of the word under it (gap px, its own word-to-dial px)", s].UTF8String, gp ? [gp[0] doubleValue] : -1, gp ? [gp[1] doubleValue] : -1);
            if (s == 4 || s == 1) photo([out stringByAppendingPathComponent:[NSString stringWithFormat:@"4-block%d-more.png", s]]);   // FILTER's MORE: SLOPE and the three Hz
            mb = xy(@"(() => { const r = document.getElementById('more').getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; })()");
            if (mb) realClick([mb[0] doubleValue], [mb[1] doubleValue]);
            check(num(@"document.querySelectorAll('#knobs .knob').length") == 5, [NSString stringWithFormat:@"block %d: LESS goes back to the five", s].UTF8String);
        } else {
            check(hasMore == 0 && shown <= 5, [NSString stringWithFormat:@"control: block %d has five knobs or fewer and no MORE button", s].UTF8String, shown);
        }
    }
    double plateOverlap = num(@"(() => { const r = [...document.querySelectorAll('.plate')].map(p => p.getBoundingClientRect()); let n = 0; for (let i = 0; i < r.length; i++) for (let j = i + 1; j < r.length; j++) if (r[i].left < r[j].right && r[j].left < r[i].right && r[i].top < r[j].bottom && r[j].top < r[i].bottom) n++; return n; })()");
    check(plateOverlap == 0, "no two plates overlap", plateOverlap);

    printf("knobs low and high\n");
    const int counts[8] = {9, 3, 5, 7, 11, 3, 4, 5};
    for (int s = 0; s < 8; s++) {
        page([NSString stringWithFormat:@"document.querySelector('.plate[data-slot=\"%d\"]').click()", s]); run(0.1);
        page(@"frostVocalsTest.more(true)");   // every knob's word, the ones behind MORE too
        for (int lowHigh = 0; lowHigh < 2; lowHigh++) {
            setParam(s * 100, 1);
            for (int i = 1; i <= counts[s]; i++) {
                AudioUnitParameterInfo pi{}; UInt32 sz = sizeof pi;
                if (AudioUnitGetProperty(gU, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, s * 100 + i, &pi, &sz)) continue;
                setParam(s * 100 + i, lowHigh ? pi.maxValue : pi.minValue);
            }
            run(0.6);
            double over = num(@"(() => { const b = document.getElementById('knobs'); return b.scrollHeight - b.clientHeight + Math.max(0, b.scrollWidth - b.clientWidth); })()");
            NSString *wide = page(@"frostVocalsTest.tooWide()");
            char what[400]; snprintf(what, sizeof what, "block %d all %s: the knob row fits (%g px over) and every word leaves 12 px (too wide: %s)", s, lowHigh ? "HIGH" : "LOW", over, wide.UTF8String);
            check(over <= 0 && [wide isEqualToString:@"[]"], what);
            photo([out stringByAppendingPathComponent:[NSString stringWithFormat:@"5-block%d-%s.png", s, lowHigh ? "HIGH" : "LOW"]]);
        }
    }
    printf("order\n");
    preset(1); run(0.5);
    check([page(@"frostVocalsTest.orderWords()") isEqualToString:@"\"TUNE > DEEP > COMPRESSOR > FILTER > TELEPHONE > DOUBLE > ECHO > REVERB\""], ("the ORDER strip shows the record's order, all eight: " + std::string(page(@"frostVocalsTest.orderWords()").UTF8String)).c_str(), param(901));
    check(num(@"(() => { const r = document.getElementById('order').getBoundingClientRect(), s = document.getElementById('stage').getBoundingClientRect(); return r.left >= s.left && r.right <= s.right ? 1 : 0; })()") == 1, "the eight-block ORDER strip fits across the cave", num(@"document.getElementById('order').getBoundingClientRect().width"));
    NSArray *dc = xy(@"frostVocalsTest.chip('DOUBLE')"), *ec = xy(@"frostVocalsTest.chip('ECHO')");
    printf("      under the ECHO chip: %s\n", page([NSString stringWithFormat:@"(e => e ? e.className + ':' + e.textContent : 'nothing')(document.elementFromPoint(%f, %f)) + ' held ' + !!document.querySelector('#order .held')", [ec[0] doubleValue], [ec[1] doubleValue]]).UTF8String);
    page(@"(window.__pd = [], ['pointerdown','pointerup','click'].forEach(t => document.addEventListener(t, e => __pd.push(t + ':' + (e.target.className || e.target.tagName)), true)), 0)");
    realClick([ec[0] doubleValue], [ec[1] doubleValue]);
    printf("      events seen: %s\n", page(@"JSON.stringify(window.__pd)").UTF8String);
    bool picked = until(@"frostVocalsTest.selected() === 3", 3);
    check(param(901) == 0 && picked, "control: a click on ECHO in the strip picks ECHO and leaves the order", param(901), num(@"frostVocalsTest.selected()"));
    realDrag([ec[0] doubleValue], [ec[1] doubleValue], [dc[0] doubleValue] - 30, [dc[1] doubleValue], 14);
    NSString *ow = page(@"frostVocalsTest.orderWords()");
    check([ow isEqualToString:@"\"TUNE > DEEP > COMPRESSOR > FILTER > TELEPHONE > ECHO > DOUBLE > REVERB\""] && param(901) > 0, ("dragging ECHO in front of DOUBLE with the mouse reorders the plugin: " + std::string(ow.UTF8String)).c_str(), param(901));
    photo([out stringByAppendingPathComponent:@"7-order-echo-before-double.png"]);
    preset(1); run(0.4);
    check(param(901) == 0, "a starting point puts the record's order back", param(901));

    printf("the corner grip\n");
    NSView *grip = nil; for (NSView *s2 in v.subviews) if ([NSStringFromClass(s2.class) hasPrefix:@"FrostSizeGrip"]) grip = s2;
    check(grip != nil, "the window has its corner grip");
    NSString *prefKey = [@"windowScale." stringByAppendingString:[NSStringFromClass(v.class) stringByReplacingOccurrencesOfString:@"_3" withString:@""]];
    id savedBefore = [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.frostmilano.plugins"][prefKey];
    minFont = num(@"Math.min(...[...document.querySelectorAll('body *')].filter(e => e.childNodes.length && [...e.childNodes].some(n => n.nodeType === 3 && n.textContent.trim()) && e.offsetParent !== null).map(e => parseFloat(getComputedStyle(e).fontSize)))");
    if (grip) {
        NSPoint c0 = NSMakePoint(NSMidX(grip.bounds), NSMidY(grip.bounds));
        clickDrag(grip, c0, NSMakePoint(c0.x - 300, c0.y + (grip.isFlipped ? -190 : 190)), 1); run(0.4);
        double w = v.frame.size.width, onScreen = minFont * w / v.bounds.size.width;
        check(w >= 1199 && onScreen >= 13, "dragging the grip smaller stops at the size its smallest words are 13 pt", w, onScreen);
        photo([out stringByAppendingPathComponent:@"8-grip-smallest.png"]);
        NSPoint c1 = NSMakePoint(NSMidX(grip.bounds), NSMidY(grip.bounds));
        clickDrag(grip, c1, NSMakePoint(c1.x + 120, c1.y + (grip.isFlipped ? 76 : -76)), 1); run(0.4);
        check(v.frame.size.width > 1210, "dragging it bigger grows the window", v.frame.size.width);
        check(std::fabs(gWeb.frame.size.width - v.bounds.size.width) < 1, "grown, the cave still fills it (web view = the drawing space)", gWeb.frame.size.width, v.bounds.size.width);
        photo([out stringByAppendingPathComponent:@"9-grip-grown.png"]);
        NSPoint c2 = NSMakePoint(NSMidX(grip.bounds), NSMidY(grip.bounds));
        [grip mouseDown:mouseEvent(grip, NSEventTypeLeftMouseDown, c2, 2)]; [grip mouseUp:mouseEvent(grip, NSEventTypeLeftMouseUp, c2, 2)]; run(0.3);
        check(std::fabs(v.frame.size.width - 1200) < 1, "a double-click on the grip puts it back to its drawn size", v.frame.size.width);
    }
    // put back the size he had saved (the grip saves to his own settings)
    NSMutableDictionary *dom = [([[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.frostmilano.plugins"] ?: @{}) mutableCopy];
    if (savedBefore) dom[prefKey] = savedBefore; else [dom removeObjectForKey:prefKey];
    [[NSUserDefaults standardUserDefaults] setPersistentDomain:dom forName:@"com.frostmilano.plugins"];
    // control: forced to 900 wide (what the grip did before it had a floor), the same words would show under 13 pt
    [v setFrameSize:NSMakeSize(900, 570)]; run(0.5);
    check(minFont * v.frame.size.width / v.bounds.size.width < 13, "control: at 900 wide (no floor) the smallest words would show under 13 pt", minFont * v.frame.size.width / v.bounds.size.width);
    check(std::fabs(gWeb.frame.size.width - v.bounds.size.width) < 1 && std::fabs(gWeb.frame.size.height - v.bounds.size.height) < 1, "and the cave still fills it (web view = the drawing space)", gWeb.frame.size.width, v.bounds.size.width);
    [v setFrameSize:NSMakeSize(1200, 760)]; run(0.3);

    // last on the rack's window: if this WebKit will not give a dropped context back, only this block's photos go dark
    printf("WebGL drops its context\n");
    double micBefore = num(@"frostVocalsTest.bright().mic");
    page(@"(window.__lc = '', frostVocalsTest.loseContext(false).then(r => window.__lc = r), 0)");
    bool back1 = until(@"window.__lc === 'restored'", 10);
    check(back1, ("control: the context drops and comes back (" + std::string(page(@"String(window.__lc) + ' restores ' + frostVocalsTest.bright().restores").UTF8String) + ")").c_str());
    run(0.3); double micDark = num(@"frostVocalsTest.bright().mic");
    check(micDark < micBefore - 5, "control: given back WITHOUT baking the light again, the mic loses its reflections (dimmer, NOT black: so a dropped context is not what made round 2's black mic)", micBefore, micDark);
    page(@"(window.__lc = '', frostVocalsTest.loseContext(true).then(r => window.__lc = r), 0)");
    bool back2 = until(@"window.__lc === 'restored'", 10);
    check(back2, ("the context drops and comes back again (" + std::string(page(@"String(window.__lc) + ' restores ' + frostVocalsTest.bright().restores").UTF8String) + ")").c_str());
    run(0.3); double micBack = num(@"frostVocalsTest.bright().mic");
    check(micBack >= kMicFloor && std::fabs(micBack - micBefore) < 12, "given back as the window does it (the light baked again), the mic is lit as before", micBefore, micBack);
    lit("after the context came back");


    // the two plugins that are one block of the rack, each with the cave and its one station
    struct Solo { const char *name; OSType sub; CFStringRef factory; const char *title; const char *word; int firstKnob; const char *file; };
    for (const Solo &so : {Solo{"Frost: Tune", 'FTne', CFSTR("frosttune_PedalAUFactory"), "FROST TUNE", "TUNE", 1, "10-tune-alone.png"},
                           Solo{"Frost: Vocal Double", 'FVDb', CFSTR("vocaldouble_PedalAUFactory"), "FROST VOCAL DOUBLE", "DOUBLE", 201, "11-vocal-double-alone.png"},
                           Solo{"Frost: Deep Voice", 'FDep', CFSTR("vocaldeep_PedalAUFactory"), "FROST DEEP VOICE", "DEEP", 501, "12-deep-voice-alone.png"}}) {
        printf("%s alone\n", so.name);
        AudioComponent sc = registerBundle(argv[1], so.factory, {kAudioUnitType_Effect, so.sub, 'FrML', 0, 0}, CFStringCreateWithCString(nullptr, so.name, kCFStringEncodingUTF8));
        AudioUnit su = sc ? openEffect(sc, SR, 2, {feed, &gSrc}) : nullptr;
        check(su != nullptr, (std::string(so.name) + " opens").c_str());
        if (!su) continue;
        NSView *sv = openWindow(su);
        check(sv != nil, (std::string(so.name) + ": its window opens (it used to have none: FL's knob list)").c_str());
        if (!sv) continue;
        WKWebView *rackWeb = gWeb; AudioUnit rackU = gU; gWeb = [sv performSelector:@selector(webView)]; gU = su;
        check(until(@"!!(window.frostVocalsState && frostVocalsState.modelOk && frostVocalsState.ready)", 40), (std::string(so.name) + ": the cave loads").c_str());
        check([page(@"window.__errs") isEqualToString:@"[]"], (std::string(so.name) + ": no errors on the page").c_str());
        check([page(@"document.querySelector('.title').textContent") isEqualToString:[NSString stringWithFormat:@"\"%s\"", so.title]], (std::string(so.name) + ": its title is " + so.title).c_str());
        check(num(@"document.querySelectorAll('.plate').length") == 1 && [page(@"document.querySelector('.plate .w').textContent") isEqualToString:[NSString stringWithFormat:@"\"%s\"", so.word]], (std::string(so.name) + ": one station, its own").c_str());
        check(until(@"frostVocalsState.modelOk", 5) && [page(@"frostVocalsTest.shown()") isEqualToString:[NSString stringWithFormat:@"\"%d,4\"", so.firstKnob / 100]] ? true : [page(@"frostVocalsTest.shown()") isEqualToString:[NSString stringWithFormat:@"\"4,%d\"", so.firstKnob / 100]],
              (std::string(so.name) + ": in the cave only its own station and the corridor: " + page(@"frostVocalsTest.shown()").UTF8String).c_str());
        UInt32 lsz = 0; AudioUnitGetPropertyInfo(su, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &lsz, nullptr);
        int onId = (int)(lsz / sizeof(AudioUnitParameterID)) - 1; float on0 = param(onId), k0 = param(0), k1 = param(1);
        NSArray *pp = xy([NSString stringWithFormat:@"frostVocalsTest.plate(%d)", so.firstKnob / 100]);
        realDouble([pp[0] doubleValue], [pp[1] doubleValue]);
        check(param(onId) != on0, (std::string(so.name) + ": a double-click on its plate switches its own On").c_str(), on0, param(onId));
        realDouble([pp[0] doubleValue], [pp[1] doubleValue]);
        NSArray *kk = xy([NSString stringWithFormat:@"frostVocalsTest.knob(%d)", so.firstKnob]);
        if (kk) realDrag([kk[0] doubleValue], [kk[1] doubleValue], [kk[0] doubleValue], [kk[1] doubleValue] - 80);  // up raises it; Voices has two choices, so this also checks a short drag flips one
        for (int w = 0; w < 30 && param(0) == k0; w++) run(0.1);   // on a loaded Mac the page's set can take a moment to reach the plugin
        check(kk && param(0) != k0, (std::string(so.name) + ": dragging its first knob moves its own first knob").c_str(), k0, param(0));
        check(param(1) == k1, (std::string(so.name) + ": control: its second knob did not move").c_str(), param(1));
        double tooSmall = num(@"Math.min(...[...document.querySelectorAll('body *')].filter(e => e.childNodes.length && [...e.childNodes].some(n => n.nodeType === 3 && n.textContent.trim()) && e.offsetParent !== null).map(e => parseFloat(getComputedStyle(e).fontSize)))");
        check(tooSmall >= 13, (std::string(so.name) + ": no word under 13 px").c_str(), tooSmall);
        photo([out stringByAppendingPathComponent:@(so.file)]);
        gWeb = rackWeb; gU = rackU;
    }
    check([page(@"window.__errs") isEqualToString:@"[]"], (std::string("no errors on the rack's page at the end: ") + page(@"window.__errs").UTF8String).c_str());
    printf("\n%d ok, %d failed\n", oks(), fails());
    return fails() ? 1 : 0;
}
