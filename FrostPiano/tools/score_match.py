#!/usr/bin/env python3
"""FROST PIANO: how well a transcription's NOTES follow a recording, whatever piano plays them.
    uv run --with numpy --with scipy python tools/score_match.py <recording.wav> <render A.wav> [<render B.wav> ...]
Each file is cut into 46 ms steps and 88 key-wide bands (A0..C8). Two numbers per render, both 0..1, higher is closer:
    notes   which keys carry the sound at each moment (the bands' pattern, step by step, against the recording's)
    beats   when things are struck (the rise in level, step by step, against the recording's)
The control is the recording against itself shifted a quarter second: what a WRONG score reads on these numbers."""
import sys, numpy as np, scipy.signal as sg, scipy.io.wavfile as wf, warnings
warnings.simplefilter("ignore")
def bands(path, shift=0.0):
    sr, x = wf.read(path); x = x.astype(np.float64) / (32768.0 if x.dtype == np.int16 else 1.0)
    if x.ndim > 1: x = x.mean(1)
    x = x[int(shift * sr):]
    f, t, Z = sg.stft(x, sr, nperseg=8192, noverlap=8192 - 2048); P = np.abs(Z) ** 2
    edges = 440 * 2 ** ((np.arange(21, 110) - 69 - 0.5) / 12)
    return np.array([P[(f >= edges[i]) & (f < edges[i + 1])].sum(0) for i in range(88)]), sr
def score(a, b):
    n = min(a.shape[1], b.shape[1]); a, b = a[:, :n], b[:, :n]
    la, lb = np.log1p(1e4 * a / a.max()), np.log1p(1e4 * b / b.max())
    notes = np.mean([(la[:, i] @ lb[:, i]) / (np.linalg.norm(la[:, i]) * np.linalg.norm(lb[:, i]) + 1e-12) for i in range(n)])
    fa, fb = np.maximum(0, np.diff(la, axis=1)).sum(0), np.maximum(0, np.diff(lb, axis=1)).sum(0)
    return notes, np.corrcoef(fa, fb)[0, 1]
ref, sr = bands(sys.argv[1])
for p in sys.argv[2:]:
    b, s2 = bands(p); assert s2 == sr, "render it at the recording's sample rate"
    print("%-44s notes %.3f   beats %.3f" % (p.split("/")[-1], *score(ref, b)))
print("%-44s notes %.3f   beats %.3f" % ("control: the recording, 0.25 s late", *score(ref, bands(sys.argv[1], 0.25)[0])))
print("%-44s notes %.3f   beats %.3f" % ("control: the recording itself", *score(ref, ref)))
