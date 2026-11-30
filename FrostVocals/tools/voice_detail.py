#!/usr/bin/env python3
"""Second look at a spoken set: each clip's own pitch (median of its voiced frames), how strong a voice an octave
UNDER the pitch is (the f0/2 line against the f0 line, voiced frames), and the late room tail (the fall from 20 to
45 dB under the line's loud level, 1-4 kHz band so the low hum cannot hold it up).
usage: tools/py.sh tools/voice_detail.py <clip.wav> ..."""
import sys, numpy as np, soundfile as sf, librosa, scipy.signal as ss
SR = 16000
def load(p):
    x, sr = sf.read(p, always_2d=True); x = x.mean(1)
    return librosa.resample(x, orig_sr=sr, target_sr=SR) if sr != SR else x
med, sub, tails, hum, wet = [], [], [], [], []
for p in sys.argv[1:]:
    x = load(p)
    f0, vf, vp = librosa.pyin(x, fmin=50, fmax=400, sr=SR, frame_length=2048, hop_length=160)
    ok = vf & np.isfinite(f0) & (vp > 0.15)
    if ok.sum() > 10: med.append(float(np.median(f0[ok])))
    # sub-octave: on voiced frames, |X(f0/2)| vs |X(f0)| from a 4096-pt spectrum around the frame
    for i in np.where(ok)[0][::4]:
        a = i * 160 - 2048
        if a < 0 or a + 4096 > len(x): continue
        X = np.abs(np.fft.rfft(x[a:a + 4096] * np.hanning(4096))); fq = np.fft.rfftfreq(4096, 1 / SR)
        def at(f):
            m = (fq > f * 0.94) & (fq < f * 1.06); return X[m].max() if m.any() else 1e-9
        sub.append(20 * np.log10(at(f0[i] / 2) / at(f0[i]) + 1e-12))
    # late tail
    y = ss.sosfilt(ss.butter(4, [1000, 4000], btype="band", fs=SR, output="sos"), x)
    h = 80; k = len(y) // h; e = 10 * np.log10(np.mean(y[:k * h].reshape(k, h) ** 2, 1) + 1e-20)
    loud = np.percentile(e, 97); last = np.where(e > loud - 10)[0]
    hum.append(float(np.percentile(e, 3) - loud))
    if len(last):
        j = last[-1]; seg = e[j:]
        # how loud the room is just after the last word: mean level 100-400 ms after it, under the loud level
        if len(seg) > 80: wet.append(float(10 * np.log10(np.mean(10 ** (seg[20:80] / 10))) - loud))
        s1 = np.where(seg < loud - 20)[0]; s2 = np.where(seg < loud - 45)[0]
        if len(s1) and len(s2) and s2[0] > s1[0] + 4:
            t = np.arange(s1[0], s2[0]) * h / SR; sl = np.polyfit(t, seg[s1[0]:s2[0]], 1)[0]
            tails.append(-60 / sl)
med = np.array(med); sub = np.array(sub); tails = np.array(tails)
print(f"clips {len(sys.argv)-1}: {len(med)} with pitch, per-clip pitch median {np.median(med):.0f} Hz (p10 {np.percentile(med,10):.0f}, p90 {np.percentile(med,90):.0f})")
print(f"  octave-under line vs pitch line: median {np.median(sub):.1f} dB (p75 {np.percentile(sub,75):.1f}, share over -12 dB {np.mean(sub>-12):.2f})")
print(f"  late tail (-20 to -45 dB, 1-4 kHz) RT60: {len(tails)} clips, median {np.median(tails):.2f} s (p25 {np.percentile(tails,25):.2f}, p75 {np.percentile(tails,75):.2f})")
print(f"  room after the last word (100-400 ms, 1-4 kHz) under the loud level: median {np.median(wet):.1f} dB (p25 {np.percentile(wet,25):.1f}, p75 {np.percentile(wet,75):.1f}), {len(wet)} clips")
print(f"  quietest 3% of each clip under its loud level: median {np.median(hum):.1f} dB")
