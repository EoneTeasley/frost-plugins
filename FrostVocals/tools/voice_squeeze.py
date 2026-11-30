#!/usr/bin/env python3
"""How squeezed a spoken voice is, read where speech is (not across the gaps between one-word lines):
  short crest  = peak over RMS inside 50 ms frames, median over the frames within 12 dB of the line's loudest;
  loud spread  = 90th - 10th percentile of the 50 ms levels within 20 dB of the line's loudest (how evenly it holds).
usage: tools/py.sh tools/voice_squeeze.py <clip.wav> ..."""
import sys, numpy as np, soundfile as sf, librosa
cr, sp = [], []
for p in sys.argv[1:]:
    x, sr = sf.read(p, always_2d=True); x = x.mean(1)
    if sr != 16000: x = librosa.resample(x, orig_sr=sr, target_sr=16000)
    fr = librosa.util.frame(x, frame_length=800, hop_length=400).T
    r = 10 * np.log10(np.mean(fr ** 2, 1) + 1e-20); pk = 20 * np.log10(np.max(np.abs(fr), 1) + 1e-10); top = r.max()
    cr += list((pk - r)[r > top - 12]); L = r[r > top - 20]
    if len(L) >= 5: sp.append(np.percentile(L, 90) - np.percentile(L, 10))
print(f"  {len(sys.argv)-1} lines: short crest median {np.median(cr):.2f} dB (p25 {np.percentile(cr,25):.2f}, p75 {np.percentile(cr,75):.2f}); loud spread median {np.median(sp):.2f} dB")
