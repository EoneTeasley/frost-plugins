// hosttest: loads the BUILT FrostVoiceBooth.component the way a host does, opens its window, and records a take through the
// booth's own page, the way he will in FL:
//   the window starts the booth's server (the bundle's copy of the ONE booth) on a scratch port, takes folder and sets folder,
//   with the guitar set; the page loads in the window; a name is entered; RECORD -> a known signal is rendered through the plugin
//   -> STOP; the take lands in <takes>/<name>/guitar.e2--<time>.wav holding EXACTLY the signal that was rendered (24-bit, mono,
//   48 kHz), and is marked a take (AUTO TAKE). Controls: RECORD with FL sending no sound is refused, in words; the sound passes
//   through the plugin untouched; the server it started is ours, and is stopped at the end by its own PID.
// Nothing is played aloud: the page plays nothing for this set, and the projector is off.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 -I au tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework WebKit -o tools/hosttest
// Run:   tools/hosttest au/build/FrostVoiceBooth.component <booth folder with build-guitar-samples-set.mjs> renders
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include "vb_params.h"
#include "../../FrostSuite/kit/host_check.h"
#include <netinet/in.h>
#include <signal.h>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double SR = 48000;
static Src gSrc;
static AudioUnit gU;
static std::vector<float> gOutL, gOutR, gSent;   // gSent: everything rendered, in order
static WKWebView *gWeb;

