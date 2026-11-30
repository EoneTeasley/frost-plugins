# The median front of every 808 hit in a file: per 10 ms after the hit reaches half its held level, the level (vs held)
# and the pitch in cents off the held pitch. Hits found where the 10 ms level rises through -30 dB, or dips 8+ dB and back.
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
x, sr = load(sys.argv[1]); t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 0; t1 = float(sys.argv[3]) if len(sys.argv) > 3 else len(x) / sr
x = x[int(t0 * sr):int(t1 * sr)]
k = int(sr / 300); lp = np.convolve(np.convolve(x, np.ones(k) / k, 'same'), np.ones(k) / k, 'same')
z = np.where((lp[:-1] <= 0) & (lp[1:] > 0))[0]
cyc = [(a, b) for a, b in zip(z[:-1], z[1:]) if b - a > sr / 200]
ct = np.array([(a + b) / 2 / sr for a, b in cyc]); hz = np.array([sr / (b - a) for a, b in cyc]); pk = np.array([np.abs(x[a:b]).max() for a, b in cyc])
fr = int(0.01 * sr); lev = np.array([20 * np.log10(np.sqrt(np.mean(x[i:i + fr] ** 2)) + 1e-9) for i in range(0, len(x) - fr, fr)])
ons = [i for i in range(3, len(lev)) if lev[i] > -30 and (lev[i - 3:i].max() < -30 or lev[i - 3:i].min() < lev[i] - 8 and lev[i-1] < lev[i])]
ons = [o for j, o in enumerate(ons) if j == 0 or o - ons[j - 1] > 20]
bins = {}
for o in ons:
    t = o * 0.01; m = (ct > t + 0.25) & (ct < t + 0.6)
    if m.sum() < 5: continue
    held = np.median(pk[m]); f0 = np.median(hz[m])
    w = (ct > t - 0.1) & (ct < t + 0.4)
    if not w.any(): continue
    half = ct[w][np.argmax(pk[w] >= 0.5 * held)]
    for c, h, p in zip(ct[w], hz[w], pk[w]):
        b = int(round((c - half) / 0.01))
        if -4 <= b <= 15: bins.setdefault(b, []).append((p / held, 1200 * np.log2(h / f0)))
print(f"{len(ons)} hits")
for b in sorted(bins):
    a = np.array(bins[b]); print(f"{b*10:+4d} ms  level {np.median(a[:,0]):5.2f}  pitch {np.median(a[:,1]):+5.0f}c  (n {len(a)})")
