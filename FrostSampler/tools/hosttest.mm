// hosttest: loads the BUILT FrostSampler.component the way a host does (nothing is installed, FL is not involved), opens
// both faces and their windows off screen, plays his real Hagstrom take into the Mic face while its window ticks, clicks
// the window's buttons, saves into a SCRATCH sample library, and has the player face read that folder and play it.
// Nothing is played aloud (sound is proved by rendered levels); nothing is written outside the scratch library and the
// photographs folder. Photographs each state at 2x.
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -o tools/hosttest
// Run:   tools/hosttest au/build/FrostSampler.component renders
// Control: build the bundle with EXTRA=-DFS_TEXT_CONTROL (one word too long for its place) and run this on it: must FAIL.
// Control: build it with EXTRA=-DFS_POP_CONTROL (the ALL DONE pop never runs): the pop checks must FAIL.
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../au/fs_params.h"
#include "grade_hagstrom.hpp"   // where the take is
#include "../../FrostSuite/kit/host_check.h"
#include <objc/message.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <fstream>
#include <map>

using namespace frost::hostcheck;
using namespace frostsampler;
namespace fs = std::filesystem;
static const double SR = 48000;
static Src gSrc;
static std::vector<float> gTake, gOutL, gOutR;
static AudioUnit gMic;
static Recorder *gRec;

