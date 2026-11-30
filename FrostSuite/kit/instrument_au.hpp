#pragma once
// FROST SUITE KIT: the one instrument Audio Unit base (SUITE.md rule 1). Frost Chip, Look At Me and Frost Water Harp
// each pasted the same ~40 lines before 2026-11-22; a Frost instrument now derives from this and keeps only what is
// its own (its engine, presets, properties, window and Render).
//
//   class ChipAU : public frost::InstrumentAU<> {
//   public:
//       explicit ChipAU(AudioComponentInstance au)
//           : InstrumentAU(au, /*outputs*/ 1 + kKitOuts, /*tail s*/ 4.0, /*cc1 is the mod wheel*/ true) { ... }
//       ...  Initialize / Reset call notes.clear(); Render calls notes.drain(ev) and acts on ev[0..ne) by frame
//   };
//   AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, ChipAU)
//
// What the base gives (each the same as the three plugins had it):
//   CanScheduleParameters() false; StreamFormatWritable() only while not initialized; SupportedNumChannels {0,1},{0,2}
//   (no input, mono or stereo out); GetLatency() 0; SupportsTail() true; GetTailTime() the tail given to the
//   constructor (a plugin may still override it).
//   The locked note queue `notes` (frost::NoteQueue) and the MIDI handlers that fill it: note on (velocity 0 = off), note
//   off, pitch wheel (a = lsb, b = msb), CC 120/123 = all off, all notes off, all sound off, StartNote/StopNote. CC 1
//   becomes a NoteEvent::Mod only when the constructor says the plugin takes the mod wheel (Chip, Water Harp yes; Look
//   At Me no: it ignores CC 1). Notes arrive from two threads (the host's and the window's), so they wait in the queue
//   and the plugin acts on them only inside Render, at their sample.
//   monoOrStereoOutputs(count): Initialize's check that each of the first `count` outputs has one or two channels.
//   From kit/au_effect.hpp (included here): frost::fillParamInfo, the GetParameterInfo body; frost::au::PresetList<N>,
//   the instance's own factory list (made in the constructor, released with the instance; list() is GetPresets).
//
// Build against ../../FrostSuite/third_party/AudioUnitSDK, with MusicDeviceBase.cpp and AUMIDIBase.cpp in the build.
#include "AudioUnitSDK.h"
#include "au_effect.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace frost {

// One key event, stamped with its sample in the buffer. kind is a NoteEvent::Kind; a and b are its two bytes.
struct NoteEvent {
    enum Kind : UInt8 { On = 0, Off, Bend, Mod, AllOff };   // Bend: a = lsb, b = msb. Mod: a = the wheel (0-127)
    UInt32 frame;
    UInt8 kind, a, b;
};

// A small spin-locked queue: push() from any thread, drain() from Render. A full queue drops the new event.
template <int Max = 256>
class NoteQueue {
public:
    enum { kMaxEvents = Max };
    void push(NoteEvent e) { lock(); if (count < Max) queue[count++] = e; unlock(); }
    void clear() { lock(); count = 0; unlock(); }
    // takes every waiting event into ev, empties the queue, and sorts ev by frame keeping the order of equal frames;
    // returns how many
    int drain(NoteEvent (&ev)[Max]) {
        int ne;
        lock(); ne = count; for (int i = 0; i < ne; i++) ev[i] = queue[i]; count = 0; unlock();
        for (int i = 1; i < ne; i++) {
            NoteEvent e = ev[i]; int j = i - 1;
            while (j >= 0 && ev[j].frame > e.frame) { ev[j + 1] = ev[j]; j--; }
            ev[j + 1] = e;
        }
        return ne;
    }
private:
    void lock() { while (flag.test_and_set(std::memory_order_acquire)) {} }
    void unlock() { flag.clear(std::memory_order_release); }
    NoteEvent queue[Max];
    int count = 0;
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
};

inline constexpr AUChannelInfo kInstrumentIO[] = {{0, 1}, {0, 2}};

template <class Base = ausdk::MusicDeviceBase>
class InstrumentAU : public Base {
public:
    InstrumentAU(AudioComponentInstance au, UInt32 outputs, Float64 tailSeconds, bool takesModWheel)
        : Base(au, 0, outputs), tail(tailSeconds), modWheel(takesModWheel) {}

    bool CanScheduleParameters() const override { return false; }
    bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override { return !this->IsInitialized(); }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return au::channelTable(kInstrumentIO, out); }
    Float64 GetLatency() override { return 0; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return tail; }

    OSStatus HandleNoteOn(UInt8, UInt8 note, UInt8 vel, UInt32 frame) override {
        notes.push({frame, (UInt8)(vel ? NoteEvent::On : NoteEvent::Off), note, vel}); return noErr;
    }
    OSStatus HandleNoteOff(UInt8, UInt8 note, UInt8, UInt32 frame) override { notes.push({frame, NoteEvent::Off, note, 0}); return noErr; }
    OSStatus HandlePitchWheel(UInt8, UInt8 lsb, UInt8 msb, UInt32 frame) override { notes.push({frame, NoteEvent::Bend, lsb, msb}); return noErr; }
    OSStatus HandleControlChange(UInt8, UInt8 cc, UInt8 value, UInt32 frame) override {
        if (cc == 1) { if (modWheel) notes.push({frame, NoteEvent::Mod, value, 0}); }
        else if (cc == 120 || cc == 123) notes.push({frame, NoteEvent::AllOff, 0, 0});
        return noErr;
    }
    OSStatus HandleAllNotesOff(UInt8) override { notes.push({0, NoteEvent::AllOff, 0, 0}); return noErr; }
    OSStatus HandleAllSoundOff(UInt8) override { notes.push({0, NoteEvent::AllOff, 0, 0}); return noErr; }
    OSStatus StartNote(MusicDeviceInstrumentID, MusicDeviceGroupID, NoteInstanceID *outId, UInt32 frame,
                       const MusicDeviceNoteParams &p) override {
        int note = (int)std::lround(p.mPitch), vel = (int)std::lround(p.mVelocity);
        note = std::min(127, std::max(0, note)); vel = std::min(127, std::max(0, vel));
        if (outId) *outId = (NoteInstanceID)note;
        notes.push({frame, (UInt8)(vel ? NoteEvent::On : NoteEvent::Off), (UInt8)note, (UInt8)vel});
        return noErr;
    }
    OSStatus StopNote(MusicDeviceGroupID, NoteInstanceID id, UInt32 frame) override {
        notes.push({frame, NoteEvent::Off, (UInt8)(id & 127), 0}); return noErr;
    }

protected:
    // Initialize's first check: each of the first `count` outputs has one or two channels (the instruments' own rule;
    // Frost Chip checks every output, its main and its drum outs: monoOrStereoOutputs(Outputs().GetNumberOfElements()))
    OSStatus monoOrStereoOutputs(UInt32 count) {
        for (UInt32 o = 0; o < count; o++) {
            UInt32 ch = this->Output(o).GetStreamFormat().mChannelsPerFrame;
            if (ch < 1 || ch > 2) return kAudioUnitErr_FormatNotSupported;
        }
        return noErr;
    }

    using Event = NoteEvent;
    enum { kMaxEvents = NoteQueue<>::kMaxEvents };
    NoteQueue<> notes;

private:
    Float64 tail;
    bool modWheel;
};

}  // namespace frost
