# Median 808 front, cycle by cycle, over the hits that start from silence ("fresh") or from a dip inside a held note
# ("dip"). Cycle 0 = the first cycle at half the held level or more. Prints level vs held, pitch in cents, cycle time.
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
x, sr = load(sys.argv[1])
k = int(sr / 300); lp = np.convolve(np.convolve(x, np.ones(k) / k, 'same'), np.ones(k) / k, 'same')
z = np.where((lp[:-1] <= 0) & (lp[1:] > 0))[0]
cyc = [(a, b) for a, b in zip(z[:-1], z[1:]) if b - a > sr / 200]
ct = np.array([a / sr for a, b in cyc]); hz = np.array([sr / (b - a) for a, b in cyc]); pk = np.array([np.abs(x[a:b]).max() for a, b in cyc])
fr = int(0.01 * sr); lev = np.array([20 * np.log10(np.sqrt(np.mean(x[i:i + fr] ** 2)) + 1e-9) for i in range(0, len(x) - fr, fr)])
for kind in ("fresh", "dip"):
    rows = []
    for i in range(10, len(lev) - 60):
        prev = lev[i - 10:i]
        fresh = lev[i] > -30 and prev.max() < -40
        dip = lev[i] > -30 and prev.min() > -40 and prev.min() < np.median(lev[i + 30:i + 60]) - 6 and lev[i - 1] < lev[i] - 1.5 and prev.argmin() >= 7
        if not (fresh if kind == "fresh" else dip): continue
        t = i * 0.01; m = (ct > t + 0.3) & (ct < t + 0.6)
        if m.sum() < 5: continue
        held = np.median(pk[m]); f0 = np.median(hz[m])
        j = np.where((ct > t - 0.06) & (pk >= 0.5 * held))[0]
        if not len(j): continue
        j = j[0]; rows.append([(pk[j + c] / held, 1200 * np.log2(hz[j + c] / f0), ct[j + c] - ct[j]) for c in range(-3, 8) if 0 <= j + c < len(ct)])
    rows = [r for r in rows if len(r) == 11]
    print(f"{kind}: {len(rows)} hits")
    if rows:
        a = np.array(rows)
        for c in range(11): print(f"  cycle {c-3:+d}  t {np.median(a[:,c,2])*1000:+5.0f} ms  level {np.median(a[:,c,0]):5.2f}  pitch {np.median(a[:,c,1]):+5.0f}c")
