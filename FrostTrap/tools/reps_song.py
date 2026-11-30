"""reps.py KEY BPM T0 SEED L [min_sim] -- every L-bar window in the song that plays the same beat as the one at SEED
(drum + bass stem band envelopes on the 32nd grid, cosine similarity), so a loop is averaged only over real repeats."""
import sys, numpy as np, librosa
key, bpm, t0, seed, L = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
ms = float(sys.argv[6]) if len(sys.argv) > 6 else 0.75
barlen = 240 / bpm; SR = 22050; H = 128
d, _ = librosa.load(f"rec/songs/out/{key}/stems/drums.wav", sr=SR, mono=True); b, _ = librosa.load(f"rec/songs/out/{key}/stems/bass.wav", sr=SR, mono=True)
def env(y, lo, hi):
    S = np.abs(librosa.stft(y, n_fft=1024, hop_length=H)); f = librosa.fft_frequencies(sr=SR, n_fft=1024)
    e = np.log1p(10 * S[(f >= lo) & (f < hi)].sum(0) / np.percentile(S[(f >= lo) & (f < hi)].sum(0), 99)); return np.maximum(0, np.diff(e, prepend=e[0])), e
E = [env(d, 30, 150), env(d, 1000, 5000), env(d, 7000, 11000), env(b, 25, 150)]
nb = int((len(d) / SR - t0) / barlen)
def bar(i):
    v = []
    for on, lv in E:
        s = t0 + (i - 1) * barlen; idx = ((s + np.arange(32) * barlen / 32) / (H / SR)).astype(int); idx = np.clip(idx, 0, len(on) - 3)
        v.append(np.array([on[max(0, j - 2):j + 3].max() for j in idx])); v.append(lv[idx] * 0.5)
    return np.concatenate(v)
F = {i: bar(i) for i in range(1, nb + 1)}
def win(s): return np.concatenate([F[s + k] for k in range(L)])
ref = win(seed); sims = {}
for s in range(1 + (seed - 1) % L, nb - L + 2, L):   # same place in the cycle as the seed: a loop shifted by bars is another loop
    w = win(s); sims[s] = float(np.dot(ref, w) / (np.linalg.norm(ref) * np.linalg.norm(w) + 1e-9))
out = []   # best first, so each repeat lands on its best phase, not the first bar that clears the bar
for s, v in sorted(sims.items(), key=lambda x: -x[1]):
    if v < ms: break
    if all(abs(s - o) >= L for o in out): out.append(s)
import os
if os.environ.get("REPSDEBUG"): print(" ".join(f"{s}:{sims[s]:.2f}" for s in sorted(out)), file=sys.stderr)
print(",".join(map(str, sorted(out))))
