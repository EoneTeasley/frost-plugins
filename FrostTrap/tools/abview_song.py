import sys, json, numpy as np, librosa
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
key = sys.argv[1]; d = json.load(open(f"rx/{key}.json")); beat = 60 / d["bpm"]; L = d["bars"]; SR = 44100; H = 128
y, _ = librosa.load(f"rx/{key}.ab.wav", sr=SR, mono=True); n = int(2 * L * 4 * beat * SR)
rec, ours = y[:n], y[n + int(0.6 * SR):][:n]
nb = 2 * L; fig, ax = plt.subplots(2, 1, figsize=(34, 13), sharex=True)
for k, (z, t) in enumerate([(rec, f"RECORD, bars {d['repeats'][0]}-{d['repeats'][0] + nb - 1}"), (ours, "NEW: the rhythm played with the record's own kit")]):
    C = librosa.amplitude_to_db(np.abs(librosa.cqt(z, sr=SR, hop_length=H, fmin=30, n_bins=108, bins_per_octave=12)), ref=np.max)
    f = librosa.cqt_frequencies(108, fmin=30, bins_per_octave=12); x = np.arange(C.shape[1]) * H / SR / beat * 4
    ax[k].pcolormesh(x, f, C, vmin=-50, vmax=0, cmap="gray_r", shading="auto"); ax[k].set_yscale("log"); ax[k].set_title(t, loc="left", fontsize=20)
    for s in range(nb * 16 + 1): ax[k].axvline(s, color="b", lw=2.2 if s % 16 == 0 else 1.0 if s % 4 == 0 else 0.3, alpha=0.7 if s % 4 == 0 else 0.35)
ax[1].set_xticks(range(0, nb * 16 + 1, 4)); ax[1].set_xticklabels([f"{s//16+1}.{s%16//4+1}" for s in range(0, nb * 16 + 1, 4)]); ax[1].set_xlim(0, nb * 16)
fig.suptitle(f"{d['name']}  {d['bpm']} BPM", fontsize=24); plt.tight_layout(); plt.savefig(f"views/ab-{key}.png", dpi=50)
