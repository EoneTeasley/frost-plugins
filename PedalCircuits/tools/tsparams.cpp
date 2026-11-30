// tsparams: the Tube Screamer plugin's parameter list as a host reads it, old bundle beside new, and a state saved by
// the old one (what FL keeps in a project) loaded into the new one. Nothing is installed: both bundles are loaded
// from disk and registered in this process only, under two made-up subtypes so they cannot be confused.
//   clang++ -std=c++17 -framework AudioToolbox -framework CoreFoundation tools/tsparams.cpp -o tsparams
//   ./tsparams <old FrostTubeScreamer.component> <old factory> <new FrostTubeScreamer.component> <new factory>
#include <AudioToolbox/AudioToolbox.h>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

struct P { unsigned id; std::string name; unsigned unit; float mn, mx, def; unsigned flags; std::vector<std::string> strings; };
static int fails = 0;

static OSType reg(const char *bundle, const char *factoryName, OSType sub) {
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8 *)bundle, strlen(bundle), true);
    CFBundleRef b = CFBundleCreate(nullptr, url);
    if (!b || !CFBundleLoadExecutable(b)) { printf("cannot load %s\n", bundle); exit(1); }
    CFStringRef fn = CFStringCreateWithCString(nullptr, factoryName, kCFStringEncodingUTF8);
    auto f = (AudioComponentFactoryFunction)CFBundleGetFunctionPointerForName(b, fn);
    if (!f) { printf("no factory %s in %s\n", factoryName, bundle); exit(1); }
    AudioComponentDescription d{kAudioUnitType_Effect, sub, 'FrML', 0, 0};
    AudioComponentRegister(&d, CFSTR("Frost: Tube Screamer circuit (test)"), 1, f);
    return sub;
}
static AudioUnit open(OSType sub) {
    AudioComponentDescription d{kAudioUnitType_Effect, sub, 'FrML', 0, 0};
    AudioComponent c = AudioComponentFindNext(nullptr, &d); AudioUnit u = nullptr;
    if (!c || AudioComponentInstanceNew(c, &u)) { printf("cannot open\n"); exit(1); }
    return u;
}
static std::string cf(CFStringRef s) { char b[256] = {0}; if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); return b; }
static std::vector<P> params(AudioUnit u) {
    UInt32 sz = 0; AudioUnitGetPropertyInfo(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, nullptr);
    std::vector<AudioUnitParameterID> ids(sz / sizeof(AudioUnitParameterID));
    AudioUnitGetProperty(u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &sz);
    std::vector<P> out;
    for (auto id : ids) {
        AudioUnitParameterInfo pi{}; UInt32 s = sizeof pi;
        AudioUnitGetProperty(u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &pi, &s);
        P p{id, (pi.flags & kAudioUnitParameterFlag_HasCFNameString) ? cf(pi.cfNameString) : std::string(pi.name), (unsigned)pi.unit,
            pi.minValue, pi.maxValue, pi.defaultValue, (unsigned)pi.flags, {}};
        if ((pi.flags & kAudioUnitParameterFlag_HasCFNameString) && (pi.flags & kAudioUnitParameterFlag_CFNameRelease)) CFRelease(pi.cfNameString);
        CFArrayRef a = nullptr; UInt32 as = sizeof a;
        if (AudioUnitGetProperty(u, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global, id, &a, &as) == noErr && a) {
            for (CFIndex i = 0; i < CFArrayGetCount(a); i++) p.strings.push_back(cf((CFStringRef)CFArrayGetValueAtIndex(a, i)));
            CFRelease(a);
        }
        out.push_back(p);
    }
    return out;
}
// what a host acts on: id, name, unit, range, default, readable/writable (CFNameRelease only says who frees the name)
static bool same(const P &a, const P &b) {
    const unsigned mask = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
    return a.id == b.id && a.name == b.name && a.unit == b.unit && a.mn == b.mn && a.mx == b.mx && a.def == b.def &&
           (a.flags & mask) == (b.flags & mask) && a.strings == b.strings;
}
static void show(const char *who, const std::vector<P> &v) {
    printf("%s: %zu parameters\n", who, v.size());
    for (auto &p : v) {
        printf("  %u '%s' unit %u min %g max %g default %g flags 0x%08x", p.id, p.name.c_str(), p.unit, p.mn, p.mx, p.def, p.flags);
        for (auto &s : p.strings) printf(" [%s]", s.c_str());
        printf("\n");
    }
}