static void say(bool ok, const std::string &what) { check(ok, what.c_str()); }
static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }
static std::string str(NSString *s) { return s.UTF8String ?: ""; }
// play seconds a..b of the take into the Mic face in FL's 208-frame slices, the window ticking and the recorder's
// worker catching up as they would in real time
static void play(double a, double b) {
    const size_t i0 = (size_t)(a * SR), i1 = std::min(gTake.size(), (size_t)(b * SR));
    gSrc.x[0].assign(gTake.begin() + i0, gTake.begin() + i1); gSrc.x[1] = gSrc.x[0]; gSrc.pos = 0;
    gOutL.clear(); gOutR.clear();
    size_t sinceSettle = 0, sincePump = 0;
    while (gSrc.pos < gSrc.x[0].size()) {
        const UInt32 n = 208;
        if (render(gMic, n, gOutL, &gOutR)) { say(false, "render"); return; }
        gSrc.pos += n;
        if ((sinceSettle += n) >= (size_t)(1.0 * SR)) { gRec->settle(); sinceSettle = 0; }
        if ((sincePump += n) >= (size_t)(4.0 * SR)) { pump(1.0 / 30); sincePump = 0; }
    }
    gRec->settle();
    // seconds of sound poured in faster than real time can take the worker longer than 1.5 s to catch up (more since the
    // take went to disk, 2026-11-29): FL never stops sending, so one more block after it, or the photo says NO SOUND
    {   // (the played sound is put back after: a check compares what came out with it)
        std::vector<float> k0 = std::move(gSrc.x[0]), k1 = std::move(gSrc.x[1]), L, R; const size_t kp = gSrc.pos;
        gSrc.x[0].assign(208, 0.f); gSrc.x[1].assign(208, 0.f); gSrc.pos = 0; render(gMic, 208, L, &R);
        gSrc.x[0] = std::move(k0); gSrc.x[1] = std::move(k1); gSrc.pos = kp;
    }
    pump(0.1);
}
static Snapshot snap() { gRec->settle(); return gRec->snapshot(); }
static void press(NSView *v, CGRect r) { click(v, NSMakePoint(CGRectGetMidX(r), CGRectGetMidY(r))); pump(0.05); gRec->settle(); pump(0.05); }
static int wavs(const fs::path &dir) { int n = 0; std::error_code ec; for (auto &e : fs::recursive_directory_iterator(dir, ec)) n += e.path().extension() == ".wav"; return n; }
static double worst(NSView *v) { return ((CGFloat (*)(id, SEL))objc_msgSend)(v, @selector(worstFit)); }
static int cut(NSView *v) { return ((int (*)(id, SEL))objc_msgSend)(v, @selector(cutWords)); }
static int overlaps(NSView *v) { return ((int (*)(id, SEL))objc_msgSend)(v, @selector(overlaps)); }
// which plugin each window belongs to (every window the test opens goes through openWin below)
static std::map<void *, AudioUnit> gViewAU;
static void stampAudio(AudioUnit u);
static std::string drawnNow(NSView *v) { [v display]; return str(((NSString *(*)(id, SEL))objc_msgSend)(v, @selector(drawnWords))); }
// the window's words as drawn. FL never stops sending sound; this test sends it in bursts, and on a loaded Mac the
// window's 30-a-second read can land long after the last block, so it says NO SOUND IS COMING. When it does, FL's next
// block is sent and the window reads the recorder again, at once: a window that STILL says it is a real fault
static std::string drawn(NSView *v) {
    // the window reads the recorder now (it does that 30 times a second, but on a loaded Mac the read can land late)
    if ([v respondsToSelector:@selector(pull)]) ((void (*)(id, SEL))objc_msgSend)(v, @selector(pull));
    std::string w = drawnNow(v);
    auto it = gViewAU.find((__bridge void *)v);
    if (w.find("NO SOUND IS COMING") != std::string::npos && it != gViewAU.end() && [v respondsToSelector:@selector(pull)]) {
        stampAudio(it->second); ((void (*)(id, SEL))objc_msgSend)(v, @selector(pull)); w = drawnNow(v);
    }
    return w;
}
// every photograph of the recording window is checked for the words a host with its audio off would cause: a photo of a
// window that thinks FL is silent shows him something he will never see while recording
static std::vector<std::string> gSilentShots;
static int gLonelyHeads = 0, gHeadLooks = 0;   // list headings drawn with no row under them, over every drawing looked at
static void lookAtHeads(NSView *v) { if ([v respondsToSelector:@selector(lonelyHeads)]) { gHeadLooks++; gLonelyHeads += ((int (*)(id, SEL))objc_msgSend)(v, @selector(lonelyHeads)); } }
static void shotChecked(NSView *v, NSString *path) {
    if ([v respondsToSelector:@selector(drawnWords)] && drawn(v).find("NO SOUND IS COMING") != std::string::npos) gSilentShots.push_back(str(path.lastPathComponent));
    lookAtHeads(v);
    shot(v, path);
}
#define shot(v, p) shotChecked(v, p)
static NSArray *markOf(NSView *v) { return ((NSArray *(*)(id, SEL))objc_msgSend)(v, @selector(markInfo)); }
// the window drawn into a bitmap, as RGBA bytes (two drawings compared pixel for pixel)
static std::vector<uint8_t> pixels(NSView *v) {
    NSBitmapImageRep *rep = cachedSnapshot(v);   // FrostSuite/kit/host_check.h's photograph
    const uint8_t *b = rep.bitmapData; return std::vector<uint8_t>(b, b + rep.bytesPerRow * rep.pixelsHigh);
}
static size_t pixelsApart(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {   // how many bytes differ by more than 2
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    size_t n = 0; for (size_t i = 0; i < a.size(); i++) n += std::abs((int)a[i] - (int)b[i]) > 2; return n;
}
static double popAge(NSView *v) { return [v respondsToSelector:@selector(popAge)] ? ((double (*)(id, SEL))objc_msgSend)(v, @selector(popAge)) : -1; }
static void popAt(NSView *v, double age) { if ([v respondsToSelector:@selector(popAt:)]) ((void (*)(id, SEL, double))objc_msgSend)(v, @selector(popAt:), age); }
static CGRect leftoverButton(NSView *v, int i) { return [v respondsToSelector:@selector(leftoverButtons)] ? [((NSArray *(*)(id, SEL))objc_msgSend)(v, @selector(leftoverButtons))[i] rectValue] : CGRectZero; }
static NSView *openWin(AudioUnit u) { NSView *v = frost::hostcheck::openWindow(u); if (v) gViewAU[(__bridge void *)v] = u; return v; }
#define openWindow openWin
static Recorder *recOf(AudioUnit u) { Recorder *r = nullptr; UInt32 sz = sizeof r; AudioUnitGetProperty(u, kMicRecorderProperty, kAudioUnitScope_Global, 0, &r, &sz); return r; }
// play a signal into another Mic face (its own source), the window ticking, as play() does for the main one
// one block of digital silence through u, so its window knows FL's audio is running (a block is stamped, nothing is kept)
static void stampAudio(AudioUnit u) { std::vector<float> L, R; if (OSStatus e = render(u, 208, L, &R)) say(false, "a block of silence through the window's plugin (" + std::to_string(e) + ")"); }
static void feedInto(AudioUnit u, Src &src, Recorder *r, const std::vector<float> &sig) {
    src.x[0] = sig; src.x[1] = sig; src.pos = 0; std::vector<float> L, R; size_t since = 0;
    while (src.pos < sig.size()) {
        render(u, 208, L, &R); L.clear(); R.clear(); src.pos += 208;
        if ((since += 208) >= (size_t)SR) { r->settle(); pump(1.0 / 30); since = 0; }
    }
    r->settle(); stampAudio(u); pump(0.1);   // one more block once the worker caught up, as FL keeps sending (play() above)
}
static std::vector<float> slice(double a, double b) { return std::vector<float>(gTake.begin() + (size_t)(a * SR), gTake.begin() + std::min(gTake.size(), (size_t)(b * SR))); }
static std::string sweepWords(NSView *v) { return str(((NSString *(*)(id, SEL))objc_msgSend)(v, @selector(cutWord))) + " | " + str(((NSString *(*)(id, SEL))objc_msgSend)(v, @selector(overlapPair))); }

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { printf("usage: hosttest <bundle> <outdir>\n"); return 2; }
    [NSApplication sharedApplication];
    NSString *out = @(argv[2]);
    [[NSFileManager defaultManager] createDirectoryAtPath:out withIntermediateDirectories:YES attributes:nil error:nil];
    double rate = 0;
    if (!frost::wav::readMono(hagstrom::takePath(), gTake, rate) || rate != SR) { printf("FAIL cannot read the take at 48 kHz\n"); return 1; }

    // a scratch sample library: the plugin reads where its instruments live from the same place Frost Acoustic does
    const fs::path lib = fs::temp_directory_path() / ("frost-sampler-hosttest-" + std::to_string(getpid()));
    std::error_code ec;
    // scratch libraries a run that crashed left behind (their process is gone): this tool's own, never anything else
    for (auto &e : fs::directory_iterator(fs::temp_directory_path(), ec)) {
        const std::string n = e.path().filename().string(), pre = "frost-sampler-hosttest-";
        if (n.compare(0, pre.size(), pre) || n.find_first_not_of("0123456789", pre.size()) != std::string::npos) continue;
        const int pid = atoi(n.c_str() + pre.size());
        if (pid > 0 && pid != getpid() && kill(pid, 0) != 0 && errno == ESRCH) fs::remove_all(e.path(), ec);
    }
    fs::remove_all(lib, ec); fs::create_directories(lib / kLibraryGroup, ec);
    setenv("FROST_ACOUSTIC_SAMPLES", lib.c_str(), 1);
    const fs::path root = lib / kLibraryGroup;

    // ------------------------------------------------------------ the Mic face
    AudioComponent mc = registerBundle(argv[1], CFSTR("SamplerMicAUFactory"), {kAudioUnitType_Effect, 'FSmM', 'FrML', 0, 0}, CFSTR("Frost: Frost Sampler Mic (host test)"));
    AudioComponent pc = registerBundle(argv[1], CFSTR("SamplerAUFactory"), {kAudioUnitType_MusicDevice, 'FSmp', 'FrML', 0, 0}, CFSTR("Frost: Frost Sampler (host test)"));
    say(mc != nullptr && pc != nullptr, "the built bundle loads and registers both faces");
    if (!mc || !pc) return 1;
    gMic = openEffect(mc, SR, 2, {feed, &gSrc});
    say(gMic != nullptr, "Frost Sampler Mic opens as an effect, stereo at 48 kHz");
    if (!gMic) return 1;
    { UInt32 sz = sizeof gRec; AudioUnitGetProperty(gMic, kMicRecorderProperty, kAudioUnitScope_Global, 0, &gRec, &sz); }
    NSView *v = openWindow(gMic);
    say(v != nil && gRec && v.bounds.size.width == 1200, "its window opens, 1200 wide");
    if (!v || !gRec) return 1;
    pump(0.3);
    Snapshot s = snap();
    say(s.ready && s.listId == "guitar-34" && s.lines == 51 && s.line == 0 && s.keeping && s.instrument == "New Instrument", "it starts on the guitar's list, line 1 of 51, recording, named New Instrument");
    stampAudio(gMic); pump(0.2); [v display]; shot(v, [out stringByAppendingPathComponent:@"1-start.png"]);
    {   // the player before anything is recorded: it says so, and what to do
        AudioUnit pe = openInstrument(pc, SR, 2); NSView *pev = pe ? openWindow(pe) : nil; PlayerDoor *d0 = nullptr;
        if (pe) { UInt32 sz = sizeof d0; AudioUnitGetProperty(pe, kPlayerDoorProperty, kAudioUnitScope_Global, 0, &d0, &sz); }
        PlayerInfo i0; for (int i = 0; d0 && i < 400; i++) { i0 = d0->info(); if (has(i0.words, "Nothing is recorded yet")) break; pump(0.02); }
        if (pev) { pump(0.1); [pev display]; shot(pev, [out stringByAppendingPathComponent:@"0-player-empty.png"]); }
        int full = 0; for (int k = 0; k < 128; k++) full += i0.key[k];
        say(pev && i0.name.empty() && full == 0 && has(i0.words, "Nothing is recorded yet") && worst(pev) >= 13 && cut(pev) == 0, "the player with nothing recorded: no keys drawn full, and it says \"" + i0.words + "\"");
        if (pe) { AudioUnitUninitialize(pe); AudioComponentInstanceDispose(pe); }
    }

    // the list can be changed while nothing is counted, though FL sends sound all the time: a click steps to the banjo's,
    // then Booth Sheet's own, then back
    play(0, 0.6); const double heard = snap().seconds;
    press(v, CGRectMake(942, 8, 242, 36)); const std::string l2 = snap().listId; play(0, 0.3); stampAudio(gMic); pump(0.2); [v display]; shot(v, [out stringByAppendingPathComponent:@"2-banjo-list.png"]);
    press(v, CGRectMake(942, 8, 242, 36)); const std::string l3 = snap().listId; play(0, 0.3);
    shot(v, [out stringByAppendingPathComponent:@"3-booth-sheet-list.png"]);   // as he would see it: on its first line
    for (int i : {13, 18, 22, 24, 29}) { ((void (*)(id, SEL, int))objc_msgSend)(v, @selector(showLine:), i); [v display]; }   // the word check sees every row
    press(v, CGRectMake(942, 8, 242, 36));
    say(heard > 0 && l2 == "banjo-21" && l3 == "booth-sheet-2026-11-23" && snap().listId == "guitar-34",
        "with sound coming in (" + std::to_string(heard).substr(0, 4) + " s kept), a click on the list steps through the three lists and back to the guitar's");

    // a new name, typed into the window
    click(v, NSMakePoint(760, 26)); pump(0.05);
    NSTextField *field = nil; for (NSView *sub in v.subviews) if ([sub isKindOfClass:NSTextField.class]) field = (NSTextField *)sub;
    if (field) { field.stringValue = @"Host Test Guitar"; ((void (*)(id, SEL, id))objc_msgSend)(v, @selector(controlTextDidEndEditing:), nil); }
    pump(0.05);
    say(field != nil && snap().instrument == "Host Test Guitar", "a click on the name opens a field; the new name is kept");

    // his nine E2: counted, and it moves on by itself
    play(0, 24.5);   // four of them first: the window part-way down a line
    const int four = snap().counts[0];
    shot(v, [out stringByAppendingPathComponent:@"4-four-takes.png"]);
    play(24.5, 61);
    s = snap();
    say(four == 4 && s.counts[0] == 9 && s.line == 1 && s.dropped == 0, "his nine E2 plucks through the plugin: four counted after 24 s, nine at the end, on to line 2, no sample dropped");
    press(v, CGRectMake(942, 8, 242, 36));
    const std::string refused = str(((NSString *(*)(id, SEL))objc_msgSend)(v, @selector(note)));
    say(snap().listId == "guitar-34" && has(refused, "START OVER first"), "with plucks counted a click on the list changes nothing, and says \"" + refused + "\"");
    {   // the sound passes through untouched
        float err = 0; const size_t n = std::min(gOutL.size(), gSrc.x[0].size());
        for (size_t i = 0; i < n; i++) err = std::max(err, std::max(std::fabs(gOutL[i] - gSrc.x[0][i]), std::fabs(gOutR[i] - gSrc.x[0][i])));
        say(n > 1500000 && err == 0, "the sound comes out of the plugin exactly as it went in");
    }
    shot(v, [out stringByAppendingPathComponent:@"4b-nine-e2-then-g2.png"]);

    // line 2 wants G2: two more E2 are refused, in words on the window
    play(0, 12);
    s = snap();
    const std::string onWindow = str(((NSString *(*)(id, SEL))objc_msgSend)(v, @selector(said)));
    say(s.counts[1] == 0 && onWindow == "HEARD E2. Wanted G2: not counted.", "an E2 on the G2 line is not counted, and the window says \"" + onWindow + "\"");
    shot(v, [out stringByAppendingPathComponent:@"5-wrong-note.png"]);

    // the buttons, clicked where they are drawn
    press(v, CGRectMake(134, 707, 132, 40)); s = snap();          // UNDO TAKE: the last counted pluck was E2's ninth
    const bool undid = s.line == 0 && s.counts[0] == 8;
    press(v, CGRectMake(532, 707, 100, 40)); const int afterNext = snap().line;     // NEXT
    press(v, CGRectMake(18, 707, 104, 40)); const int afterBack = snap().line;      // BACK
    say(undid && afterNext == 1 && afterBack == 0, "UNDO TAKE takes back the ninth E2 and goes to its line; NEXT and BACK move a line");
    press(v, CGRectMake(282, 11, 168, 30)); const bool paused = snap().paused; const double held = snap().seconds;   // the RECORDING pill
    play(46, 61);
    const bool nothingKept = snap().seconds == held && snap().counts[0] == 8;
    shot(v, [out stringByAppendingPathComponent:@"6-paused.png"]);
    press(v, CGRectMake(282, 11, 168, 30));
    play(46, 61);                                                   // two more E2: the ninth again, then one on G2's line
    s = snap();
    say(paused && nothingKept && !s.paused && s.counts[0] == 9 && s.line == 1, "a click on RECORDING pauses (nothing is kept), another resumes; the ninth E2 counts again");
    click(v, NSMakePoint(120, 300)); pump(0.05);
    press(v, [v convertRect:CGRectMake(900, 64 + 16 + 50 + 30 + 46 * 4, 270, 40) toView:v]);   // a click on line 5 of the list
    const int clicked = snap().line;
    press(v, CGRectMake(18, 707, 104, 40)); press(v, CGRectMake(18, 707, 104, 40)); press(v, CGRectMake(18, 707, 104, 40));
    say(clicked == 4 && snap().line == 1, "a click on a line of the list goes to it");

    // PLAY IT: saved into the (scratch) sample library
    press(v, CGRectMake(644, 707, 100, 40));
    for (int i = 0; i < 600; i++) { s = snap(); if (s.saving >= 2) break; pump(0.02); }
    const fs::path dir = root / "Host Test Guitar";
    say(s.saving == 2 && !s.unsaved && has(s.saveWords, "Saved 9 sounds to 6 My Recordings/Host Test Guitar.") && wavs(dir) == 10 && fs::exists(dir / kMarkerFile),
        "PLAY IT: \"" + s.saveWords + "\" (" + std::to_string(wavs(dir)) + " files with the whole take)");
    pump(0.1); stampAudio(gMic); pump(0.2); [v display]; shot(v, [out stringByAppendingPathComponent:@"7-saved.png"]);

    // every line of every list drawn: no word under 13 pt, none cut, none on another
    for (const char *id : {"banjo-21", "booth-sheet-2026-11-23", "guitar-34"}) {
        Src quietSrc; AudioUnit u2 = openEffect(mc, SR, 2, {feed, &quietSrc}); NSView *w = openWindow(u2); Recorder *r2 = nullptr; UInt32 sz = sizeof r2;
        AudioUnitGetProperty(u2, kMicRecorderProperty, kAudioUnitScope_Global, 0, &r2, &sz);
        r2->chooseList(id); pump(0.1);
        std::vector<float> scratch, scratchR;   // digital silence goes in, so the window knows FL's audio is on (nothing is kept)
        NoteList l; findList(id, l);
        bool kindsOk = true; std::string kindsSaid; int diamonds = 0, fretted = 0, bodies = 0, noises = 0, pegs = 0, mutes = 0;
        std::map<std::string, bool> shotOf;   // one photograph of each kind of line
        for (int i = 0; i < l.size(); i++) {
            r2->press(Button::GoTo, i); r2->settle(); if (OSStatus e = render(u2, 208, scratch, &scratchR)) { say(false, "the sweep window's render (" + std::to_string(e) + ")"); break; } scratch.clear(); scratchR.clear(); pump(0.15);   // at least one tick of the window, so it has pulled the new line
            const std::string words = drawn(w); NSArray *mk = markOf(w); lookAtHeads(w);
            const std::string mark = str(mk[0]); const double mx = [mk[1] doubleValue], wire = [mk[2] doubleValue], gap = [mk[3] doubleValue], peg = [mk[4] doubleValue]; const int xs = mk.count > 5 ? [mk[5] intValue] : -1;   // an older bundle reports five
            const LineInfo &li = l.info[i]; const std::string sec = l.lines[i].section, cue = l.lines[i].cue, where = l.lines[i].where;
            const bool rings = li.kind == Kind::Note || li.kind == Kind::Harmonic;
            std::string bad;
            if (has(words, "ring out") != rings) bad = rings ? "no \"ring out\"" : "\"ring out\" on a sound that does not ring";
            std::string file;
            if (sec == "BODY HITS") { file = "13-body-hit"; bodies++; if (!has(words, "ON THE BODY, NOT THE STRINGS") || has(words, "MUTED STRINGS")) bad = "a body hit not called ON THE BODY"; }
            else if (li.kind == Kind::Noise) { file = "14-noise"; noises++; if (!has(words, "A NOISE, NOT A NOTE")) bad = "a noise not called one"; }
            else if (li.kind == Kind::Harmonic && mark != "none") {   // a harmonic placed on the neck (from its words or the list)
                file = "10-harmonic"; diamonds++;
                if (mark != "diamond" || std::fabs(mx - wire) > 0.5 || !has(words, "TOUCH OVER FRET")) bad = "a harmonic's mark not a diamond on the fret wire";
            }
            else if (li.kind == Kind::Muted) {   // his pick 2026-11-27: an X at the nut on each muted string (a chk: all six)
                const bool chk = !cue.compare(0, 3, "CHK"); file = chk ? "12-chk" : "11-palm-mute"; mutes++;
                if (mark != "x" || xs != (chk ? 6 : 1) || has(words, "OPEN STRING") || !has(words, chk ? "X = MUTED STRINGS" : "X = THE MUTED STRING"))
                    bad = "a muted sound without its X at the nut (" + mark + ", " + std::to_string(xs) + " Xs)";
            }
            else if (li.kind == Kind::Note && li.string >= 0 && li.fret > 0) {
                fretted++; if (mark != "ring" || std::fabs(mx - gap) > 0.5) bad = "a fretted note's ring not between the wires";
                if (std::string(id) == "guitar-34" && i == 6) file = "10b-fretted-note";
            }
            if (has(where, "short 5th string, open")) { file = "15-banjo-fifth-string"; pegs++; if (mark != "ring" || std::fabs(mx - peg) > 0.5) bad = "the short string's open ring not on its peg"; }
            if (!bad.empty()) { kindsOk = false; kindsSaid += std::string(kindsSaid.empty() ? "" : "; ") + cue + ": " + bad; }
            if (!file.empty() && !shotOf[file]) { shotOf[file] = true; shot(w, [out stringByAppendingPathComponent:@((file + ".png").c_str())]); }
        }
        const bool guitar = std::string(id) == "guitar-34", banjo = std::string(id) == "banjo-21";
        if (guitar && (diamonds < 6 || fretted < 20 || bodies != 4 || noises != 2 || mutes != 5)) { kindsOk = false; kindsSaid += "checked too few: " + std::to_string(diamonds) + " harmonics, " + std::to_string(fretted) + " fretted notes, " + std::to_string(bodies) + " body hits, " + std::to_string(noises) + " noises, " + std::to_string(mutes) + " muted sounds"; }
        if (banjo && pegs != 1) { kindsOk = false; kindsSaid += "the short string's open line not checked"; }
        say(kindsOk, std::string(id) + ": every line's words and mark fit its kind (" + std::to_string(diamonds) + " harmonics, " + std::to_string(fretted) + " fretted notes, " + std::to_string(bodies) + " body hits, " + std::to_string(noises) + " noises, " + std::to_string(mutes) + " muted sounds, " + std::to_string(pegs) + " short-string lines checked; ring out only where it rings, body hits ON THE BODY, muted strings an X at the nut, harmonics a diamond on the wire, fretted notes a ring between wires, the banjo's short string on its peg)" + (kindsSaid.empty() ? "" : ": " + kindsSaid));
        r2->press(Button::GoTo, l.size()); r2->settle(); pump(0.05); [w display];
        say(worst(w) >= 13 && cut(w) == 0 && overlaps(w) == 0, std::string(id) + ": every line drawn, no word under 13 pt (smallest " + std::to_string(worst(w)).substr(0, 5) + "), none cut, none on another (" + sweepWords(w) + ")");
        AudioUnitUninitialize(u2); AudioComponentInstanceDispose(u2);
    }
    [v display];
    say(worst(v) >= 13 && cut(v) == 0 && overlaps(v) == 0, "the session's own window, through every state above: no word under 13 pt (smallest " + std::to_string(worst(v)).substr(0, 5) + "), none cut, none on another (" + sweepWords(v) + ")");

    // a saved project brings the name and the list back
    {
        CFPropertyListRef state = nullptr; UInt32 sz = sizeof state;
        AudioUnitGetProperty(gMic, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &sz);
        AudioUnit u2 = openEffect(mc, SR, 2, {feed, &gSrc}); Recorder *r2 = nullptr; UInt32 rs = sizeof r2;
        AudioUnitGetProperty(u2, kMicRecorderProperty, kAudioUnitScope_Global, 0, &r2, &rs);
        r2->chooseList("banjo-21");
        const OSStatus e = state ? AudioUnitSetProperty(u2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state) : -1;
        const Snapshot b = r2->snapshot();
        say(e == noErr && b.instrument == "Host Test Guitar" && b.listId == "guitar-34", "a saved project brings back the instrument's name and its list");
        if (state) CFRelease(state);
        AudioUnitUninitialize(u2); AudioComponentInstanceDispose(u2);
    }

    // ------------------------------------------------------------ the player face
    AudioUnit pl = openInstrument(pc, SR, 2);
    say(pl != nullptr, "Frost Sampler opens as an instrument, stereo at 48 kHz");
    if (!pl) return 1;
    PlayerDoor *door = nullptr; { UInt32 sz = sizeof door; AudioUnitGetProperty(pl, kPlayerDoorProperty, kAudioUnitScope_Global, 0, &door, &sz); }
    NSView *pv = openWindow(pl);
    say(pv != nil && door && pv.bounds.size.width == 1000, "its window opens, 1000 wide");
    if (!pv || !door) return 1;
    PlayerInfo info; for (int i = 0; i < 400; i++) { info = door->info(); if (info.ready) break; pump(0.02); }
    say(info.ready && info.name == "Host Test Guitar" && has(info.words, "1 recorded note, 9 sounds") && info.all.size() == 1,
        "it finds the instrument the Mic face saved and reads it: \"" + info.words + "\"");
    std::vector<float> L, R;
    render(pl, 512, L, &R);
    MusicDeviceMIDIEvent(pl, 0x90, 40, 110, 0);
    L.clear(); for (int i = 0; i < 47; i++) render(pl, 512, L, &R);
    float pk = 0; for (float x : L) pk = std::max(pk, std::fabs(x));
    info = door->info();
    MusicDeviceMIDIEvent(pl, 0x80, 40, 0, 0);
    pump(0.1); [pv display]; shot(pv, [out stringByAppendingPathComponent:@"8-player-e2-sounding.png"]);   // the window ticks, so it draws what was just rendered
    L.clear(); MusicDeviceMIDIEvent(pl, 0x90, 60, 110, 0); for (int i = 0; i < 20; i++) render(pl, 512, L, &R);   // a note far from the one recording: still the nearest
    float pk2 = 0; for (float x : L) pk2 = std::max(pk2, std::fabs(x));
    MusicDeviceMIDIEvent(pl, 0x80, 60, 0, 0);
    say(pk > 0.05f && pk < 1.0f && info.level[40] > 0.01f && pk2 > 0.01f, "the E2 key makes his E2 (rendered peak " + std::to_string(pk).substr(0, 5) + ", its key lit); C4 plays the nearest recording (" + std::to_string(pk2).substr(0, 5) + ")");
    // a click on a key in the window plays it
    L.clear(); for (int i = 0; i < 200; i++) render(pl, 512, L, &R);   // let the notes die away
    const NSPoint keyE2 = NSMakePoint(24 + (1000 - 48) / 50.0 * 9.5, 280);   // E2 is the tenth white key from C1
    [pv mouseDown:mouseEvent(pv, NSEventTypeLeftMouseDown, keyE2)];
    L.clear(); for (int i = 0; i < 20; i++) render(pl, 512, L, &R);
    float pk3 = 0; for (float x : L) pk3 = std::max(pk3, std::fabs(x));
    [pv mouseUp:mouseEvent(pv, NSEventTypeLeftMouseUp, keyE2)];
    say(pk3 > 0.02f, "a click on the E2 key in its window plays it (" + std::to_string(pk3).substr(0, 5) + ")");

    // the Mic face saves again with more in it: the player reads the folder again by itself
    press(v, CGRectMake(532, 707, 100, 40));   // NEXT -> line 3 (A#2)
    play(120, 176);
    press(v, CGRectMake(644, 707, 100, 40));
    for (int i = 0; i < 600; i++) { s = snap(); if (s.saving >= 2 && has(s.saveWords, "18 sounds")) break; pump(0.02); }
    for (int i = 0; i < 400; i++) { info = door->info(); if (has(info.words, "2 recorded notes, 18 sounds")) break; render(pl, 512, L, &R); pump(0.02); }
    say(has(s.saveWords, "Saved 18 sounds") && has(info.words, "2 recorded notes, 18 sounds"), "after nine A#2 and PLAY IT again the player has read the folder again: \"" + info.words + "\"");
    L.clear(); for (int i = 0; i < 300; i++) render(pl, 512, L, &R);   // every note died away: the keys at rest
    pump(0.1); [pv display]; shot(pv, [out stringByAppendingPathComponent:@"9-player.png"]);
    {   // a dot on exactly the keys that ARE recordings: E2 and A#2
        info = door->info(); std::string dots; int n = 0;
        for (int k = 0; k < 128; k++) if (info.recorded[k]) { n++; dots += (dots.empty() ? "" : ", ") + std::to_string(k); }
        say(n == 2 && info.recorded[40] && info.recorded[46], "the player puts a dot on the recorded keys only: " + std::to_string(n) + " (" + dots + "; E2 is 40, A#2 46)");
    }
    {   // the keys drawn full are the keys that make a sound, no more
        info = door->info(); int full = 0; for (int k = 24; k <= 108; k++) full += info.key[k];
        say(info.keysWithSound == full && full == 60 && info.extras.empty() && info.harmonics.empty() && info.extrasLast < 0 && info.harmonicsLast < 0,
            "the player draws " + std::to_string(full) + " keys full and says " + std::to_string(info.keysWithSound) + " play: nothing unrecorded is drawn or named (" + std::to_string(info.extras.size()) + " extras, " + std::to_string(info.harmonics.size()) + " harmonics named)");
    }
    say(worst(pv) >= 13 && cut(pv) == 0 && overlaps(pv) == 0, "the player's window: no word under 13 pt (smallest " + std::to_string(worst(pv)).substr(0, 5) + "), none cut, none on another (" + sweepWords(pv) + ")");

    {   // a body hit and harmonics recorded too: the player draws and names them, each with a dot
        NoteList g; findList("guitar-34", g); int kick = -1, h5 = -1;
        for (int i = 0; i < g.size(); i++) { if (g.info[i].name == "Kick") kick = i; if (g.info[i].name == "Harmonic E5") h5 = i; }
        gRec->press(Button::GoTo, kick); gRec->settle(); play(766.5, 772);   // 769.48 s does not clip
        gRec->press(Button::GoTo, h5); gRec->settle(); play(946, 966);       // his four E5 harmonics
        const int kicks = snap().counts[kick], harms = snap().counts[h5];
        press(v, CGRectMake(644, 707, 100, 40));
        for (int i = 0; i < 600; i++) { s = snap(); if (s.saving >= 2) break; pump(0.02); }
        for (int i = 0; i < 400; i++) { info = door->info(); if (!info.extras.empty() && !info.harmonics.empty()) break; render(pl, 512, L, &R); pump(0.02); }
        L.clear(); for (int i = 0; i < 300; i++) render(pl, 512, L, &R);
        pump(0.1); [pv display]; shot(pv, [out stringByAppendingPathComponent:@"9b-player-extras.png"]);
        int dots = 0; for (int k = 0; k < 128; k++) dots += info.recorded[k];
        say(kicks >= 1 && harms >= 3 && info.extras.size() == 1 && info.harmonics.size() == 1 && has(info.extras[0], "KICK") && dots == 4 && worst(pv) >= 13 && cut(pv) == 0 && overlaps(pv) == 0,
            "a kick and " + std::to_string(harms) + " E5 harmonics saved: the player names \"" + (info.extras.empty() ? "" : info.extras[0]) + "\" and \"" + (info.harmonics.empty() ? "" : info.harmonics[0]) + "\", " + std::to_string(dots) + " dots");
        gRec->press(Button::GoTo, 3); gRec->settle();   // back on line 4 (C#3), where the next check starts
    }
    const int filesBefore = wavs(dir);
    // taking the Mic face off the track with plucks no save holds: they are saved, not lost
    press(v, CGRectMake(532, 707, 100, 40));   // NEXT: from line 4 (C#3) on to line 5 (E3, the low E string's 12th fret)
    play(277, 300);
    const int unsavedE3 = snap().counts[4]; const bool wasUnsaved = snap().unsaved;
    AudioUnitUninitialize(gMic); AudioComponentInstanceDispose(gMic); pump(0.2);
    say(wasUnsaved && unsavedE3 >= 3 && fs::exists(dir / "1 Notes" / "E3") && wavs(dir) == filesBefore + unsavedE3,
        "the plugin taken off the track with " + std::to_string(unsavedE3) + " plucks not saved yet: they are saved on the way out (" + std::to_string(wavs(dir)) + " files)");
    AudioUnitUninitialize(pl); AudioComponentInstanceDispose(pl);
    pump(0.3);

    // ------------------------------------------------------------ the window's other states, each photographed
    {
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); NSView *w = openWindow(u); Recorder *r = recOf(u);
        // TOO LOUD: a sine at -1 dBFS
        std::vector<float> sine((size_t)(0.6 * SR)); for (size_t i = 0; i < sine.size(); i++) sine[i] = 0.89f * std::sin(2 * M_PI * 220 * i / SR);
        feedInto(u, src, r, sine); pump(0.05);
        const std::string loud = drawn(w); shot(w, [out stringByAppendingPathComponent:@"16-too-loud.png"]);
        say(has(loud, "TOO LOUD: turn the mic down"), "a mic past the line: the meter says TOO LOUD: turn the mic down");
        // a click on the name opens a field (photographed open), and a name of a folder it did not make is refused at once
        fs::create_directories(root / "Not Ours", ec); { std::ofstream(root / "Not Ours" / "mine.wav") << "x"; }
        click(w, NSMakePoint(760, 26)); pump(0.05); [w display]; stampAudio(u); pump(0.2); [w display]; shot(w, [out stringByAppendingPathComponent:@"19-rename-open.png"]);
        NSTextField *f = nil; for (NSView *sub in w.subviews) if ([sub isKindOfClass:NSTextField.class]) f = (NSTextField *)sub;
        if (f) { f.stringValue = @"Not Ours"; ((void (*)(id, SEL, id))objc_msgSend)(w, @selector(controlTextDidEndEditing:), nil); }
        r->settle(); pump(0.1);
        stampAudio(u); pump(0.2); const std::string refusedName = drawn(w); shot(w, [out stringByAppendingPathComponent:@"20-name-refused.png"]);   // the words of the photographed state
        say(f && has(refusedName, "did not make"), "a click on the name opens a field; a folder Frost Sampler did not make is refused on the window at once");
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    }
    {   // FULL: a take at its most (3 s here through FROST_SAMPLER_MOST_SECONDS; 60 minutes in FL)
        setenv("FROST_SAMPLER_MOST_SECONDS", "3", 1);
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); unsetenv("FROST_SAMPLER_MOST_SECONDS");
        NSView *w = openWindow(u); Recorder *r = recOf(u); r->rename("Full Test");
        feedInto(u, src, r, slice(0, 8)); pump(0.1);
        const std::string fullWords = drawn(w); shot(w, [out stringByAppendingPathComponent:@"17-full.png"]);
        say(r->snapshot().full && has(fullWords, "FULL") && !has(fullWords, "DISK FULL") && has(fullWords, "3 seconds are held, the most one take keeps"), "a take at its most: the pill says FULL, the window says \"3 seconds are held, the most one take keeps\" and to PLAY IT, then START OVER");
        // RATE CHANGED: FL changes its sample rate with a take in memory
        AudioUnitUninitialize(u);
        AudioStreamBasicDescription f441 = floatFormat(44100, 2);
        AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f441, sizeof f441);
        AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f441, sizeof f441);
        AudioUnitInitialize(u); r->settle(); pump(0.1);
        const std::string rateWords = drawn(w); stampAudio(u); pump(0.2); [w display]; shot(w, [out stringByAppendingPathComponent:@"18-rate-changed.png"]);
        say(r->snapshot().rateChanged && has(rateWords, "RATE CHANGED") && has(rateWords, "FL changed its sample rate, so nothing new is kept") && !has(rateWords, "are held, the most"), "FL changing its sample rate with a take in memory: the pill says RATE CHANGED and the window says why, in place of the FULL words");
        r->press(Button::StartOver); r->settle();   // nothing to save on the way out
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    }
    {   // ALL DONE: a name whose folder already holds every pluck of the banjo's list
        NoteList b; findList("banjo-21", b);
        const fs::path fd = root / "Done Banjo"; fs::create_directories(fd, ec);
        std::ofstream mk(fd / kMarkerFile); mk << "list: banjo-21\ninstrument: " << b.instrument << "\nfiles:\n";
        for (int i = 0; i < b.size(); i++) for (int t = 1; t <= b.lines[i].takes; t++) {
            char n[16]; snprintf(n, sizeof n, "%02d", t); const std::string file = linePrefix(b, i) + n + ".wav";
            fs::create_directories((fd / file).parent_path(), ec); std::ofstream(fd / file) << "x"; mk << "earlier\t" << file << "\n";
        }
        mk.close();
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); NSView *w = openWindow(u); Recorder *r = recOf(u);
        r->chooseList("banjo-21"); r->rename("Done Banjo"); r->settle(); pump(0.1);
        stampAudio(u); pump(0.2); const std::string doneWords = drawn(w); shot(w, [out stringByAppendingPathComponent:@"21-all-done.png"]);
        const std::string finish = str(markOf(w)[0]);
        say(popAge(w) < 0, "a project opening on a list that is already done does not pop: the pop is for finishing it, here (popAge " + std::to_string(popAge(w)) + ")");
        say(has(doneWords, "ALL DONE") && has(doneWords, "All 189 plucks are saved in its folder") && has(doneWords, "DONE BANJO") && finish == "finish" && !has(doneWords, "carries on"),
            "a name whose folder holds the whole list: the big finish (" + finish + ") in place of the neck, ALL DONE with the instrument's name, all 189 plucks saved, and no \"carries on\" note under it");
        const Snapshot ds = r->snapshot();
        say(!ds.keeping && has(doneWords, "NOT RECORDING"), std::string("nothing owed and nothing played: the pill says NOT RECORDING beside ALL DONE, and it is not keeping sound (keeping ") + (ds.keeping ? "yes" : "no") + ")");
        // the finish must still answer every click (round 2 of the review: it swallowed them)
        auto clickBtn = [&](CGFloat x) { click(w, NSMakePoint(x, 727)); pump(0.05); r->settle(); pump(0.05); return drawn(w); };
        const std::string once = clickBtn(824);    // START OVER, once
        const std::string playSaved = clickBtn(694);   // PLAY IT with everything saved
        const std::string plusPast = clickBtn(330);    // +1 TAKE past the last line
        const std::string undoNone = clickBtn(200);    // UNDO TAKE with nothing counted this sitting
        click(w, NSMakePoint(366, 26)); pump(0.05); r->settle(); pump(0.05); const std::string pillSaid = drawn(w);   // the NOT RECORDING pill
        auto dead = [&](Button b) { return [w respondsToSelector:@selector(deadButton:)] && ((bool (*)(id, SEL, Button))objc_msgSend)(w, @selector(deadButton:), b); };
        say(has(once, "Click START OVER twice") && has(playSaved, "Everything is saved already") && has(plusPast, "there is no line for that") && has(undoNone, "Nothing to take back") && has(pillSaid, "Click a line, then REDO LINE") && !has(doneWords, "MIC LEVEL") && has(doneWords, "nothing left to record")
            && dead(Button::PlusTake) && dead(Button::RedoLine) && dead(Button::Next) && dead(Button::Save) && dead(Button::Undo) && !dead(Button::Back) && !dead(Button::StartOver),
            "on the finish every click still answers (START OVER once, PLAY IT, +1 TAKE, UNDO TAKE, the pill: click a line, then REDO LINE), +1 TAKE, REDO LINE, NEXT, UNDO TAKE and PLAY IT are drawn dark, and no mic meter floats under ALL DONE");
        r->press(Button::GoTo, 11); r->settle(); stampAudio(u); pump(0.05); const std::string full = drawn(w);
        shot(w, [out stringByAppendingPathComponent:@"21e-full-line-clicked.png"]);
        auto deadB = [&](Button b) { return [w respondsToSelector:@selector(deadButton:)] && ((bool (*)(id, SEL, Button))objc_msgSend)(w, @selector(deadButton:), b); };
        const bool fullOk = has(full, "THIS LINE IS DONE") && !has(full, "NOW PLAY") && deadB(Button::PlusTake) && !deadB(Button::RedoLine) && has(full, "Line 12 has its 9 plucks. REDO LINE records it again") && !has(full, "take 9 of 9") && !has(full, "take\u00A09\u00A0of\u00A09") && !r->snapshot().keeping;
        click(w, NSMakePoint(457, 727)); pump(0.05); r->settle(); pump(0.05);
        const Snapshot rs = r->snapshot();
        say(fullOk && rs.keeping && rs.line == 11, std::string("a full line clicked on the finish says it has its plucks and REDO LINE records it again (no \"take 9 of 9\"); REDO LINE then listens again (keeping ") + (rs.keeping ? "yes" : "no") + ")");
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    }
    // a folder holding only lines 1-3 of 21, stepped past the last line: THE END and how many lines are owed, never ALL DONE
    auto fakeFolder = [&](const char *name, const NoteList &l, int fromLine, int toLine) {
        const fs::path fd = root / name; fs::create_directories(fd, ec);
        std::ofstream mk(fd / kMarkerFile); mk << "list: " << l.id << "\ninstrument: " << l.instrument << "\nfiles:\n";
        for (int i = fromLine; i < toLine; i++) for (int t = 1; t <= l.lines[i].takes; t++) {
            char n[16]; snprintf(n, sizeof n, "%02d", t); const std::string file = linePrefix(l, i) + n + ".wav";
            fs::create_directories((fd / file).parent_path(), ec); std::ofstream(fd / file) << "x"; mk << "earlier\t" << file << "\n";
        }
    };
    {
        NoteList b; findList("banjo-21", b); fakeFolder("Half Banjo", b, 0, 3);
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); NSView *w = openWindow(u); Recorder *r = recOf(u);
        r->chooseList("banjo-21"); r->rename("Half Banjo"); r->settle(); r->press(Button::GoTo, b.size()); r->settle(); pump(0.1);
        stampAudio(u); pump(0.2); const std::string words = drawn(w); const std::string mk = str(markOf(w)[0]);
        shot(w, [out stringByAppendingPathComponent:@"21d-past-end-lines-owed.png"]);
        say(mk != "finish" && !has(words, "ALL DONE") && has(words, "18 LINES") && has(words, "LEFT") && !has(words, "THE END") && has(words, "3 of 21 done") && has(words, "WHAT NOW") && !has(words, "NOW PLAY") && has(words, "NEXT goes to the first: line 4,"),
            "a folder with 3 of 21 lines, stepped past the last line: WHAT NOW, 18 LINES LEFT, the list header \"3 of 21 done\" and which line NEXT goes to, no ALL DONE or THE END (" + mk + ")");
        click(w, NSMakePoint(582, 727)); pump(0.05); r->settle(); pump(0.05);
        say(r->snapshot().line == 3, "NEXT on THE END goes to the first line still owed (line " + std::to_string(r->snapshot().line + 1) + ")");
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    }
    // the finish he really sees: a guitar folder holding every line but E2; his nine E2 played in; then PLAY IT
    {
        NoteList g; findList("guitar-34", g); fakeFolder("Nearly Guitar", g, 1, g.size());
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); NSView *w = openWindow(u); Recorder *r = recOf(u);
        r->chooseList("guitar-34"); r->rename("Nearly Guitar"); r->settle(); pump(0.1);
        feedInto(u, src, r, slice(0, 61));
        feedInto(u, src, r, std::vector<float>((size_t)(12 * SR), 0.f));   // 12 s of nothing: the last E2 has rung out
        Snapshot sn = r->snapshot(); stampAudio(u); pump(0.2);
        const double began = popAge(w);
        say(began >= 0, "his last E2 finishing the list in this window pops ALL DONE (it began " + std::to_string(began) + " s ago)");
        {   // the pop, frame by frame at 30 a second (the film), then its end against the still finish
            NSString *pd = [out stringByAppendingPathComponent:@"pop"]; [[NSFileManager defaultManager] createDirectoryAtPath:pd withIntermediateDirectories:YES attributes:nil error:nil];
            for (int f = 0; f <= 30; f++) { popAt(w, f / 30.0); [w display]; NSString *fp = [pd stringByAppendingPathComponent:[NSString stringWithFormat:@"pop-%02d.png", f]]; shot(w, fp); }
            popAt(w, 0.25); const std::vector<uint8_t> mid = pixels(w);
            popAt(w, 0.9 - 1e-4); const std::vector<uint8_t> nearEnd = pixels(w);
            popAt(w, 30); const std::vector<uint8_t> still = pixels(w);
            const size_t midApart = pixelsApart(mid, still), endApart = pixelsApart(nearEnd, still);
            say(midApart > 20000 && endApart < 2000, "a quarter second in, the pop is a different picture (" + std::to_string(midApart) + " bytes apart); at its end it is the still finish (" + std::to_string(endApart) + " apart)");
        }
        const std::string before = drawn(w); const std::string mk1 = str(markOf(w)[0]);
        const CGRect big = ([w respondsToSelector:@selector(bigPlay)] ? ((CGRect (*)(id, SEL))objc_msgSend)(w, @selector(bigPlay)) : CGRectZero);
        shot(w, [out stringByAppendingPathComponent:@"21b-finished-not-saved.png"]);
        say(sn.unsaved && sn.plucksCounted == 9 && mk1 == "finish" && has(before, "9 new plucks recorded, not saved yet") && !CGRectIsEmpty(big) && has(before, "NEARLY GUITAR"),
            "his nine E2 finishing a list whose other 50 lines are in the folder: the big finish, \"9 new plucks recorded, not saved yet\" and its own PLAY IT (" + mk1 + ", " + std::to_string(sn.plucksCounted) + " counted)");
        say(!sn.keeping && has(before, "NOT RECORDING"), std::string("the last pluck rung out with nothing owed: NOT RECORDING beside ALL DONE (keeping ") + (sn.keeping ? "yes" : "no") + ")");
        click(w, NSMakePoint(CGRectGetMidX(big), CGRectGetMidY(big))); pump(0.05); r->settle(); pump(0.1); sn = r->snapshot(); stampAudio(u); pump(0.2);
        const std::string after = drawn(w); const std::string mk2 = str(markOf(w)[0]);
        const CGRect bigAfter = ([w respondsToSelector:@selector(bigPlay)] ? ((CGRect (*)(id, SEL))objc_msgSend)(w, @selector(bigPlay)) : CGRectZero);
        shot(w, [out stringByAppendingPathComponent:@"21c-finished-saved.png"]);
        say(!sn.unsaved && sn.saving == 2 && mk2 == "finish" && has(after, "All 358 plucks are saved in its folder") && !has(after, "not saved yet") && CGRectIsEmpty(bigAfter),
            "a click on the finish's own PLAY IT saves: still the big finish, \"All 358 plucks are saved in its folder\", its PLAY IT gone (saving " + std::to_string(sn.saving) + ")");
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
    }
    // FOUND: A TAKE FL LOST. A take left on the disk by a Mic whose host died (made here, its lock let go), then a new Mic
    {
        const fs::path takes = root / kTakesInProgress; std::string why;
        auto leaveOne = [&](const char *name, double secs) {
            TakeStore t; if (!t.attach(takes.string(), SR, &why)) { say(false, "a take file for the left-over: " + why); return; }
            t.label(name, "2026-11-29 22.10", "banjo-21"); const std::vector<float> x = slice(0, secs); t.append(x.data(), x.size()); t.keepOnClose(true);
        };
        leaveOne("Left Banjo", 20);
        Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); NSView *w = openWindow(u); Recorder *r = recOf(u);
        r->settle(); stampAudio(u); pump(0.2);
        const std::string words = drawn(w); const std::string mk = str(markOf(w)[0]); const CGRect keep = leftoverButton(w, 0), notNow = leftoverButton(w, 1);
        shot(w, [out stringByAppendingPathComponent:@"30-leftover.png"]);
        say(cut(w) == 0 && overlaps(w) == 0 && worst(w) >= 13, "the left-over card: no word cut, none on another, none under 13 pt (smallest " + std::to_string(worst(w)) + ", " + sweepWords(w) + ")");
        say(mk == "leftover" && has(words, "FOUND: A TAKE FL LOST") && has(words, "\"Left Banjo\"") && has(words, "20 seconds of sound") && has(words, "KEEP IT") && has(words, "NOT NOW") && !CGRectIsEmpty(keep) && !CGRectIsEmpty(notNow),
            "a new Mic finds the take FL lost and says so in words: what it was, how long, and KEEP IT / NOT NOW (" + mk + ")");
        click(w, NSMakePoint(CGRectGetMidX(keep), CGRectGetMidY(keep))); pump(0.05); r->settle(); r->settle(); pump(0.05);
        const std::string kept = drawn(w); const CGRect ok = leftoverButton(w, 1);
        say(cut(w) == 0 && overlaps(w) == 0 && worst(w) >= 13, "the KEPT card: no word cut, none on another, none under 13 pt (smallest " + std::to_string(worst(w)) + ", " + sweepWords(w) + ")");
        shot(w, [out stringByAppendingPathComponent:@"31-leftover-kept.png"]);
        std::vector<fs::path> wavsKept; for (auto &e : fs::directory_iterator(root / kRecoveredTakes, ec)) if (e.path().extension() == ".wav") wavsKept.push_back(e.path());
        std::vector<float> back; double br = 0; const std::vector<float> want = slice(0, 20); double worstStep = 0;
        const bool read = wavsKept.size() == 1 && frost::wav::readMono(wavsKept[0].string(), back, br) && back.size() == want.size() && br == SR;
        if (read) for (size_t i = 0; i < want.size(); i++) worstStep = std::max(worstStep, std::fabs((double)back[i] - std::clamp((double)want[i], -1.0, 1.0)) * 8388607.0);
        const size_t takeFiles = findLeftovers(takes.string()).size();   // the living Mics' own files are locked: not counted
        say(read && worstStep <= 1.5 && has(kept, "KEPT") && has(kept, "Kept: 6 My Recordings/0 Recovered takes/Left Banjo") && has(kept, "OK") && takeFiles == 0,
            "KEEP IT writes the 20 s to 0 Recovered takes as a WAV (" + (wavsKept.empty() ? std::string("none") : wavsKept[0].filename().string()) + ", within " + std::to_string(worstStep) + " of a 24-bit step), says where, and the lost take's file is gone");
        click(w, NSMakePoint(CGRectGetMidX(ok), CGRectGetMidY(ok))); pump(0.05); r->settle(); pump(0.05); drawn(w);
        say(str(markOf(w)[0]) != "leftover", "OK puts the card away and the recording window is back (" + str(markOf(w)[0]) + ")");
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
        // NOT NOW leaves the file where it is, and the next Mic asks again
        leaveOne("Second Banjo", 4);
        for (int round = 0; round < 2; round++) {
            Src s2; AudioUnit u2 = openEffect(mc, SR, 2, {feed, &s2}); NSView *w2 = openWindow(u2); Recorder *r2 = recOf(u2); r2->settle(); stampAudio(u2); pump(0.1);
            const std::string w2s = drawn(w2); const CGRect nn = leftoverButton(w2, 1);
            if (round == 0) {
                click(w2, NSMakePoint(CGRectGetMidX(nn), CGRectGetMidY(nn))); pump(0.05); r2->settle(); pump(0.05); drawn(w2);
                say(has(w2s, "\"Second Banjo\"") && has(w2s, "4 seconds of sound") && str(markOf(w2)[0]) != "leftover" && findLeftovers(takes.string()).size() == 1,
                    "NOT NOW puts the card away and leaves the take's file where it is");
            } else {
                say(has(w2s, "\"Second Banjo\"") && str(markOf(w2)[0]) == "leftover", "the next Mic asks again about the take NOT NOW left");
                const CGRect k2 = leftoverButton(w2, 0); click(w2, NSMakePoint(CGRectGetMidX(k2), CGRectGetMidY(k2))); pump(0.05); r2->settle(); r2->settle();
            }
            AudioUnitUninitialize(u2); AudioComponentInstanceDispose(u2);
        }
        say(findLeftovers(takes.string()).empty(), "no take is left on the disk at the end");
    }
    // DISK FULL: the take's folder on a 1 GB disk image (under 2 GB free): the pill and the words, not a crash
    {
        const fs::path img = fs::temp_directory_path() / ("frost-sampler-hosttest-disk-" + std::to_string(getpid()) + ".dmg"), mnt = lib / "small-disk";
        fs::create_directories(mnt, ec);
        const std::string mk = "hdiutil create -quiet -size 1g -fs APFS -volname FSSmall '" + img.string() + "' && hdiutil attach -quiet -nobrowse -mountpoint '" + mnt.string() + "' '" + img.string() + "'";
        if (system(mk.c_str()) == 0) {
            fs::create_directories(mnt / kLibraryGroup, ec); setenv("FROST_ACOUSTIC_SAMPLES", mnt.c_str(), 1);
            Src src; AudioUnit u = openEffect(mc, SR, 2, {feed, &src}); setenv("FROST_ACOUSTIC_SAMPLES", lib.c_str(), 1);
            NSView *w = openWindow(u); Recorder *r = recOf(u); r->rename("Disk Test");
            feedInto(u, src, r, slice(0, 8)); pump(0.1);
            const std::string words = drawn(w); const Snapshot ds = r->snapshot(); shot(w, [out stringByAppendingPathComponent:@"17b-disk-full.png"]);
            say(ds.full && ds.fullWhy == 2 && has(words, "DISK FULL") && has(words, "The disk is nearly full (under 2 GB free)") && has(words, "the disk is nearly full") && !has(words, "this take is full") && ds.seconds < 6,
                "a disk with under 2 GB free: the take stops within 5 s, the pill says DISK FULL and the window says to free some space (" + std::to_string(ds.seconds) + " s kept)");
            r->press(Button::StartOver); r->settle(); r->press(Button::StartOver); r->settle();
            AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);
        } else say(false, "the disk image could not be made (hdiutil): DISK FULL not tested");
        system(("hdiutil detach -quiet '" + mnt.string() + "'").c_str()); fs::remove(img, ec);
    }
    fs::remove_all(lib, ec);   // the scratch library only

    { std::string list; for (auto &f : gSilentShots) list += " " + f;
      say(gLonelyHeads == 0 && gHeadLooks > 100, "the list never ends on a heading with no row under it (" + std::to_string(gHeadLooks) + " drawings looked at, " + std::to_string(gLonelyHeads) + " lone headings)");
      say(gSilentShots.empty(), "no photograph shows the window saying no sound is coming from FL" + (list.empty() ? std::string() : ":" + list)); }
    printf("\n%d ok, %d failed\n", oks(), fails());
    return fails() ? 1 : 0;
}
