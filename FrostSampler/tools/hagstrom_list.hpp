// The Hagstrom's list AS HE PLAYED IT on 2026-11-23, the one thing in the as-live tests that belongs to that take:
// tools/sessiontest.cpp (the session alone) and tools/rectest.cpp (the session inside the recorder, on its threads) both
// play the 17-minute take against it.
#pragma once
#include "../src/note_list.hpp"

using namespace frostsampler;

enum Control { None, Count, Note, Harmonics, Hands };

// The Hagstrom's list as he played it on 2026-11-23, with the folders its one-shots were filed in.
inline NoteList asPlayed(Control control) {
    NoteList l; l.id = "hagstrom-as-played-2026-11-23"; l.instrument = "Checkerboard Hagstrom: the list as he played it on 2026-11-23";
    auto note = [&](const char *cue, int takes, const char *asks = nullptr) {
        LineInfo li; li.kind = Kind::Note; li.folder = std::string("1 Notes/") + cue; li.name = cue;
        l.add(cue, "", "NOTES", acoustic::noteNumber(asks ? asks : cue), takes, true, li);
    };
    auto other = [&](Kind k, const char *section, const char *folder, const char *name, int takes, int midi = -1) {
        LineInfo li; li.kind = k; li.folder = folder; li.name = name;
        l.add(upper(name), "", section, midi, takes, true, li);
    };
    note("E2", 9, control == Note ? "F2" : nullptr); note("G2", control == Count ? 8 : 9); note("A#2", 9);
    note("C#3", 6); note("D#3", 3); note("C#3", 3); note("D#3", 3);            // he went back and forth
    note("E3", 6); note("G3", 10); note("A#3", 6); note("C#4", 7);
    note("E4", 4); note("G4", 3); note("E4", 3); note("G4", 4);                // and again
    note("A#4", 5); note("C#5", 7); note("E5", 8);
    other(Kind::Muted, "MUTED", "2 Palm mutes", "Palm mute E", 3); other(Kind::Muted, "MUTED", "2 Palm mutes", "Palm mute A", 3);
    other(Kind::Muted, "MUTED", "2 Palm mutes", "Palm mute D", 6);
    other(Kind::Muted, "MUTED", "3 Chk (muted strums)", "Chk down", 3); other(Kind::Muted, "MUTED", "3 Chk (muted strums)", "Chk up", 3);
    other(Kind::Muted, "BODY HITS", "4 Body hits", "Body hit", 18);
    other(Kind::Noise, "NOISES", "5 Noises (squeaks, scrapes, taps)", "Noise", 26);
    other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic E4", 3, 64); other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic A", 3, 69);
    other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic B3", 3, 59); other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic E3", 3, 52);
    other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic E5", 4, 76); other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic B5", 5, 83);
    other(Kind::Harmonic, "HARMONICS", "6 Harmonics", "Harmonic E6", 3, 88);
    return l;
}
