#!/usr/bin/env python3
"""Each line's speaking pitch, two ways that fail differently:
  A) pyin, 64 ms frames (short enough for speech), its own voicing decision;
  B) harmonic sum: for every loud 64 ms frame, the f0 in 60-400 Hz whose first 6 harmonics hold the most energy
     (sub-harmonic summation with 0.85^k weights), median per line.
usage: tools/py.sh tools/voice_pitch.py <clip.wav> ...     prints per-set medians and the share of lines where A and B agree within 1.5 semitones"""
import sys, numpy as np, soundfile as sf, librosa
SR = 16000
A, B, agree, both = [], [], [], []
cand = 60 * 2 ** (np.arange(0, 12 * np.log2(400 / 60) * 4) / 48)   # quarter-semitone grid
for p in sys.argv[1:]:
    x, sr = sf.read(p, always_2d=True); x = x.mean(1)
    if sr != SR: x = librosa.resample(x, orig_sr=sr, target_sr=SR)
    f0, vf, vp = librosa.pyin(x, fmin=60, fmax=400, sr=SR, frame_length=1024, hop_length=160)
    ok = vf & np.isfinite(f0)
    a = float(np.median(f0[ok])) if ok.sum() >= 5 else np.nan
    fr = librosa.util.frame(np.pad(x, (512, 512)), frame_length=1024, hop_length=160).T
    e = np.mean(fr ** 2, 1); loud = e > np.percentile(e, 99) * 10 ** (-20 / 10)
    X = np.abs(np.fft.rfft(fr[loud] * np.hanning(1024), n=4096, axis=1)); fq = np.fft.rfftfreq(4096, 1 / SR)
    S = np.zeros((len(X), len(cand)))
    for k in range(1, 7):
        idx = np.clip(np.round(cand * k / (SR / 4096)).astype(int), 0, X.shape[1] - 1)
        S += 0.85 ** (k - 1) * np.log1p(X[:, idx] * 50)
    b = float(np.median(cand[np.argmax(S, 1)])) if len(S) else np.nan
    A.append(a); B.append(b)
    if np.isfinite(a) and np.isfinite(b):
        agree.append(abs(12 * np.log2(a / b)) < 1.5)
        if agree[-1]: both.append(np.sqrt(a * b))
A, B = np.array(A), np.array(B)
fa, fb = A[np.isfinite(A)], B[np.isfinite(B)]
print(f"  {len(A)} lines | pyin: {len(fa)} lines, median {np.median(fa):.0f} Hz (p25 {np.percentile(fa,25):.0f}, p75 {np.percentile(fa,75):.0f}) | harmonic sum: median {np.median(fb):.0f} Hz (p25 {np.percentile(fb,25):.0f}, p75 {np.percentile(fb,75):.0f}) | agree {np.mean(agree):.2f} of {len(agree)}")
if both: print(f"  lines where both agree: {len(both)}, median {np.median(both):.0f} Hz (p25 {np.percentile(both,25):.0f}, p75 {np.percentile(both,75):.0f})")
