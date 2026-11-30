#!/usr/bin/env python3
"""FROST PIANO: where two recordings differ in "air", band by band. For diagnosing what an ear hears, not a gate.
    uv run --with numpy --with scipy python tools/air.py <recording.wav> <ours.wav>
For each band, for each file:
    level   the band's share of the whole sound, dB
    apart   how different left and right are in that band (0 = the same on both sides, 1 = unrelated): width
    stays   how far the band's level drops between strikes, dB (10th percentile of its 50 ms levels under its median):
            a small drop means something keeps sounding between the notes (a room, a pedal, hiss); a big one means dry
    top     its loudest moments over its median, dB: how hard the strikes poke out"""
import sys, numpy as np, scipy.signal as sg, scipy.io.wavfile as wf, warnings
warnings.simplefilter("ignore")
BANDS = [("bass 60-250", 60, 250), ("low mid 250-1k", 250, 1000), ("mid 1-3k", 1000, 3000), ("presence 3-6k", 3000, 6000), ("top 6-9k", 6000, 9000), ("air 9-16k", 9000, 16000)]
def load(p):
    sr, x = wf.read(p); x = x.astype(np.float64) / (32768.0 if x.dtype == np.int16 else 1.0)
    return sr, (x if x.ndim > 1 else np.stack([x, x], 1))
def rows(p, seconds):
    sr, x = load(p); x = x[:int(seconds * sr)]; total = (x ** 2).mean(); out = []
    for name, lo, hi in BANDS:
        sos = sg.butter(4, [lo, min(hi, sr / 2 * 0.98)], btype="band", fs=sr, output="sos")
        y = sg.sosfiltfilt(sos, x, axis=0); k = int(0.05 * sr); n = len(y) // k
        lev = 10 * np.log10((y[:n * k] ** 2).mean(1).reshape(n, k).mean(1) + 1e-14)
        out.append((10 * np.log10((y ** 2).mean() / total + 1e-14), 1 - abs(np.corrcoef(y[:, 0], y[:, 1])[0, 1]), np.median(lev) - np.percentile(lev, 10), np.percentile(lev, 98) - np.median(lev)))
    return out
sr, a = load(sys.argv[1]); secs = len(a) / sr - 0.3
A, B = rows(sys.argv[1], secs), rows(sys.argv[2], secs)
print("%-16s | %-31s | %-31s" % ("", "the recording", "ours"))
print("%-16s | %6s %6s %6s %6s    | %6s %6s %6s %6s" % ("band", "level", "apart", "stays", "top", "level", "apart", "stays", "top"))
for (name, _, _), r, o in zip(BANDS, A, B):
    print("%-16s | %6.1f %6.2f %6.1f %6.1f    | %6.1f %6.2f %6.1f %6.1f" % (name, *r, *o))
