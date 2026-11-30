# HOW FAR DOES THE RECORD DRIFT OFF ITS GRID? The record is played, not clicked: its beat wanders against one tempo.
# For each stretch, every drum hit (a jump in the drums stem's loudness, 2 ms steps) within 40 ms of a sixteenth of the
# grid (128.105 BPM, beat 1 at 0.014 s) is read, and the stretch's offset is the median of (hit - sixteenth), ms, minus
# what the same reading gives on a click track that sits exactly on the grid (the tool's own lag; the CONTROL). A
# positive offset means the record plays LATER than the grid there.
#   drift.py <drums stem.wav>
# Nothing is played.
import sys, numpy as np, soundfile as sf
BPM, BEAT0 = 128.105, 0.014; SIX = 60 / BPM / 4
STRETCH = [("hook", 44.0, 56.0), ("run", 132.0, 144.0), ("outro", 192.0, 212.0)]
def hits(x, sr, a, b):
    y = x[int(a * sr):int(b * sr)]; hop = int(0.002 * sr); w = int(0.004 * sr)
    e = np.array([np.sqrt(np.mean(y[k:k + w] ** 2)) + 1e-9 for k in range(0, len(y) - w, hop)]); d = np.diff(20 * np.log10(e))
    out = []; k = 0; floor = np.percentile(e, 60)
    while k < len(d):
        if d[k] > 6 and e[k + 1] > floor: out.append(a + ((k + 1) * hop + w / 2) / sr); k += 25   # one hit, then 50 ms deaf (the step is hop/sr: 88 samples is 1.995 ms, not 2)
        else: k += 1
    return np.array(out)
def offset(x, sr, a, b):
    t = hits(x, sr, a, b); g = BEAT0 + np.round((t - BEAT0) / SIX) * SIX; d = (t - g) * 1000; d = d[np.abs(d) < 40]
    return np.median(d), len(d)
x, sr = sf.read(sys.argv[1]); x = x.mean(axis=1) if x.ndim > 1 else x
click = np.zeros_like(x); n = int(0.003 * sr)
for k in range(int((len(x) / sr - BEAT0) / (SIX * 4))):   # a 3 ms burst on every beat of the grid
    s = int(round((BEAT0 + k * 4 * SIX) * sr)); click[s:s + n] += np.random.default_rng(k).standard_normal(len(click[s:s + n])) * 0.5
for name, a, b in STRETCH:
    rec, nr = offset(x, sr, a, b); ctl, nc = offset(click, sr, a, b)
    print(f"{name:5s} {a:5.0f}-{b:3.0f} s: the record {rec:+5.1f} ms ({nr} hits), the click on the grid {ctl:+4.1f} ({nc}): the record is {rec - ctl:+5.1f} ms off the grid")
