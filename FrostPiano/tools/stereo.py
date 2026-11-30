#!/usr/bin/env python3
"""FROST PIANO: what KIND of stereo a recording has. For diagnosing what an ear hears, not a gate.
    uv run --with numpy --with scipy python tools/stereo.py <recording.wav> [<its notes.csv>]
1  side over mid, band by band: how much of the sound is "difference between the sides"
2  is one side a LATE copy of the other (a Haas / doubling effect)? the lag where left and right agree best, over time:
   a steady non-zero lag is a fixed delay, a wandering one is a chorus, zero is plain panning or a real stereo pair
3  is one side TUNED differently from the other? the pitch of strong steady overtones read on each side
4  with notes: where each KEY sits left to right (its level on the two sides just after it is struck)"""
import sys, numpy as np, scipy.signal as sg, scipy.io.wavfile as wf, warnings
warnings.simplefilter("ignore")
sr, x = wf.read(sys.argv[1]); x = x.astype(np.float64) / (32768.0 if x.dtype == np.int16 else 1.0)
L, R = x[:, 0], x[:, 1]; M, Sd = (L + R) / 2, (L - R) / 2
print("1  side over mid (dB), and how alike the two sides are (1 = the same)")
for name, lo, hi in [("60-250", 60, 250), ("250-1k", 250, 1000), ("1-3k", 1000, 3000), ("3-6k", 3000, 6000), ("6-9k", 6000, 9000)]:
    sos = sg.butter(4, [lo, hi], btype="band", fs=sr, output="sos"); m, s = sg.sosfiltfilt(sos, M), sg.sosfiltfilt(sos, Sd)
    l, r = sg.sosfiltfilt(sos, L), sg.sosfiltfilt(sos, R)
    print("   %-7s side/mid %6.1f dB   alike %5.2f   left/right level %+5.1f dB" % (name, 10 * np.log10((s ** 2).mean() / (m ** 2).mean()), np.corrcoef(l, r)[0, 1], 10 * np.log10((l ** 2).mean() / (r ** 2).mean())))
print("2  the lag (ms, + = right is late) where the sides agree best, in 1 s steps, band 300-3000 Hz, and how well they agree there")
sos = sg.butter(4, [300, 3000], btype="band", fs=sr, output="sos"); l, r = sg.sosfiltfilt(sos, L), sg.sosfiltfilt(sos, R)
lags = []; maxlag = int(0.03 * sr)
for t in range(0, int(len(l) / sr) - 1, 1):
    a, b = l[t * sr:(t + 1) * sr], r[t * sr:(t + 1) * sr]
    c = sg.correlate(b, a, mode="full"); mid = len(a) - 1; seg = c[mid - maxlag:mid + maxlag + 1]
    k = np.argmax(seg) - maxlag; lags.append((k / sr * 1000, seg.max() / np.sqrt((a ** 2).sum() * (b ** 2).sum()), c[mid] / np.sqrt((a ** 2).sum() * (b ** 2).sum())))
lg = np.array(lags)
print("   lag ms: " + " ".join("%+.1f" % v for v in lg[:, 0]))
print("   agreement at that lag: median %.2f; at no lag: median %.2f" % (np.median(lg[:, 1]), np.median(lg[:, 2])))
print("3  pitch of steady overtones on each side (cents from the nearest note), 2 s windows")
names = "C C# D D# E F F# G G# A A# B".split()
for t0 in (0.0, 2.3, 7.3, 30.8):
    out = []
    for midi in (48, 55, 60, 67, 72):
        f0 = 440 * 2 ** ((midi - 69) / 12); res = []
        for ch in (L, R):
            seg = ch[int(t0 * sr):int((t0 + 2) * sr)]; N = 1 << 21
            sp = np.abs(np.fft.rfft(seg * np.blackman(len(seg)), N)); fr = np.fft.rfftfreq(N, 1 / sr)
            k = (fr > f0 * 2 ** (-45 / 1200)) & (fr < f0 * 2 ** (45 / 1200)); res.append(1200 * np.log2(fr[k][np.argmax(sp[k])] / f0))
        out.append("%s%d L%+.0f R%+.0f" % (names[midi % 12], midi // 12 - 1, res[0], res[1]))
    print("   %4.1f s: " % t0 + "   ".join(out))
if len(sys.argv) > 2:
    import csv
    rows = [(float(r[0]), int(r[2])) for r in csv.reader(open(sys.argv[2])) if not r[0].startswith("start")]
    by = {}
    for t, key in rows:
        f0 = 440 * 2 ** ((key - 69) / 12); a = int((t + 0.01) * sr); b = a + int(0.12 * sr)
        if b >= len(L): continue
        w = np.hanning(b - a); n = np.arange(b - a); e = np.exp(-2j * np.pi * f0 * n / sr) * w
        pl, pr = abs((L[a:b] * e).sum()), abs((R[a:b] * e).sum())
        by.setdefault(key, []).append(20 * np.log10((pl + 1e-9) / (pr + 1e-9)))
    print("4  each key's level left over right just after it is struck, dB (+ = left), median of its strikes")
    print("   " + "  ".join("%s%d %+.1f" % (names[k % 12], k // 12 - 1, np.median(v)) for k, v in sorted(by.items()) if len(v) >= 8))
