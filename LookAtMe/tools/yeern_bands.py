# Band levels (dB under the total) over two bars of the line: the song's bass stem, then each file given.
import sys, numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
edges = [20, 60, 100, 150, 250, 400, 800, 1600, 3200, 8000]
def bands(p, t0, t1):
    x, sr = load(p); seg = x[int(t0 * sr):int(t1 * sr)]; S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2; f = np.fft.rfftfreq(len(seg), 1 / sr); tot = S[f > 20].sum()
    return [10 * np.log10(S[(f >= a) & (f < b)].sum() / tot + 1e-15) for a, b in zip(edges[:-1], edges[1:])]
print(f"{'':28s}" + "".join(f"{a:>5d}-{b:<5d}" for a, b in zip(edges[:-1], edges[1:])))
print(f"{'song bass stem':28s}" + "".join(f"{v:>9.0f}  " for v in bands("reference/yeern-stems/bass.wav", 20.855, 20.855 + 2 * 240 / 138)))
for p in sys.argv[1:]: print(f"{p.split('/')[-1]:28s}" + "".join(f"{v:>9.0f}  " for v in bands(p, 0, 2 * 240 / 138)))
