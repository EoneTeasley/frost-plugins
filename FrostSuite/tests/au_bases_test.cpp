// SELF-TEST for kit/instrument_au.hpp and kit/au_effect.hpp: builds a tiny instrument and a tiny effect on the two
// bases into scratch bundles (nothing is installed, FL is not involved), opens them in THIS process the way a host
// does, and checks what the bases promise: the channel tables, latency, tail, a parameter's info, the factory preset
// lists, stream formats only writable before initialize, and a render (keys at their sample, in order; the mod wheel
// only where the plugin takes it; mono/stereo pointer mapping). Nothing is played aloud: every check is a number.
//
// One file, three builds:
//   -DAU_BASES_INSTRUMENT   the tiny instruments (a bundle)      -DAU_BASES_EFFECT   the tiny effect (a bundle)
//   neither                 the host (Objective-C++), which builds the two bundles itself, then checks them
// Build and run the host:
//   cd ~/RiderProjects/FrostSuite && clang++ -std=c++17 -fobjc-arc -x objective-c++ -arch arm64 \
//     -Ithird_party/AudioUnitSDK -Ithird_party tests/au_bases_test.cpp \
//     -framework Cocoa -framework AudioToolbox -framework AudioUnit -o <scratch>/au_bases_test
//   <scratch>/au_bases_test <scratch-dir>            (bundles go to <scratch-dir>; exit 0 only when every line is ok)
// The kit is found by -I, not by a relative path, so a control run can point it at a mutated COPY of the kit:
//   FROST_KIT_DIR=<copy-of-kit> <scratch>/au_bases_test <scratch-dir>
enum : unsigned { kProbe = 64000 };   // the tiny instrument's test-only property
#if defined(AU_BASES_INSTRUMENT) || defined(AU_BASES_EFFECT)

// ============================================================================ the plugins
#ifdef AU_BASES_INSTRUMENT
#include "instrument_au.hpp"

namespace {
const char *const kTinyPresetNames[] = {"Soft", "Hard"};

// out L = LEVEL x the held key's velocity / 127; out R = the mod wheel / 127; a mono out gets (L + R) / 2
template <bool kMod>
class TinyInstrument : public frost::InstrumentAU<> {
public:
    explicit TinyInstrument(AudioComponentInstance au) : InstrumentAU(au, 1, kMod ? 3.5 : 7.25, kMod) {
        CreateElements();
        Globals()->UseIndexedParameters(2);
        Globals()->SetParameter(0, 0.5f);
        Globals()->SetParameter(1, 1.f);
        own.make([](int i) { return kTinyPresetNames[i]; });
    }
    OSStatus Initialize() override {
        if (OSStatus e = monoOrStereoOutputs(1)) return e;
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        notes.clear(); amp = 0; mod = 0; key = -1;
        return noErr;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id == 0) { frost::fillParamInfo(info, "Level", 0, 1, 0.5f); return noErr; }
        if (id == 1) { frost::fillParamInfo(info, "Shape", 0, 3, 1, kAudioUnitParameterUnit_Indexed); return noErr; }
        return kAudioUnitErr_InvalidParameter;
    }
    // the mod-wheel build lists the per-binary factoryPresets(names); the other its own instance list (PresetList)
    OSStatus GetPresets(CFArrayRef *out) const override { return kMod ? frost::au::factoryPresets(kTinyPresetNames, 2, out) : own.list(out); }
    // test probe only: what CanScheduleParameters() answers (no host property carries it)
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kProbe && scope == kAudioUnitScope_Global) { size = sizeof(UInt32); writable = false; return noErr; }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kProbe && scope == kAudioUnitScope_Global) { *static_cast<UInt32 *>(data) = CanScheduleParameters() ? 1 : 0; return noErr; }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &, UInt32 n) override {
        AudioBufferList &bl = Output(0).GetBufferList();
        float level = Globals()->GetParameter(0);
        Event ev[kMaxEvents]; int ne = notes.drain(ev), next = 0;
        float *o0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *o1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        for (UInt32 i = 0; i < n; i++) {
            while (next < ne && ev[next].frame <= i) act(ev[next++]);
            float L = level * amp, R = mod;
            if (o1) { o0[i] = L; o1[i] = R; } else o0[i] = 0.5f * (L + R);
        }
        while (next < ne) act(ev[next++]);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }
private:
    void act(const Event &e) {
        switch (e.kind) {
            case Event::On: key = e.a; amp = e.b / 127.f; break;
            case Event::Off: if (e.a == key) amp = 0; break;
            case Event::Mod: mod = e.a / 127.f; break;
            case Event::AllOff: amp = 0; break;
            default: break;
        }
    }
    float amp = 0, mod = 0; int key = -1;
    frost::au::PresetList<2> own;
};
using TinyInstrumentMod = TinyInstrument<true>;
using TinyInstrumentNoMod = TinyInstrument<false>;
}  // namespace
AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, TinyInstrumentMod)
AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, TinyInstrumentNoMod)
#endif

#ifdef AU_BASES_EFFECT
#include "au_effect.hpp"

namespace {
struct TinyRow { const char *name; float gainDb; };
const TinyRow kTinyRows[] = {{"Unity", 0}, {"Up Six", 6}, {"Down Six", -6}};

// L out = L in x GAIN, R out = -(R in) x GAIN; latency 3 samples, tail 0.25 s (its own, not the kit's)
class TinyEffect : public ausdk::AUEffectBase {
public:
    explicit TinyEffect(AudioComponentInstance au) : AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(1);
        SetParameter(0, 0.f);
    }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }
    Float64 GetLatency() override { return 3.0 / GetSampleRate(); }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 0.25; }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id != 0) return kAudioUnitErr_InvalidParameter;
        frost::fillParamInfo(info, "Gain", -24, 24, 0, kAudioUnitParameterUnit_Decibels);
        return noErr;
    }
    OSStatus GetPresets(CFArrayRef *out) const override { return frost::au::factoryPresets(kTinyRows, 3, &TinyRow::name, out); }
    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        float g = std::pow(10.f, GetParameter(0) / 20.f);
        if (!frost::au::processStereo(in, out, [&](const float *const *ip, float *const *op) {
                for (UInt32 i = 0; i < n; i++) op[0][i] = ip[0][i] * g;
                for (UInt32 i = 0; i < n; i++) op[1][i] = -ip[1][i] * g;
            })) return noErr;
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }
};
}  // namespace
AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, TinyEffect)
#endif

#else
// ============================================================================ the host
#include "../kit/host_check.h"
#include <cstdlib>
#include <string>
#include <sys/stat.h>

using frost::hostcheck::check;

static std::string dirOf(const char *file) { std::string f = file; return f.substr(0, f.find_last_of('/')); }

// build one bundle from this file with -D<define>; false on a compile error
static bool buildBundle(const std::string &self, const std::string &suite, const std::string &kit, const std::string &dir,
                        const char *name, const char *define, bool instrument) {
    std::string sdk = suite + "/third_party/AudioUnitSDK", out = dir + "/" + name + ".component";
    std::string srcs;
    for (const char *s : {"AUBase", "AUBuffer", "AUBufferAllocator", "AUEffectBase", "AUInputElement", "AUOutputElement",
                          "AUPlugInDispatch", "AUScopeElement", "ComponentBase"}) srcs += " '" + sdk + "/" + s + ".cpp'";
    if (instrument) srcs += " '" + sdk + "/AUMIDIBase.cpp' '" + sdk + "/MusicDeviceBase.cpp'";
    // nothing is removed: the compiler and the plist writer overwrite a bundle left by an earlier run
    std::string cmd = "mkdir -p '" + out + "/Contents/MacOS' && clang++ -std=c++17 -O2 -arch arm64 "
        "-mmacosx-version-min=12.0 -fvisibility=hidden -D" + define + " -I'" + kit + "' -I'" + sdk + "' -I'" + suite +
        "/third_party'" + srcs + " -x c++ '" + self + "' -bundle -framework AudioToolbox -framework AudioUnit -framework "
        "CoreAudio -framework CoreFoundation -framework CoreMIDI -o '" + out + "/Contents/MacOS/" + name + "'";
    if (system(cmd.c_str()) != 0) return false;
    FILE *p = fopen((out + "/Contents/Info.plist").c_str(), "w");
    if (!p) return false;
    fprintf(p, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
               "<key>CFBundleExecutable</key><string>%s</string><key>CFBundleIdentifier</key>"
               "<string>com.frostmilano.selftest.%s</string><key>CFBundlePackageType</key><string>BNDL</string>"
               "</dict></plist>\n", name, name);
    fclose(p);
    return true;
}

