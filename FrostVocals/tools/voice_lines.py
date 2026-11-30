#!/usr/bin/env python3
"""Line by line (2026-11-26, review): each file's BS.1770 loudness (tools/library_set.py's meter), how far apart the
lines sit (standard deviation, p10, p90), and how hard each line starts: the peak of its first 60 ms after it rises
out of silence against the peak of the rest of the line (0 dB = it starts at full level).
usage: tools/py.sh tools/voice_lines.py <clip.wav> ..."""
import os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import library_set as L
lv, st = [], []
for p in sys.argv[1:]:
    x = L.load(p); l = L.lufs(x, L.SR)
    if not np.isfinite(l): continue
    lv.append(l); a = np.max(np.abs(x), axis=1); th = np.max(a) * 10 ** (-40 / 20)
    i = int(np.argmax(a > th)); n = int(0.06 * L.SR)
    if i + n < len(a): st.append(20 * np.log10(np.max(a[i:i + n]) / np.max(a[i + n:]) + 1e-12))
lv = np.array(lv); st = np.array(st)
print(f"  {len(lv)} lines: loudness mean {lv.mean():.1f} LUFS, sd {lv.std():.1f} LU (p10 {np.percentile(lv,10):.1f}, p90 {np.percentile(lv,90):.1f}) | first 60 ms under the rest: median {np.median(st):.1f} dB")
