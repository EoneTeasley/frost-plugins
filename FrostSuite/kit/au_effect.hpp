#pragma once
// FROST SUITE KIT: the pieces every Frost Audio Unit pasted for itself (SUITE.md rule 1), so an effect (and an
// instrument: kit/instrument_au.hpp includes this file) takes them from ONE place:
//
//   frost::fillParamInfo(info, name, min, max, def, unit)   a parameter's GetParameterInfo body (readable + writable,
//                                                           its unit and range, the name handed to the info to release)
//   frost::au::channelTable(io, out)                        a SupportedNumChannels body for any table
//   frost::au::kMonoStereoIO, frost::au::monoStereoChannels(out)
//                                                           the effects' {1,1},{1,2},{2,2}: mono or stereo in, mono or
//                                                           stereo out
//   frost::au::stereoPointers(in, out, ip, op)              two input and two output channel pointers from the host's
//                                                           buffer lists: a mono side gives its one channel to both
//   frost::au::processStereo(in, out, f)                    the same, then f(ip, op); false (and f not run) when either
//                                                           list has no buffers
//   frost::au::factoryPresets(names, n, out)                GetPresets: the factory list, made once per binary and kept
//   frost::au::factoryPresets(table, n, &Row::name, out)      for its life (the host keeps the pointers)
//   frost::au::PresetList<N>                                an instance's own factory list (the instruments): made in the
//                                                           constructor, released with the instance; list() is GetPresets
//
// A pedal-shape engine (kit/pedal.hpp) needs none of this by hand: kit/pedal_au.hpp is its whole AU. These are for the
// plugins with their own AU class (Frost Room, Frost Distortion, and the instruments).
//
// Build against ../../FrostSuite/third_party/AudioUnitSDK (-I to it and to FrostSuite/third_party), never a copy.
#include "AudioUnitSDK.h"
#include <cstddef>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace frost {

namespace detail {
// the SDK's own FillInParameterName is a protected static of AUBase; this opens that same function to the kit (never
// instantiated, never a copy of its body)
struct AUBaseAccess : ausdk::AUBase { using ausdk::AUBase::FillInParameterName; };
}  // namespace detail

// The whole of a Frost AU's GetParameterInfo after its scope and id checks. The name is created here and released by
// the info (FillInParameterName's true), exactly as every Frost AU did it by hand.
inline void fillParamInfo(AudioUnitParameterInfo &info, const char *name, float min, float max, float def,
                          AudioUnitParameterUnit unit = kAudioUnitParameterUnit_Generic) {
    info.flags = kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_IsWritable;
    info.unit = unit;
    info.minValue = min; info.maxValue = max; info.defaultValue = def;
    detail::AUBaseAccess::FillInParameterName(info, CFStringCreateWithCString(nullptr, name, kCFStringEncodingUTF8), true);
}

