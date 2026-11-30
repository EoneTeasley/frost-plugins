#!/usr/bin/env python3
"""FROST FUNK BASS: do a part's notes follow the record? For each note of a part, is its pitch the strongest of the
twelve in the record's bass (28-140 Hz, the note and its octave) while it sounds? Printed as a share per stretch of the
song; chance is 1 in 12 (8%).
    uv run --with numpy --with scipy --with soundfile python tools/notes_vs_record.py [part.csv] [--control]
Default part: reference/notes/whole-song-roots.csv against reference/record-bass-stem.flac (the record's bass, split out
by Demucs, half sample rate; for checking only, never to ship). It is conclusive for the ROOTS part only: the other two
share the stem with it. --control reads the tab without its repeats (tools/tab_notes.py --straight), which is three bars
early from the seventh played bar on: it must FAIL, or this check proves nothing. Exit 1 when any stretch that has ten
notes or more is under 60%."""
import sys, os, subprocess, numpy as np, soundfile as sf
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
args = [a for a in sys.argv[1:] if not a.startswith("--")]
if "--control" in sys.argv:
    text = subprocess.run([sys.executable, os.path.join(here, "tab_notes.py"), os.path.join(root, "reference/tab-bass-roots.json"), "81.7", "0.0648", "--straight"], capture_output=True, text=True).stdout
else: text = open(args[0] if args else os.path.join(root, "reference/notes/whole-song-roots.csv")).read()
notes = [tuple(float(x) for x in l.split(",")) for l in text.splitlines() if l[:1].isdigit()]
y, sr = sf.read(os.path.join(root, "reference/record-bass-stem.flac"))
def strongest(a, b):
    seg = y[int(a * sr):int(b * sr)]
    if len(seg) < sr * 0.1: return -1
    N = 1 << 16; sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N)) ** 2; fr = np.fft.rfftfreq(N, 1 / sr); best = (-1, 0)
    for pc in range(12):
        e = 0.0
        for midi in range(22 + (pc - 22) % 12, 49, 12):       # A#0 .. C3: the note and its octave
            f = 440 * 2 ** ((midi - 69) / 12); k = (fr > f * 2 ** (-0.4 / 12)) & (fr < f * 2 ** (0.4 / 12)); e += sp[k].sum()
        if e > best[1]: best = (pc, e)
    return best[0]
step = 24.0; worst = 1.0; print("stretch (s)     notes   right")
for t0 in np.arange(0, y.shape[0] / sr, step):
    part = [n for n in notes if t0 <= n[0] < t0 + step and n[1] - n[0] > 0.2]
    if not part: continue
    right = sum(1 for a, b, k, v in part if strongest(a + 0.03, min(b, a + 0.6)) == int(k) % 12)
    share = right / len(part); print("%5.0f-%-5.0f   %5d   %4.0f%%" % (t0, t0 + step, len(part), 100 * share))
    if len(part) >= 10: worst = min(worst, share)
print("worst stretch with ten notes or more: %.0f%% (chance is 8%%)" % (100 * worst))
sys.exit(0 if worst >= 0.6 else 1)