static std::vector<AUChannelInfo> channels(AudioUnit u) {
    UInt32 sz = 0; Boolean w = false;
    if (AudioUnitGetPropertyInfo(u, kAudioUnitProperty_SupportedNumChannels, kAudioUnitScope_Global, 0, &sz, &w)) return {};
    std::vector<AUChannelInfo> t(sz / sizeof(AUChannelInfo));
    AudioUnitGetProperty(u, kAudioUnitProperty_SupportedNumChannels, kAudioUnitScope_Global, 0, t.data(), &sz);
    return t;
}
static bool sameTable(const std::vector<AUChannelInfo> &t, std::initializer_list<AUChannelInfo> want) {
    if (t.size() != want.size()) return false;
    size_t i = 0;
    for (auto &w : want) { if (t[i].inChannels != w.inChannels || t[i].outChannels != w.outChannels) return false; i++; }
    return true;
}
static double prop(AudioUnit u, AudioUnitPropertyID id) {
    Float64 v = -1; UInt32 sz = sizeof v;
    return AudioUnitGetProperty(u, id, kAudioUnitScope_Global, 0, &v, &sz) ? -1 : v;
}
static bool paramIs(AudioUnit u, UInt32 id, const char *name, float mn, float mx, float def, AudioUnitParameterUnit unit) {
    AudioUnitParameterInfo pi{}; UInt32 sz = sizeof pi;
    if (AudioUnitGetProperty(u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &pi, &sz)) return false;
    bool named = pi.cfNameString && CFStringCompare(pi.cfNameString, (__bridge CFStringRef)@(name), 0) == kCFCompareEqualTo
                 && !strcmp(pi.name, name);
    UInt32 want = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable | kAudioUnitParameterFlag_HasCFNameString;
    bool ok = named && pi.minValue == mn && pi.maxValue == mx && pi.defaultValue == def && pi.unit == unit && (pi.flags & want) == want;
    if (pi.cfNameString && (pi.flags & kAudioUnitParameterFlag_CFNameRelease)) CFRelease(pi.cfNameString);
    return ok;
}
// the factory list's names, and the address of its first preset (the same on a second ask: made once, kept)
static std::vector<std::string> presets(AudioUnit u, const void **first) {
    CFArrayRef a = nullptr; UInt32 sz = sizeof a; std::vector<std::string> names;
    if (AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &a, &sz) || !a) return names;
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        auto *p = (const AUPreset *)CFArrayGetValueAtIndex(a, i);
        if (i == 0 && first) *first = p;
        char buf[64] = {}; CFStringGetCString(p->presetName, buf, sizeof buf, kCFStringEncodingUTF8);
        names.push_back(std::to_string((int)p->presetNumber) + ":" + buf);
    }
    CFRelease(a);
    return names;
}
static bool flat(const std::vector<float> &x, size_t from, size_t to, float v) {
    for (size_t i = from; i < to; i++) if (std::fabs(x[i] - v) > 1e-6f) return false;
    return true;
}

