# One note's front: each cycle's length (-> Hz, cents off the settled pitch) and peak, from the zero crossings.
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
x, sr = load(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3]); settled = float(sys.argv[4])
seg = x[int(t0 * sr):int(t1 * sr)]
# low-pass at ~150 Hz (moving average twice) so only the sub's crossings count
k = int(sr / 300); lp = np.convolve(np.convolve(seg, np.ones(k) / k, 'same'), np.ones(k) / k, 'same')
z = np.where((lp[:-1] <= 0) & (lp[1:] > 0))[0]
for a, b in zip(z[:-1], z[1:]):
    if b - a < sr / 200: continue
    hz = sr / (b - a); pk = np.abs(seg[a:b]).max()
    print(f"{t0 + a / sr:8.3f}s  {hz:6.1f} Hz  {1200*np.log2(hz/settled):+6.0f}c  peak {pk:.3f}")
