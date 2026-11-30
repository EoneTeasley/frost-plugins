# The strongest tones in a file, slice by slice: for telling apart two instruments on one line (a held synth under a
# plucked bass), and for reading slides. Prints, for each slice, the peaks under --top Hz as "Hz(dB)", loudest = 0 dB.
#   peaks.py <file.wav> <from_s> <to_s> [--step 0.05] [--win 0.186] [--top 600] [--n 12]
import sys, numpy as np, soundfile as sf
p, a, b = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
step, win, top, N = opt('--step', 0.05), opt('--win', 0.186), opt('--top', 600), int(opt('--n', 12))
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int((a - win / 2) * r), stop=int((b + win / 2) * r)); x = x.mean(axis=1) if x.ndim > 1 else x
n = int(win * sr); w = np.hanning(n); pad = 8 * n; f = np.fft.rfftfreq(pad, 1 / sr); keep = f <= top
ref = None; rows = []
for c in np.arange(a, b, step):
    i = int((c - a) * sr); seg = x[i:i + n]
    if len(seg) < n: break
    S = 2 * np.abs(np.fft.rfft(seg * w, pad))[keep] / w.sum()
    pk = [j for j in range(1, len(S) - 1) if S[j] > S[j - 1] and S[j] >= S[j + 1] and f[j] > 25]
    pk = sorted(pk, key=lambda j: -S[j])[:N]; rows.append((c, sorted((f[j], S[j]) for j in pk)))
ref = max(v for _, r_ in rows for _, v in r_)
for c, r_ in rows: print(f'{c:7.2f} | ' + ' '.join(f'{hz:6.1f}({20 * np.log10(v / ref + 1e-9):5.1f})' for hz, v in r_ if v > ref * 10 ** (-40 / 20)))