// render `secs` of `x` (silence past its end) in 512-frame slices, letting the window tick between them
static void play(const std::vector<float> &x, double secs) {
    gSrc.x[0] = x; gSrc.x[1] = x; gSrc.pos = 0;
    size_t total = (size_t)(secs * SR);
    for (size_t done = 0; done < total; done += 512) {
        size_t before = gOutL.size();
        if (render(gU, 512, gOutL, &gOutR)) { printf("FAIL  render\n"); fails()++; return; }
        for (size_t i = 0; i < 512; i++) gSent.push_back(gSrc.pos + i < x.size() ? x[gSrc.pos + i] : 0.f);
        (void)before; gSrc.pos += 512;
        pump(512 / SR);
    }
}
static id js(NSString *code) {
    __block id out = nil; __block bool done = false;
    [gWeb evaluateJavaScript:code completionHandler:^(id r, NSError *e) { out = e ? [NSString stringWithFormat:@"ERROR %@", e.localizedDescription] : r; done = true; }];
    for (int k = 0; k < 400 && !done; k++) pump(0.01);
    return out;
}
static bool waitJS(NSString *cond, double secs, bool renderMeanwhile = true) {
    for (double t = 0; t < secs; t += 0.05) {
        if ([js(cond) boolValue]) return true;
        if (renderMeanwhile) play({}, 0.05); else pump(0.05);
    }
    return false;
}
static int freePort() {
    int s = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, (sockaddr *)&a, sizeof a); socklen_t l = sizeof a; getsockname(s, (sockaddr *)&a, &l); int p = ntohs(a.sin_port); close(s); return p;
}
static void snap(NSString *path) {
    __block bool done = false;
    [gWeb takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *img, NSError *e) {
        if (img) { NSBitmapImageRep *r = [NSBitmapImageRep imageRepWithData:img.TIFFRepresentation];
                   [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path atomically:YES]; }
        done = true; }];
    for (int k = 0; k < 300 && !done; k++) pump(0.01);
}
struct Wav { int ch = 0, rate = 0, bits = 0; std::vector<float> x; };
static Wav readWav(NSString *p) {
    Wav w; NSData *d = [NSData dataWithContentsOfFile:p]; const uint8_t *b = (const uint8_t *)d.bytes;
    if (d.length < 44 || memcmp(b, "RIFF", 4)) return w;
    w.ch = b[22] | b[23] << 8; w.rate = b[24] | b[25] << 8 | b[26] << 16; w.bits = b[34];
    for (size_t i = 44; i + 2 < d.length; i += 3) { int32_t v = b[i] | b[i + 1] << 8 | b[i + 2] << 16; if (v & 0x800000) v -= 0x1000000; w.x.push_back(v / 8388607.f); }
    return w;
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 4) { printf("usage: hosttest <bundle> <booth folder> <outdir>\n"); return 2; }
    [NSApplication sharedApplication];
    NSString *out = @(argv[3]), *scratch = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"fvb-host-%d", getpid()]];
    NSString *sets = [scratch stringByAppendingPathComponent:@"sets"], *takes = [scratch stringByAppendingPathComponent:@"takes"];
    for (NSString *d in @[out, sets, takes]) [[NSFileManager defaultManager] createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
    // the guitar set, by its own builder
    NSTask *b = [NSTask new]; b.launchPath = @"/usr/local/bin/node";
    b.arguments = @[[@(argv[2]) stringByAppendingPathComponent:@"build-guitar-samples-set.mjs"], [sets stringByAppendingPathComponent:@"acoustic-guitar"]];
    b.standardOutput = [NSFileHandle fileHandleWithNullDevice]; [b launch]; [b waitUntilExit];
    check(b.terminationStatus == 0, "the guitar set is built by its builder");
    int port = freePort();
    setenv("FROST_BOOTH_PORT", [NSString stringWithFormat:@"%d", port].UTF8String, 1);
    setenv("FROST_BOOTH_SETS", sets.UTF8String, 1); setenv("FROST_BOOTH_TAKES", takes.UTF8String, 1);
    setenv("FROST_BOOTH_HOME", scratch.UTF8String, 1); setenv("FROST_BOOTH_LOG", [scratch stringByAppendingPathComponent:@"booth.log"].UTF8String, 1);
    setenv("BOOTH_PROJECTOR", "off", 1);   // never his projector

    AudioComponent c = registerBundle(argv[1], CFSTR("VoiceBoothAUFactory"), {kAudioUnitType_Effect, 'FVBo', 'FrML', 0, 0}, CFSTR("Frost: Frost Voice Booth (host test)"));
    check(c != nullptr, "the built bundle loads and registers");
    if (!c) return 1;
    gU = openEffect(c, SR, 2, {feed, &gSrc});
    check(gU != nullptr, "opens as an effect, stereo at 48 kHz");
    if (!gU) return 1;
    play({}, 0.3);   // FL sends blocks all the time, silence included
    NSView *v = openWindow(gU);
    check(v != nil && v.bounds.size.width == 1280, "its window opens, 1280 wide");
    if (!v) return 1;
    gWeb = [v valueForKey:@"webView"];
    for (int k = 0; k < 300 && [[v valueForKey:@"boothState"] isEqual:@"starting"]; k++) play({}, 0.05);
    NSString *state = [v valueForKey:@"boothState"];
    check([state isEqual:@"page"], [NSString stringWithFormat:@"the window started the booth and shows its page (%@)", state].UTF8String);
    check(waitJS(@"document.readyState==='complete'&&!!document.getElementById('ask')&&!document.getElementById('ask').hidden&&!!window.webkit?.messageHandlers?.frostBooth", 15),
          "the booth's page loads in the window and sees the plugin");
    check([js(@"document.querySelector('#sets button.on')?.textContent") isEqual:@"ACOUSTIC GUITAR SAMPLES"], "the guitar set is the one picked");
    js(@"const n=document.getElementById('name');n.value='Check FL';n.dispatchEvent(new Event('input'));document.getElementById('go').click();");
    check(waitJS(@"document.getElementById('ask').hidden", 5), "a name is entered and the booth opens");
    NSString *sit = js(@"document.getElementById('situation').textContent");
    check([sit isEqual:@"E2: Low E string, open."], [NSString stringWithFormat:@"the first line is the low E (\"%@\")", sit].UTF8String);
    snap([out stringByAppendingPathComponent:@"1-booth.png"]);

    // CONTROL: FL sending no sound -> RECORD is refused, in words
    pump(1.3);
    js(@"document.getElementById('rec').click()");
    bool refused = waitJS(@"/isn't sending/.test(document.getElementById('status').textContent)", 3, false);
    check(refused && ![js(@"recording()") boolValue], "CONTROL: with FL sending no sound, RECORD is refused and the page says why");

    // a take: RECORD, a known signal through the track, STOP
    play({}, 0.3);
    js(@"document.getElementById('rec').click()");
    check(waitJS(@"/recording/.test(document.getElementById('status').textContent)", 3), "RECORD: the page says it is recording");
    std::vector<float> sig((size_t)(1.2 * SR));
    for (size_t i = 0; i < sig.size(); i++) sig[i] = 0.4f * (float)std::sin(2 * M_PI * 82.41 * i / SR) * (float)std::exp(-1.5 * i / SR);
    size_t sigAt = gSent.size();
    play(sig, 1.25);
    snap([out stringByAppendingPathComponent:@"2-recording.png"]);
    js(@"document.getElementById('rec').click()");
    check(waitJS(@"document.getElementById('status').textContent.includes('saved')", 10), "STOP: the page says saved");
    NSString *status = js(@"document.getElementById('status').textContent");
    NSArray *mine = [[[NSFileManager defaultManager] contentsOfDirectoryAtPath:[takes stringByAppendingPathComponent:@"Check FL"] error:nil]
                     filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"SELF ENDSWITH '.wav'"]];
    NSString *f = mine.firstObject;
    check(mine.count == 1 && [f hasPrefix:@"guitar.e2--"], [NSString stringWithFormat:@"the take is in the booth's takes folder under his name and the line (%@)", f].UTF8String);
    Wav w = readWav([[takes stringByAppendingPathComponent:@"Check FL"] stringByAppendingPathComponent:f ?: @"x"]);
    check(w.ch == 1 && w.rate == 48000 && w.bits == 24, "a mono 24-bit WAV at the plugin's rate", w.ch, w.rate);
    // find the signal in the take: the take began a few blocks before it (RECORD came first)
    long at = -1; double worst = 1;
    for (size_t o = 0; o + sig.size() <= w.x.size() && o < (size_t)SR; o++) {
        if (std::fabs(w.x[o] - sig[0]) > 1e-6 || std::fabs(w.x[o + 1000] - sig[1000]) > 1e-6) continue;
        double e = 0; for (size_t i = 0; i < sig.size(); i++) e = std::max(e, (double)std::fabs(w.x[o + i] - sig[i]));
        if (e < worst) { worst = e; at = (long)o; }
    }
    check(at >= 0 && worst < 2.0 / 8388607, "it holds exactly the signal sent through the track, to 24 bits", worst, at / SR);
    {   // CONTROL: the same search for a signal that was not sent finds nothing
        std::vector<float> other(sig.size()); for (size_t i = 0; i < other.size(); i++) other[i] = 0.4f * (float)std::sin(2 * M_PI * 98.0 * i / SR);
        bool found = false;
        for (size_t o = 0; o + 1001 < w.x.size() && !found; o++) found = std::fabs(w.x[o] - other[0]) < 1e-6 && std::fabs(w.x[o + 1000] - other[1000]) < 1e-6;
        check(!found, "CONTROL: a signal that was not sent is not found in it");
    }
    NSData *marks = [NSData dataWithContentsOfFile:[takes stringByAppendingPathComponent:@".marked/Check FL.json"]];
    NSArray *m = marks ? [NSJSONSerialization JSONObjectWithData:marks options:0 error:nil] : nil;
    check([m isEqual:@[f ?: @""]] && [status isEqual:@"✓ saved"], [NSString stringWithFormat:@"AUTO TAKE marked it a take (\"%@\")", status].UTF8String);
    {   // the sound passes through untouched
        double e = 0; for (size_t i = 0; i < gSent.size() && i < gOutL.size(); i++) e = std::max(e, (double)std::fabs(gOutL[i] - gSent[i]));
        check(e == 0 && gOutL.size() == gSent.size(), "the sound comes out of the plugin exactly as it went in", e);
    }
    check(sigAt > 0, "(the signal went in after RECORD)");
    snap([out stringByAppendingPathComponent:@"3-saved.png"]);

    // the server it started is ours, by PID; stop it
    pid_t pid = [[NSString stringWithContentsOfFile:[scratch stringByAppendingPathComponent:[NSString stringWithFormat:@"server-%d.pid", port]] encoding:NSUTF8StringEncoding error:nil] intValue];
    check(pid > 0 && kill(pid, 0) == 0, "the booth's server it started is running, its PID written down", pid);
    if (pid > 0) kill(pid, SIGTERM);
    [[NSFileManager defaultManager] removeItemAtPath:scratch error:nil];
    printf("\n%d ok, %d failed\n", oks(), fails());
    return fails() ? 1 : 0;
}
