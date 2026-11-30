// Audio Unit (v2) effect for FL Studio: FROST BOOTH SHEET. Its own bundle (FrostBoothSheet.component, aufx FBSh FrML).
// Put it on the mic's mixer track: the sound passes through untouched; the audio thread finds hits (src/booth_sheet.hpp)
// and copies the sound into the Frost Tuner's pitch finder (included from FrostTuner, never copied). The finding of the
// note happens when the window asks (~30 times a second), so with the window closed it costs only the copy.
#include "AudioUnitSDK.h"
#include "../../FrostTuner/src/frost_tuner.hpp"
#include "bs_params.h"
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include <memory>
#include <cstring>
#include <mach/mach_time.h>

static double nowSeconds() {
    static mach_timebase_info_data_t tb; if (!tb.denom) mach_timebase_info(&tb);
    return (double)mach_absolute_time() * tb.numer / tb.denom * 1e-9;
}

namespace {

class BoothSheetAU : public ausdk::AUEffectBase {
public:
    explicit BoothSheetAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(bsNumParams);
        for (int i = 0; i < bsNumParams; i++) SetParameter(i, kBsParams[i].def);
        frost::live::born(GetComponentInstance());
    }
    ~BoothSheetAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        std::lock_guard<std::mutex> g(readLock);
        finder = std::make_unique<frosttune::Analyser>();
        finder->prepare(GetSampleRate());
        tracker = frosttune::Tracker();
        hitFinder.prepare(GetSampleRate());
        return noErr;
    }
    void Cleanup() override { std::lock_guard<std::mutex> g(readLock); finder.reset(); AUEffectBase::Cleanup(); }
    Float64 GetLatency() override { return 0; }
    Float64 GetTailTime() override { return 0; }
    bool SupportsTail() override { return true; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)bsNumParams) return kAudioUnitErr_InvalidParameter;
        const BsParamSpec &p = kBsParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def,
                             p.kind == 3 ? kAudioUnitParameterUnit_Boolean : kAudioUnitParameterUnit_Indexed);
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kBsReadingProperty) { size = sizeof(BsReading); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostboothsheet"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kBsViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kBsReadingProperty) {   // the pitch finder runs here, on the asker's thread
            auto *r = static_cast<BsReading *>(data);
            r->hits = hitFinder.hits.load(std::memory_order_acquire);
            r->lastPeakDb = hitFinder.lastPeakDb.load(std::memory_order_relaxed);
            r->levelDb = hitFinder.levelDb.load(std::memory_order_relaxed);
            std::lock_guard<std::mutex> g(readLock);
            if (!finder) { r->hz = 0; r->clarity = 0; r->state = 0; return noErr; }
            auto o = tracker.update(finder->analyse(), nowSeconds());
            r->hz = o.hz; r->clarity = o.clarity; r->state = o.pitched ? 1 : o.held ? 2 : 0;
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!finder) return kAudioUnitErr_Uninitialized;
        const float *ip[2]; float *op[2];
        if (!frost::au::stereoPointers(in, out, ip, op)) return noErr;
        if (ip[0]) {
            const float *b = in.mNumberBuffers > 1 ? ip[1] : nullptr;
            finder->push(ip[0], b, (int)n);
            hitFinder.process(ip[0], b, (int)n);
        }
        for (UInt32 c = 0; c < std::min<UInt32>(2, out.mNumberBuffers); c++)
            if (op[c] && ip[c] && op[c] != ip[c]) memcpy(op[c], ip[c], n * sizeof(float));
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    std::unique_ptr<frosttune::Analyser> finder;
    frosttune::Tracker tracker;
    boothsheet::HitFinder hitFinder;
    std::mutex readLock;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, BoothSheetAU)