static void instrumentChecks(AudioComponent mod, AudioComponent noMod) {
    // ---- the base's fixed answers
    AudioUnit u = nullptr; AudioComponentInstanceNew(mod, &u);
    check(sameTable(channels(u), {{0, 1}, {0, 2}}), "instrument: SupportedNumChannels is {0,1},{0,2}");
    AudioStreamBasicDescription f1 = frost::hostcheck::floatFormat(48000, 1);
    check(AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f1, sizeof f1) == noErr,
          "instrument: the output format can be set before initialize");
    AudioUnitInitialize(u);
    AudioStreamBasicDescription f2 = frost::hostcheck::floatFormat(48000, 2);
    check(AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f2, sizeof f2) != noErr,
          "instrument: ... and not once initialized");
    check(prop(u, kAudioUnitProperty_Latency) == 0, "instrument: latency 0 s", prop(u, kAudioUnitProperty_Latency));
    check(prop(u, kAudioUnitProperty_TailTime) == 3.5, "instrument: tail is the plugin's own (3.5 s)", prop(u, kAudioUnitProperty_TailTime));
    check(paramIs(u, 0, "Level", 0, 1, 0.5f, kAudioUnitParameterUnit_Generic), "instrument: fillParamInfo 'Level' 0..1 def 0.5, generic");
    check(paramIs(u, 1, "Shape", 0, 3, 1, kAudioUnitParameterUnit_Indexed), "instrument: fillParamInfo 'Shape' 0..3 def 1, indexed");
    {   // CanScheduleParameters() has no host-visible property of its own: the tiny instrument reports it (kProbe)
        UInt32 can = 7, sz = sizeof can;
        OSStatus e = AudioUnitGetProperty(u, kProbe, kAudioUnitScope_Global, 0, &can, &sz);
        check(e == noErr && can == 0, "instrument: CanScheduleParameters() false", e ? -1 : (double)can);
    }
    const void *p1 = nullptr, *p2 = nullptr;
    auto names = presets(u, &p1); presets(u, &p2);
    check(names == std::vector<std::string>{"0:Soft", "1:Hard"} && p1 && p1 == p2,
          "instrument: factoryPresets(names) lists 0:Soft 1:Hard, the same list on a second ask");
    AudioComponentInstanceDispose(u);

    // ---- a render: keys at their sample, sorted, CC 1 = mod wheel, CC 123 = all off, StartNote / StopNote
    u = frost::hostcheck::openInstrument(mod, 48000, 2, 1024);
    check(u != nullptr, "instrument: opens stereo at 48 kHz");
    if (!u) return;
    std::vector<float> L, R;
    MusicDeviceMIDIEvent(u, 0x80, 60, 0, 40);     // pushed FIRST, stamped later: the queue must sort it after the on
    MusicDeviceMIDIEvent(u, 0x90, 60, 127, 10);
    MusicDeviceMIDIEvent(u, 0xB0, 1, 127, 20);    // the mod wheel, all the way up
    frost::hostcheck::render(u, 64, L, &R);
    check(L.size() == 64 && flat(L, 0, 10, 0) && flat(L, 10, 40, 0.5f) && flat(L, 40, 64, 0),
          "instrument render: note on at 10, off at 40 (pushed first), LEVEL 0.5");
    check(R.size() == 64 && flat(R, 0, 20, 0) && flat(R, 20, 64, 1), "instrument render: CC 1 moves the mod wheel at 20");
    MusicDeviceMIDIEvent(u, 0x90, 64, 127, 0);
    frost::hostcheck::render(u, 32, L, &R);
    MusicDeviceMIDIEvent(u, 0xB0, 123, 0, 16);   // all notes off: the SDK sends it to HandleAllNotesOff, which has no frame
    frost::hostcheck::render(u, 16, L, &R);
    check(flat(L, 64, 96, 0.5f) && flat(L, 96, 112, 0), "instrument render: CC 123 (stamped 16) = all off from frame 0");
    NoteInstanceID id = 0; MusicDeviceNoteParams np{}; np.argCount = 2; np.mPitch = 61.6f; np.mVelocity = 300;
    MusicDeviceStartNote(u, kMusicNoteEvent_UseGroupInstrument, 0, &id, 4, &np);
    frost::hostcheck::render(u, 16, L, &R);
    check(id == 62 && flat(L, 112, 116, 0) && flat(L, 116, 128, 0.5f), "instrument render: StartNote 61.6 / vel 300 = key 62 at full", (double)id);
    MusicDeviceStopNote(u, 0, id, 8);
    frost::hostcheck::render(u, 16, L, &R);
    check(flat(L, 128, 136, 0.5f) && flat(L, 136, 144, 0), "instrument render: StopNote at 8");
    AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);

    // ---- a plugin that does not take the mod wheel ignores CC 1; mono out is (L + R) / 2
    u = frost::hostcheck::openInstrument(noMod, 44100, 1, 512);
    check(u != nullptr, "instrument (no mod wheel): opens mono at 44.1 kHz");
    if (!u) return;
    check(prop(u, kAudioUnitProperty_TailTime) == 7.25, "instrument (no mod wheel): its own tail (7.25 s)", prop(u, kAudioUnitProperty_TailTime));
    std::vector<float> M;
    MusicDeviceMIDIEvent(u, 0xB0, 1, 127, 0);
    MusicDeviceMIDIEvent(u, 0x90, 50, 127, 8);
    frost::hostcheck::render(u, 32, M);
    check(M.size() == 32 && flat(M, 0, 8, 0) && flat(M, 8, 32, 0.25f), "instrument (no mod wheel): CC 1 ignored; mono = (L+R)/2");
    const void *q1 = nullptr, *q2 = nullptr;
    auto own = presets(u, &q1);
    AudioUnit u2 = nullptr; AudioComponentInstanceNew(noMod, &u2); presets(u2, &q2);
    check(own == std::vector<std::string>{"0:Soft", "1:Hard"} && q1 && q2 && q1 != q2,
          "instrument (no mod wheel): PresetList lists 0:Soft 1:Hard, each instance its own list");
    AudioComponentInstanceDispose(u2);
    AudioUnitUninitialize(u); AudioComponentInstanceDispose(u);

    // ---- monoOrStereoOutputs: three output channels are refused at initialize
    u = nullptr; AudioComponentInstanceNew(noMod, &u);
    AudioStreamBasicDescription f3 = frost::hostcheck::floatFormat(48000, 3);
    OSStatus set3 = AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f3, sizeof f3);
    OSStatus init3 = AudioUnitInitialize(u);
    check(set3 == noErr && init3 == kAudioUnitErr_FormatNotSupported, "instrument: monoOrStereoOutputs refuses a 3-channel output", (double)init3);
    AudioComponentInstanceDispose(u);
}

