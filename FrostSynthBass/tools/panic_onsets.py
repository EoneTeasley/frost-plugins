# where each note of the intro starts, to the millisecond, and the grid they sit on: panic_onsets.py <wav> [from to]
# A note start = the moment the top end (2-9 kHz) jumps up (the filter is thrown open). 1 ms steps.
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
x, sr = sf.read(sys.argv[1]); m = x.mean(axis=1) if x.ndim > 1 else x
a = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0; b = float(sys.argv[3]) if len(sys.argv) > 3 else 8.2
hp = sosfiltfilt(butter(4, [2500, 9000], btype='band', fs=sr, output='sos'), m)
h = int(.001*sr); e = np.array([np.sqrt(np.mean(hp[i:i+2*h]**2)) for i in range(int(a*sr), int(b*sr), h)])
db = 20*np.log10(e+1e-7); t = a + np.arange(len(e))*.001
# a start: the level 3 ms ahead is 14 dB over the mean of the 40 ms behind, and no start in the last 150 ms
starts = []; i = 45
while i < len(db)-5:
    if db[i+1:i+4].max() - db[i-40:i-2].mean() > 14 and (not starts or t[i]-starts[-1] > .15): starts.append(t[i]); i += 150
    else: i += 1
starts = np.array(starts); n = np.round((starts-starts[0])/.25)
A = np.vstack([n, np.ones(len(n))]).T; step, t0 = np.linalg.lstsq(A, starts, rcond=None)[0]
print(f'{len(starts)} starts; fitted step {step*1000:.2f} ms = {60/step/2:.3f} BPM in eighth notes; first start {t0:.4f} s')
res = starts - (t0 + n*step)
for s, k, r in zip(starts, n, res): print(f'  {s:7.3f} s  step {int(k):3d}  {r*1000:+6.1f} ms off the grid')
print('earliest', res.min()*1000, 'latest', res.max()*1000)
