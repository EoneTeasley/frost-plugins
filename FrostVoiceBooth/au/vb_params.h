// FROST VOICE BOOTH: what the window and the audio side say to each other (private Audio Unit properties). No knobs: the
// booth's page is the whole interface, and where you are in it is the booth's own business (its server keeps the takes).
#pragma once
#include <cstdint>

// write a uint32: 1 = start a take, 2 = stop it (the WAV is written), 3 = the take was sent, delete its file
constexpr uint32_t kVbCommandProperty = 70240;
enum : uint32_t { kVbStart = 1, kVbStop = 2, kVbClear = 3 };

// read ~20 times a second by the window
constexpr uint32_t kVbStatusProperty = 70241;
struct VbStatus {
    int32_t state;        // voicebooth::State: 0 idle, 1 recording, 2 finishing, 3 done, 4 failed
    int32_t channels;     // the finished take's: 1 or 2
    double seconds;       // the take's length so far
    float peak;           // the take's peak, 0..1
    float level;          // the input's peak since the last read, 0..1 (the page's meter)
    double sinceAudio;    // seconds since FL last sent this track a block
    uint64_t dropped;     // frames lost because the disk fell behind (0 always, so far)
    char path[1024];      // the finished WAV (state 3)
    char why[256];        // why it stopped or failed, in words
};

#define kVbViewFactoryClass "FrostVoiceBoothViewFactory_1"
