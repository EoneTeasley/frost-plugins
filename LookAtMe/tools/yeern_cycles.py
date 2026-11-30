# One hit's pitch, cycle by cycle (rising zero crossings of the wave low-passed at 250 Hz, interpolated), with each cycle's peak.
import sys, numpy as np, scipy.signal as sg
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
def cycles(x, sr, t0, t1, lp=250):
    sos = sg.butter(4, lp, 'low', fs=sr, output='sos'); y = sg.sosfiltfilt(sos, x)[int(t0 * sr):int(t1 * sr)]; raw = x[int(t0 * sr):int(t1 * sr)]
    z = np.where((y[:-1] <= 0) & (y[1:] > 0))[0]; zt = z + y[z] / (y[z] - y[z + 1])
    out = []
    for a, b in zip(zt[:-1], zt[1:]):
        if b - a < sr / 400: continue
        out.append((t0 + 0.5 * (a + b) / sr, sr / (b - a), np.abs(raw[int(a):int(b) + 1]).max()))
    return out
if __name__ == "__main__":
    x, sr = load(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3])
    for t, hz, pk in cycles(x, sr, t0, t1): print(f"{t:8.4f}s +{1000*(t-t0):6.1f}ms  {hz:6.1f} Hz  peak {pk:.3f}")
