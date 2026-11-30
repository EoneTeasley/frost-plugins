#!/usr/bin/env python3
"""Peak over loudness per line (2026-11-26): each file's sample peak (dBFS) minus its BS.1770 loudness (tools/library_set.py's
meter), the number the Gauntlet narrator's lines hold at about 5.6 dB and his dry takes at about 15.8.
usage: tools/py.sh tools/voice_plr.py <clip.wav> ...   prints median, p25, p75 and the count"""
import os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import library_set as L
v = []
for p in sys.argv[1:]:
    x = L.load(p); l = L.lufs(x, L.SR)
    if not np.isfinite(l): continue
    v.append(20 * np.log10(np.max(np.abs(x)) + 1e-12) - l)
v = np.array(v)
print(f"  peak over loudness: median {np.median(v):.1f} dB (p25 {np.percentile(v,25):.1f}, p75 {np.percentile(v,75):.1f}) over {len(v)} lines")
