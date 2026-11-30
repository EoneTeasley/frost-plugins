#!/usr/bin/env python3
"""Where the voice stops: print the level every 100 ms after each of the biggest stops, mid and side, and by band.
usage: tools/py.sh tools/gaps.py <stereo vocal wav> [n]"""
import sys, numpy as np, soundfile as sf, scipy.signal as ss
x, sr = sf.read(sys.argv[1], always_2d=True); n = int(sys.argv[2]) if len(sys.argv) > 2 else 8
M = x.mean(axis=1); S = (x[:, 0]-x[:, 1])/2
def env(v, hop=0.05):
    k = int(sr*hop); m = len(v)//k
    return 20*np.log10(np.sqrt(np.mean(v[:m*k].reshape(m, k)**2, axis=1))+1e-9)
e = env(M); es = env(S)
lo = env(ss.sosfilt(ss.butter(4, 800, btype="low", fs=sr, output="sos"), M)); hi = env(ss.sosfilt(ss.butter(4, 2500, btype="high", fs=sr, output="sos"), M))
top = np.percentile(e, 95); cand = []
for i in range(4, len(e)-50):
    if e[i] > top-6:
        seg = e[i+1:i+50]
        # longest run after i where nothing comes back within 10 dB of e[i]
        back = np.where(seg > e[i]-10)[0]; run = back[0] if len(back) else len(seg)
        # require a real stop: 3 frames later already 10 dB down
        if run <= 3:
            j = i+run+1; seg2 = e[j:j+50]; back2 = np.where(seg2 > e[j]+3)[0]; r2 = back2[0] if len(back2) else len(seg2)
            if r2 >= 16: cand.append((r2, i, j))
cand.sort(reverse=True); used = []; rows = []
for r2, i, j in cand:
    if all(abs(i-u) > 40 for u in used):
        used.append(i); rows.append((i, j, r2))
    if len(rows) >= n: break
for i, j, r2 in sorted(rows):
    r2 = min(r2, 36)
    sl = np.polyfit(np.arange(4, r2)*0.05, e[j+4:j+r2], 1)[0] if r2 > 10 else float("nan")
    print(f"stop at {i*0.05:6.2f}s  voice {e[i]:.1f} dB, quiet for {r2*0.05:.2f}s, late slope {sl:.1f} dB/s (RT60 {-60/sl:.1f}s)")
    print("   mid :", " ".join(f"{v-e[i]:5.1f}" for v in e[j:j+r2:2]))
    print("   side:", " ".join(f"{v-e[i]:5.1f}" for v in es[j:j+r2:2]))
    print("   <800:", " ".join(f"{v-e[i]:5.1f}" for v in lo[j:j+r2:2]))
    print("  >2.5k:", " ".join(f"{v-e[i]:5.1f}" for v in hi[j:j+r2:2]))