int main(int argc, char **argv) {
    if (argc < 5) { printf("usage: tsparams old.component oldFactory new.component newFactory\n"); return 2; }
    OSType so = reg(argv[1], argv[2], 'TSo1'), sn = reg(argv[3], argv[4], 'TSn1');
    AudioUnit uo = open(so), un = open(sn);
    auto po = params(uo), pn = params(un);
    show("before (old bundle)", po); show("after  (new bundle)", pn);
    bool lenOk = pn.size() == po.size() + 1; if (!lenOk) fails++;
    printf("%s one parameter appended (%zu -> %zu)\n", lenOk ? "ok  " : "FAIL", po.size(), pn.size());
    for (size_t i = 0; i < po.size() && i < pn.size(); i++) {
        bool ok = same(po[i], pn[i]); if (!ok) fails++;
        printf("%s parameter %zu '%s' identical to before\n", ok ? "ok  " : "FAIL", i, po[i].name.c_str());
    }
    if (pn.size() == po.size() + 1) {
        const P &m = pn.back();
        bool ok = m.id == po.size() && m.name == "Model" && m.mn == 0 && m.mx == 2 && m.def == 0 && m.unit == kAudioUnitParameterUnit_Indexed &&
                  m.strings == std::vector<std::string>{"TS808", "TS9", "TS10"};
        if (!ok) fails++;
        printf("%s appended parameter %u is Model 0..2 default 0, choices TS808 / TS9 / TS10\n", ok ? "ok  " : "FAIL", m.id);
    }
    // control: the comparison must notice a parameter that is not the same (the new Model against the old Input)
    if (!po.empty() && !pn.empty()) {
        P moved = pn.back(); moved.id = po.back().id;
        bool caught = !same(po.back(), moved); if (!caught) fails++;
        printf("%s control: Model compared in Input's place is caught as different\n", caught ? "ok  " : "FAIL");
    }
    // a project saved with the old plugin: set its knobs, take its state (ClassInfo), load it into the new one
    const float want[4] = {73, 21, 64, 3.5f};
    for (int i = 0; i < 4; i++) AudioUnitSetParameter(uo, i, kAudioUnitScope_Global, 0, want[i], 0);
    CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
    if (AudioUnitGetProperty(uo, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz) || !st) { printf("FAIL no saved state\n"); return 1; }
    // the state names the component it came from; a project reopened finds the same type/subtype/manufacturer, so
    // give the new instance the state as FL would hand it (rewriting only our made-up test subtype)
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)st);
    SInt32 subN = (SInt32)sn; CFNumberRef n = CFNumberCreate(nullptr, kCFNumberSInt32Type, &subN);
    CFDictionarySetValue(d, CFSTR(kAUPresetSubtypeKey), n); CFRelease(n);
    OSStatus r = AudioUnitSetProperty(un, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &d, sizeof d);
    if (r) { printf("FAIL the new plugin refused the old state (%d)\n", (int)r); fails++; }
    for (int i = 0; i < 5; i++) {
        AudioUnitParameterValue v = -1; AudioUnitGetParameter(un, i, kAudioUnitScope_Global, 0, &v);
        float w = i < 4 ? want[i] : 0;
        bool ok = std::fabs(v - w) < 1e-6; if (!ok) fails++;
        printf("%s old project's value restored: parameter %d = %g (want %g%s)\n", ok ? "ok  " : "FAIL", i, v, w, i == 4 ? ", the 808 it was" : "");
    }
    // control: a value that was NOT saved must not read back as if it were
    {
        AudioUnitParameterValue v = -1; AudioUnitGetParameter(un, 0, kAudioUnitScope_Global, 0, &v);
        bool caught = std::fabs(v - 50) > 1e-6; if (!caught) fails++;
        printf("%s control: Drive is not the default 50 after the restore (%g)\n", caught ? "ok  " : "FAIL", v);
    }
    CFRelease(d); CFRelease(st);
    AudioComponentInstanceDispose(uo); AudioComponentInstanceDispose(un);
    printf("\n%d failed\n", fails);
    return fails ? 1 : 0;
}
