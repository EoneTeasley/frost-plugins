// Audio Unit (v2) effect for FL Studio: FROST SAMPLER MIC (FrostSampler.component, aufx FSmM FrML). Put it on the mic's
// mixer track. The sound passes through untouched; every block also goes to the recorder (src/recorder.hpp), whose
// worker feeds the recording session. Its window (SamplerMicView.mm) is the recording window.
#include "AudioUnitSDK.h"
#include "fs_params.h"
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include <cstring>
#include <memory>

namespace {
using namespace frostsampler;
const CFStringRef kNameKey = CFSTR("frost-sampler-instrument"), kListKey = CFSTR("frost-sampler-list");
constexpr const char *kFirstList = "guitar-34";          // the list a new plugin opens on
constexpr const char *kFirstName = "New Instrument";     // until he names it

class SamplerMicAU : public ausdk::AUEffectBase {
public:
    explicit SamplerMicAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters(0);
        NoteList l; findList(kFirstList, l);
        SessionOptions o;   // FROST_SAMPLER_MOST_SECONDS: a shorter most for the host test's FULL photograph (unset in FL)
        if (const char *e = getenv("FROST_SAMPLER_MOST_SECONDS")) if (atof(e) > 0) o.mostSeconds = atof(e);
        // the take goes to disk as it is played (src/take_file.hpp: a crash keeps it, no 60-minute cap); FROST_SAMPLER_TAKE_IN_MEMORY=1
        // keeps it in memory, as before 2026-11-29 (the host test's control)
        if (!getenv("FROST_SAMPLER_TAKE_IN_MEMORY")) o.takeDir = instrumentsRoot() + "/" + kTakesInProgress;
        recorder = std::make_unique<Recorder>(l, kFirstName, o);
        frost::live::born(GetComponentInstance());
    }
    ~SamplerMicAU() override {
        frost::live::gone(GetComponentInstance());
        // plucks he played that no save holds are saved now: closing the project must not lose a session
        if (recorder->snapshot().unsaved) recorder->saveNow();
    }

    OSStatus Initialize() override {
        const OSStatus r = AUEffectBase::Initialize();
        if (r == noErr) recorder->prepare(GetSampleRate());   // the session is made at FL's sample rate
        return r;
    }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 0; }
    Float64 GetLatency() override { return 0; }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        return doorSize(id, scope, kMicRecorderProperty, size, writable) ? noErr : AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope != kAudioUnitScope_Global) return AUEffectBase::GetProperty(id, scope, el, data);
        if (id == kAudioUnitProperty_CocoaUI) return windowClass(data, kFsMicViewFactoryClass);
        if (id == kMicRecorderProperty) { *static_cast<Recorder **>(data) = recorder.get(); return noErr; }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    // ---- a saved project keeps the instrument's name and its list (not the take: that is saved to his sample library)
    OSStatus SaveState(CFPropertyListRef *state) override {
        const OSStatus r = AUEffectBase::SaveState(state);
        if (r == noErr) { keepText(state, kNameKey, recorder->instrumentName()); keepText(state, kListKey, recorder->listId()); }
        return r;
    }
    OSStatus RestoreState(CFPropertyListRef state) override {
        const OSStatus r = AUEffectBase::RestoreState(state);
        if (r != noErr) return r;
        const std::string name = keptText(state, kNameKey), list = keptText(state, kListKey);
        // a project opening: only a recorder with nothing in it takes the saved list (a take in memory is never thrown away here)
        if (!list.empty() && list != recorder->listId() && recorder->snapshot().seconds == 0) recorder->chooseList(list);
        if (!name.empty()) recorder->rename(name);
        return noErr;
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        const float *ip[2]; float *op[2];
        if (!frost::au::stereoPointers(in, out, ip, op)) return noErr;
        if (ip[0]) recorder->process(ip[0], in.mNumberBuffers > 1 ? ip[1] : nullptr, (int)n);
        for (UInt32 c = 0; c < std::min<UInt32>(2, out.mNumberBuffers); c++)
            if (op[c] && ip[c] && op[c] != ip[c]) memcpy(op[c], ip[c], n * sizeof(float));
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    std::unique_ptr<Recorder> recorder;
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, SamplerMicAU)
