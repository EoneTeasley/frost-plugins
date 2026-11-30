"""The GAUNTLET (Gauntlet narrator) listening set for his FL sample library (2026-11-26).

Packs > Samples > 5 Vocals > Gauntlet Narrator Voice Tests:
  0  his 12 announcer lines, dry (Voice booth takes/will/tdm.*), one after another
  1  the same 12 through Frost Vocals' "Gauntlet narrator" starting point (rendered by build/racktest from this folder)
  2  12 of the narrator's lines from his Gauntlet Dark Legacy disc (decoded into the research folder, never the repo)
  3  a reel: 6 narrator lines, a second of quiet, then 6 of his lines through GAUNTLET
  4  file 1 with CLIP 0 (no grit, peakier), 5  file 1 with CLIP 15 (more grit, the narrator's peak-to-loudness): pick by ear
Files 1-5 at ONE loudness (BS.1770, tools/library_set.py's own meter), so an A/B between them is never a loudness
difference; file 0 as loud as its raw peaks allow (its name says how much quieter). Peaks at or under -1 dBFS, 5 ms fades,
44.1 kHz 24-bit stereo. Nothing is played.

Run from the FrostVocals folder: tools/py.sh tools/narrator_set.py <dir of dry takes> <dir of GAUNTLET renders>
  [<dir of CLIP 0 renders> <dir of CLIP 15 renders>]   (renders/out/gauntlet, gauntlet-clip0, gauntlet-clip15)
"""
import os, sys, glob, json
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import library_set as L

OUT = os.path.expanduser("~/Music/FL Samples/5 Vocals/Gauntlet Narrator Voice Tests")
DISC = os.path.expanduser("~/RiderProjects/GAUNTLET_DARK_LEGACY_RESEARCH/PS2/audio-extract/wav")
SR = L.SR
LINES = ["start", "firstBlood-1--1793311447899", "double", "triple", "headshot", "longshot-1--1793313856273", "incoming-nuke",
         "ready-ac130", "leadTaken", "oneMinute", "tied-1--1793311202938", "win"]
NARR = ["voice1-bank/015_hint001", "voice1-bank/010_att2000", "voice1-bank/079_s9056", "voice1-bank/012_coun011",
        "voice2-bank/000_att2005", "voice2-bank/035_coun000", "voice1-bank/000_a5h001a", "voice1-bank/020_hint006",
        "voice1-bank/030_hint018", "voice2-bank/010_att2016", "voice2-bank/020_att2026", "voice1-bank/049_rune011"]

def pick(d, key):
    m = sorted(glob.glob(os.path.join(d, f"tdm.*{key}*.wav")))
    assert m, f"no take matching {key} in {d}"; return m[0]

def tail_trim(x, db=-55):
    a = np.max(np.abs(x), axis=1); th = np.max(a) * 10 ** (db / 20)
    j = len(a) - int(np.argmax(a[::-1] > th)); return x[:min(len(x), j + int(0.05 * SR))]

def joined(paths, gap=0.6):
    parts = []
    for p in paths:
        parts += [tail_trim(L.trim_front(L.load(p))), np.zeros((int(gap * SR), 2))]
    return np.concatenate(parts[:-1])

def main():
    dry_dir, wet_dir = sys.argv[1], sys.argv[2]
    dry = [pick(dry_dir, k) for k in LINES]; wet = [os.path.join(wet_dir, os.path.basename(p)) for p in dry]
    narr = [os.path.join(DISC, n + ".wav") for n in NARR]
    for p in wet + narr: assert os.path.exists(p), p
    A, B, C = joined(dry), joined(wet), joined(narr)
    var = [(lbl, joined([os.path.join(d, os.path.basename(p)) for p in dry])) for lbl, d in zip(
        ["4 Your announcer lines through GAUNTLET with CLIP 0 (no grit).wav", "5 Your announcer lines through GAUNTLET with CLIP 15 (more grit).wav"], sys.argv[3:5])]
    D = np.concatenate([joined(narr[:6]), np.zeros((SR, 2)), joined(wet[:6])])
    # files 1-3 (the A/B that matters: you through GAUNTLET against the narrator) at one loudness, as loud as they reach
    # up to -16 LUFS; the dry takes' raw peaks would hold the whole set at about -23, so file 0 is as loud as IT can be
    # under -1 dBFS (said in its name) rather than pulling the others down
    L.TARGET = round(min([-16.0] + [L.reachable(x) for x in [B, C, joined(narr[:6]), joined(wet[:6])] + [v for _, v in var]]) - 0.05, 1)
    dryT = round(min(L.TARGET, L.reachable(A) - 0.05), 1)
    print("loudness of files 1-5:", L.TARGET, "LUFS; file 0:", dryT)
    os.makedirs(OUT, exist_ok=True)
    for old in glob.glob(os.path.join(OUT, "0 *.wav")): os.remove(old)   # file 0's name carries its loudness
    L.OUT = OUT; rep = []
    t = L.TARGET; L.TARGET = dryT
    quiet = "" if dryT >= t else f" ({t - dryT:.0f} dB quieter, its raw peaks)"
    L.write(f"0 Your announcer lines, dry (before the plugin){quiet}.wav", L.finish(A), rep)
    L.TARGET = t
    L.write("1 Your announcer lines through Frost Vocals - GAUNTLET.wav", L.finish(B), rep)
    L.write("2 The Gauntlet narrator - 12 lines from your Dark Legacy disc.wav", L.finish(C), rep)
    # the reel: each half matched on its own, like the Drugs reel
    half = np.concatenate([L.finish(joined(narr[:6])), np.zeros((SR, 2)), L.finish(joined(wet[:6]))])
    L.write("3 Reel - the narrator, then you through GAUNTLET.wav", half, rep)
    for lbl, v in var: L.write(lbl, L.finish(v), rep)
    json.dump(rep, open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "reference", "measure", "narrator-set.json"), "w"), indent=1)
    for r in rep: print(r)

if __name__ == "__main__":
    main()
