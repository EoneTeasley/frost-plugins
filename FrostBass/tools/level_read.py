#!/usr/bin/env python3
"""FROST FUNK BASS: how even the level is, read the same way on any files: peak, average, the gap between them (crest),
and the spread of 50 ms levels (the quiet tenth, the middle, the loud twentieth).
    uv run --python 3.11 --with numpy --with soundfile python tools/level_read.py <audio> [from_s to_s] [<audio> ...]
A pair of numbers after a file reads only that stretch of it."""
import sys, numpy as np, soundfile as sf
a = sys.argv[1:]; i = 0
while i < len(a):
    p = a[i]; i += 1; y, sr = sf.read(p); y = y.mean(1) if y.ndim > 1 else y
    try: t0, t1 = float(a[i]), float(a[i + 1]); i += 2; y = y[int(t0 * sr):int(t1 * sr)]
    except (IndexError, ValueError): pass
    k = int(0.05 * sr); n = len(y) // k; lev = 10 * np.log10((y[:n * k] ** 2).reshape(n, k).mean(1) + 1e-12); lev = lev[lev > lev.max() - 40]
    pk, rms = 20 * np.log10(np.abs(y).max()), 10 * np.log10((y ** 2).mean())
    print("%-44s peak %6.1f  average %6.1f  crest %4.1f dB   50 ms levels: quiet tenth %6.1f  middle %6.1f  loud twentieth %6.1f" % (p.split("/")[-1][:44], pk, rms, pk - rms, np.percentile(lev, 10), np.median(lev), np.percentile(lev, 95)))
