# What a held note is made of: the strength of each harmonic (1 = the note itself) in a stretch of a file, through the
# stretch in slices, so the wave's shape, the filter's place and any slow beating between oscillators can be read.
#   harm.py <file.wav> <from_s> <to_s> <hz or 0 to find it> [--n 40] [--slices 8] [--json out.json]
# Each harmonic is read by a lock-in at k x the note (the note itself refined first to the nearest 0.05 Hz).
import sys, json, numpy as np, soundfile as sf
p, a, b, hz = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4])
opt = lambda k, d: int(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
N, S = opt('--n', 40), opt('--slices', 8)
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
t = np.arange(len(x)) / sr
def amp(seg, ts, f):
    w = np.hanning(len(seg)); return 2 * abs(np.sum(seg * w * np.exp(-2j * np.pi * f * ts))) / np.sum(w)
if hz <= 0:   # find it: the comb whose first 12 teeth hold the most
    cand = np.arange(30, 200, 0.5); hz = cand[np.argmax([sum(amp(x, t, k * f) for k in range(1, 13)) for f in cand])]
fine = hz + np.arange(-2, 2.001, 0.05); hz = fine[np.argmax([sum(amp(x, t, k * f) ** 2 for k in range(1, 9)) for f in fine])]
K = [k for k in range(1, N + 1) if k * hz < 0.45 * sr]
whole = np.array([amp(x, t, k * hz) for k in K]); ref = whole.max()
print(f'{p.split("/")[-1]}  {a:.3f}-{b:.3f} s  the note {hz:.2f} Hz  (key {69 + 12 * np.log2(hz / 440):.2f})')
edges = np.linspace(0, len(x), S + 1).astype(int)
sl = np.array([[amp(x[edges[i]:edges[i + 1]], t[edges[i]:edges[i + 1]], k * hz) for k in K] for i in range(S)])
print('  k     Hz   whole | ' + ' '.join(f'{(a + (edges[i] + edges[i + 1]) / 2 / sr):6.2f}' for i in range(S)))
for n, k in enumerate(K):
    print(f'{k:3d} {k * hz:7.1f} {20 * np.log10(whole[n] / ref + 1e-9):6.1f} | ' + ' '.join(f'{20 * np.log10(sl[i][n] / ref + 1e-9):6.1f}' for i in range(S)))
if '--json' in sys.argv: json.dump({'hz': float(hz), 'k': K, 'db': [float(20 * np.log10(v / ref + 1e-9)) for v in whole]}, open(sys.argv[sys.argv.index('--json') + 1], 'w'))
