// Made by tools/frtest --calibrate: each thing's make-up gain, so switching it on keeps about the same loudness
// (pink noise at -18 dBFS through it alone, measured with a rough loudness weighting). Do not edit by hand.
static const float kTVGain[8] = {2.4291f, 2.1982f, 1.4076f, 1.7064f, 1.6547f, 2.0430f, 1.3886f, 2.5114f};
static const float kConsoleGain[8] = {2.0657f, 1.5016f, 1.2782f, 1.2338f, 1.2895f, 1.1965f, 0.9969f, 1.0000f};
static const float kPlayerGain[3] = {1.1745f, 1.2613f, 1.0319f};
