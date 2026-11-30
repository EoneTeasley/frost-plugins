# THE RECORD'S BEAT GRID, from its split-out drums: the tempo and where a beat falls. A comb of beats is slid over the
# drums' hits for every tempo from 120 to 136 in steps of 0.005; the tempo and first beat that collect the most are it.
#   grid.py <drums stem> [from_s to_s]
# Control: the same search on the comb's best tempo +0.3 collects clearly less (printed).
import sys, numpy as np, soundfile as sf, scipy.signal as sg
y, sr = sf.read(sys.argv[1]); y = y.mean(axis=1) if y.ndim > 1 else y
a = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0; b = float(sys.argv[3]) if len(sys.argv) > 3 else 210.0
lo = sg.sosfilt(sg.butter(4, 150, fs=sr, output="sos"), y)          # the kick
hop = 64; env = np.sqrt(np.convolve(lo * lo, np.ones(hop) / hop, "same"))[::hop]
on = np.maximum(0, np.diff(env, prepend=env[0])); fps = sr / hop
def collect(bpm):
    period = 60 / bpm; best = (-1, 0)
    for ph in np.arange(0, period, 0.002):
        t = np.arange(a + ph, b, period); i = np.round(t * fps).astype(int)
        v = sum(on[np.clip(i + d, 0, len(on) - 1)] for d in (-2, -1, 0, 1, 2)).sum()
        if v > best[0]: best = (v, a + ph)
    return best
coarse = max(((collect(bpm)[0], bpm) for bpm in np.arange(120, 136, 0.05)))
fine = max(((collect(bpm)[0], bpm) for bpm in np.arange(coarse[1] - 0.06, coarse[1] + 0.06, 0.005)))
v, first = collect(fine[1]); wrong = collect(fine[1] + 0.3)[0]
period = 60 / fine[1]; first -= period * np.floor((first) / period)   # the first beat after 0
print(f"tempo {fine[1]:.3f} BPM, a beat every {period * 1000:.2f} ms, a beat at {first:.3f} s; collected {v:.1f} (control, +0.3 BPM: {wrong:.1f})")
