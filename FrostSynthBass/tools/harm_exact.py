# The exact pitch and harmonic levels of one held stretch: a long window's spectrum peaks, each refined by parabola.
# Prints each harmonic's frequency, its level, and the fundamental each implies (so the tuning is read off many
# harmonics, not one). Run on the record's bass stem AND on the full mix: a stem can move a pitch, the mix cannot.
#   harm_exact.py <file> <from_s> <to_s> <f0 guess Hz> [--n 16]
import sys, numpy as np, soundfile as sf
p, a, b, f0 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]); N = int(sys.argv[sys.argv.index('--n') + 1]) if '--n' in sys.argv else 16
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
w = np.hanning(len(x)); pad = 1 << int(np.ceil(np.log2(len(x) * 8))); S = np.abs(np.fft.rfft(x * w, pad)) * 2 / w.sum(); f = np.fft.rfftfreq(pad, 1 / sr)
est = []
for k in range(1, N + 1):
    lo, hi = np.searchsorted(f, k * f0 * 0.97), np.searchsorted(f, k * f0 * 1.03); j = lo + int(np.argmax(S[lo:hi]))
    y0, y1, y2 = np.log(S[j - 1] + 1e-20), np.log(S[j] + 1e-20), np.log(S[j + 1] + 1e-20); d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2); fk = f[j] + d * (f[1] - f[0])
    db = 20 * np.log10(S[j] + 1e-12); est.append((k, fk, db, fk / k)); print(f'{k:3d} {fk:8.2f} Hz  {db:6.1f} dB   f0 {fk / k:7.3f}')
top = max(e[2] for e in est); good = [e[3] for e in est if e[2] > top - 25]; m = float(np.median(good)); key = 69 + 12 * np.log2(m / 440)
print(f'fundamental {m:.3f} Hz = key {key:.2f} ({(key - round(key)) * 100:+.0f} cents from key {round(key)})')