static void effectChecks(AudioComponent fx) {
    AudioUnit u = nullptr; AudioComponentInstanceNew(fx, &u);
    check(sameTable(channels(u), {{1, 1}, {1, 2}, {2, 2}}), "effect: SupportedNumChannels is kMonoStereoIO {1,1},{1,2},{2,2}");
    check(paramIs(u, 0, "Gain", -24, 24, 0, kAudioUnitParameterUnit_Decibels), "effect: fillParamInfo 'Gain' -24..24 def 0, dB");
    const void *p1 = nullptr, *p2 = nullptr;
    auto names = presets(u, &p1);
    AudioComponentInstanceDispose(u);
    AudioComponentInstanceNew(fx, &u); presets(u, &p2);       // a SECOND instance gets the same list (one per binary)
    AudioComponentInstanceDispose(u);
    check(names == std::vector<std::string>{"0:Unity", "1:Up Six", "2:Down Six"} && p1 && p1 == p2,
          "effect: factoryPresets(table, &Row::name) lists 0:Unity 1:Up Six 2:Down Six, one list for every instance");

    // ---- renders: stereo, mono in / stereo out, mono / mono (the mono pointer mapping)
    struct Case { int in, out; const char *what; };
    for (Case cs : {Case{2, 2, "effect render 2->2: L = L x g, R = -R x g"}, Case{1, 2, "effect render 1->2: both sides read the one input"},
                    Case{1, 1, "effect render 1->1: both sides are the one output, R's write lands last"}}) {
        frost::hostcheck::Src src;
        for (int i = 0; i < 256; i++) { src.x[0].push_back(0.01f * (i % 50) - 0.2f); src.x[1].push_back(0.3f - 0.005f * (i % 80)); }
        AURenderCallbackStruct cb{frost::hostcheck::feed, &src};
        AudioUnit e = nullptr; AudioComponentInstanceNew(fx, &e);
        AudioStreamBasicDescription fi = frost::hostcheck::floatFormat(48000, cs.in), fo = frost::hostcheck::floatFormat(48000, cs.out);
        bool ok = !AudioUnitSetProperty(e, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fi, sizeof fi)
               && !AudioUnitSetProperty(e, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fo, sizeof fo)
               && !AudioUnitSetProperty(e, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb)
               && !AudioUnitInitialize(e);
        if (cs.in == 2 && cs.out == 2 && ok) {
            check(prop(e, kAudioUnitProperty_Latency) == 3.0 / 48000, "effect: its own latency (3 samples)", prop(e, kAudioUnitProperty_Latency) * 48000);
            check(prop(e, kAudioUnitProperty_TailTime) == 0.25, "effect: its own tail (0.25 s)", prop(e, kAudioUnitProperty_TailTime));
        }
        AudioUnitSetParameter(e, 0, kAudioUnitScope_Global, 0, 6.f, 0);
        std::vector<float> L, R;
        ok = ok && frost::hostcheck::render(e, 256, L, cs.out == 2 ? &R : nullptr) == noErr;
        float g = std::pow(10.f, 6.f / 20.f); double worst = 0;
        for (int i = 0; ok && i < 256; i++) {
            const float a = src.x[0][i], b = cs.in == 2 ? src.x[1][i] : src.x[0][i];
            if (cs.out == 2) worst = std::max({worst, (double)std::fabs(L[i] - a * g), (double)std::fabs(R[i] + b * g)});
            else worst = std::max(worst, (double)std::fabs(L[i] + b * g));
        }
        check(ok && worst < 1e-6, cs.what, worst);   // a wrong channel is off by 0.01 or more; 3e-8 is float rounding of the gain
        AudioUnitUninitialize(e); AudioComponentInstanceDispose(e);
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        setvbuf(stdout, nullptr, _IONBF, 0);
        if (argc < 2) { printf("usage: au_bases_test <scratch-dir>\n"); return 2; }
        std::string self = __FILE__, tests = dirOf(self.c_str()), suite = dirOf(tests.c_str()), dir = argv[1];
        if (self[0] != '/') { printf("build me with an absolute path to au_bases_test.cpp (so I can rebuild the bundles)\n"); return 2; }
        const char *kitEnv = getenv("FROST_KIT_DIR");
        std::string kit = kitEnv && *kitEnv ? kitEnv : suite + "/kit";
        printf("kit: %s\nbundles: %s\n", kit.c_str(), dir.c_str());
        mkdir(dir.c_str(), 0755);
        bool built = buildBundle(self, suite, kit, dir, "AuBasesInstrument", "AU_BASES_INSTRUMENT", true)
                  && buildBundle(self, suite, kit, dir, "AuBasesEffect", "AU_BASES_EFFECT", false);
        check(built, "both bundles build on the kit (NOINSTALL: scratch only)");
        if (!built) { printf("\n%d ok, %d failed\n", frost::hostcheck::oks(), frost::hostcheck::fails()); return 1; }
        AudioComponent mod = frost::hostcheck::registerBundle((dir + "/AuBasesInstrument.component").c_str(), CFSTR("TinyInstrumentModFactory"),
            {kAudioUnitType_MusicDevice, 'TnIm', 'FrST', 0, 0}, CFSTR("Frost self-test: instrument (mod wheel)"));
        AudioComponent noMod = frost::hostcheck::registerBundle((dir + "/AuBasesInstrument.component").c_str(), CFSTR("TinyInstrumentNoModFactory"),
            {kAudioUnitType_MusicDevice, 'TnIn', 'FrST', 0, 0}, CFSTR("Frost self-test: instrument (no mod wheel)"));
        AudioComponent fx = frost::hostcheck::registerBundle((dir + "/AuBasesEffect.component").c_str(), CFSTR("TinyEffectFactory"),
            {kAudioUnitType_Effect, 'TnFx', 'FrST', 0, 0}, CFSTR("Frost self-test: effect"));
        check(mod && noMod && fx, "the three test units register in this process only");
        if (mod && noMod) instrumentChecks(mod, noMod);
        if (fx) effectChecks(fx);
        printf("\n%d ok, %d failed\n", frost::hostcheck::oks(), frost::hostcheck::fails());
        return frost::hostcheck::fails() ? 1 : 0;
    }
}
#endif