namespace au {

// SupportedNumChannels for any channel table: `return frost::au::channelTable(myTable, out);`
template <std::size_t N>
inline UInt32 channelTable(const AUChannelInfo (&io)[N], const AUChannelInfo **out) {
    if (out) *out = io;
    return (UInt32)N;
}

// mono or stereo in, mono or stereo out (Frost Room, Frost Distortion, Frost Tuner, Frost EQ, Frost Cab, the pedals)
inline constexpr AUChannelInfo kMonoStereoIO[] = {{1, 1}, {1, 2}, {2, 2}};
inline UInt32 monoStereoChannels(const AUChannelInfo **out) { return channelTable(kMonoStereoIO, out); }

// Channel 0 and 1 of each list; a list with one buffer gives it to both (mono in feeds both sides; on a mono out both
// sides are the same channel, so the engine's last write to it wins). A list with more than two buffers: only the
// first two are used. False when either list is empty (nothing set).
inline bool stereoPointers(const AudioBufferList &in, AudioBufferList &out, const float *ip[2], float *op[2]) {
    UInt32 ni = std::min<UInt32>(2, in.mNumberBuffers), no = std::min<UInt32>(2, out.mNumberBuffers);
    if (!ni || !no) return false;
    for (UInt32 c = 0; c < 2; c++) ip[c] = static_cast<const float *>(in.mBuffers[std::min(c, ni - 1)].mData);
    for (UInt32 c = 0; c < 2; c++) op[c] = static_cast<float *>(out.mBuffers[std::min(c, no - 1)].mData);
    return true;
}

// stereoPointers, then f(ip, op) with ip a `const float **` and op a `float **` (an engine's
// process(const float *const *in, float *const *out, int n) takes them as they are). False, f not run, on an empty list:
//   if (!frost::au::processStereo(in, out, [&](auto ip, auto op) { engine->process(ip, op, (int)n); })) return noErr;
template <class F>
inline bool processStereo(const AudioBufferList &in, AudioBufferList &out, F &&f) {
    const float *ip[2]; float *op[2];
    if (!stereoPointers(in, out, ip, op)) return false;
    f(ip, op);
    return true;
}

namespace detail {
// numbers 0..n-1 and a name each (made here; whoever holds the list releases them, or keeps them for good)
template <class NameOf>
inline void fillPresets(AUPreset *p, int n, NameOf &&nameOf) {
    for (int i = 0; i < n; i++) {
        p[i].presetNumber = i;
        p[i].presetName = CFStringCreateWithCString(nullptr, nameOf(i), kCFStringEncodingUTF8);
    }
}
// One preset list per names table per binary (each plugin is its own bundle built with -fvisibility=hidden). Made on
// the first GetPresets and never freed: the host is handed pointers into it (the array has no retain callbacks).
template <class NameOf>
inline const AUPreset *presetList(const void *key, int n, NameOf &&nameOf) {
    static std::mutex m;
    static std::vector<std::pair<const void *, std::unique_ptr<AUPreset[]>>> lists;
    std::lock_guard<std::mutex> g(m);
    for (auto &l : lists) if (l.first == key) return l.second.get();
    std::unique_ptr<AUPreset[]> p(new AUPreset[n > 0 ? n : 1]());
    fillPresets(p.get(), n, nameOf);
    lists.emplace_back(key, std::move(p));
    return lists.back().second.get();
}
inline OSStatus presetArray(const AUPreset *p, int n, CFArrayRef *out) {
    CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, nullptr);
    for (int i = 0; i < n; i++) CFArrayAppendValue(a, &p[i]);
    *out = a;
    return noErr;
}
}  // namespace detail

// GetPresets from a list of names: `return frost::au::factoryPresets(kNames, kCount, out);`
inline OSStatus factoryPresets(const char *const *names, int n, CFArrayRef *out) {
    if (!out) return noErr;
    return detail::presetArray(detail::presetList(names, n, [names](int i) { return names[i]; }), n, out);
}
// GetPresets from a table of rows that each carry a name:
//   return frost::au::factoryPresets(kFrPresets, kFrPresetCount, &FrPreset::name, out);
template <class Row>
inline OSStatus factoryPresets(const Row *table, int n, const char *const Row::*name, CFArrayRef *out) {
    if (!out) return noErr;
    return detail::presetArray(detail::presetList(table, n, [table, name](int i) { return table[i].*name; }), n, out);
}

// An INSTANCE's own factory list (the instruments' way): names made by make() in the constructor, released when the
// instance goes (after the destructor's body, so after frost::live::gone). list() is GetPresets; p[i] is the preset to
// hand SetAFactoryPresetAsCurrent.
//   frost::au::PresetList<kNumPresets> presets;   ctor: presets.make([](int i) { return presetName(i); });
//   OSStatus GetPresets(CFArrayRef *out) const override { return presets.list(out); }
template <int N>
class PresetList {
public:
    PresetList() = default;
    PresetList(const PresetList &) = delete;
    PresetList &operator=(const PresetList &) = delete;
    ~PresetList() { for (auto &x : p) if (x.presetName) CFRelease(x.presetName); }
    template <class NameOf>
    void make(NameOf &&nameOf) { detail::fillPresets(p, N, nameOf); }
    OSStatus list(CFArrayRef *out) const { if (!out) return noErr; return detail::presetArray(p, N, out); }
    const AUPreset &operator[](int i) const { return p[i]; }
private:
    AUPreset p[N] = {};
};

}  // namespace au
}  // namespace frost
