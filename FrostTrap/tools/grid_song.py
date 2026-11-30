"""The exact tempo and bar 1 of a drum-machine song, from its drum stem (2026-11-22).

    python grid_song.py STEMS/drums.wav OUT_DIR [--bpm-near N] [--downbeat-shift Q]

Why not scripts/transcribe/grid.py: it fits a line through librosa's tracked downbeats, and on Lil Wayne's
"A Milli" the tracked beats wandered (residual 102 ms, STOP). A programmed beat keeps one tempo for the whole
song, so here the attack envelope of the drum stem is FOLDED at a candidate 16th-note period over every bar:
the right period stacks every hit into a few sharp phase bins, a period 0.1 % off smears them across the song.
Coarse scan around librosa's tempo, then a fine one (0.002 BPM). Bar 1 beat 1 = the 16th phase with the most
energy, rotated to the quarter of the bar where the kick band is strongest and the snare band weakest.
--downbeat-shift Q moves beat 1 by Q quarter notes when the song's own bar starts elsewhere.

Writes OUT_DIR/align.json {t0, bpm, sharpness, ...} (the same keys grid.py writes).
"""
import argparse, json, os
import numpy as np, librosa

ap = argparse.ArgumentParser()
ap.add_argument("drums"); ap.add_argument("out")
ap.add_argument("--bpm-near", type=float, default=None); ap.add_argument("--downbeat-shift", type=int, default=0)
a = ap.parse_args()
SR, HOP = 44100, 64
y, _ = librosa.load(a.drums, sr=SR, mono=True)
env = librosa.onset.onset_strength(y=y, sr=SR, hop_length=HOP); env = np.maximum(0, env - np.median(env))
te = librosa.times_like(env, sr=SR, hop_length=HOP)
w = env ** 2

def fold(bpm, bins=48):
    P = 60 / bpm / 4; ph = (te % P) / P
    h = np.bincount((ph * bins).astype(int) % bins, weights=w, minlength=bins)
    return h, (np.sort(h)[-3:].sum() / h.sum())     # share of energy in the 3 sharpest of 48 bins

# The whole range, not librosa's guess: on A Milli librosa said 101 (two thirds of the real 152) and a scan
# around it settled on a smeared 104.5. A slower fold (twice the period) scores at least as sharp as the real
# tempo, so the best peak is the half-time family; anything under 90 is doubled -- Frost Trap counts trap at
# ~140 with the clap on beat 3 (Crank That: 70 -> 140, A Milli: 76 -> 152).
if a.bpm_near:
    cands = np.arange(a.bpm_near * 0.97, a.bpm_near * 1.03, 0.02)
else:
    cands = np.arange(60, 190, 0.02)
sc = np.array([fold(b)[1] for b in cands])
best = float(cands[int(np.argmax(sc))]); near = best
if not a.bpm_near and best < 90: best *= 2
fine = np.arange(best - 0.05, best + 0.05, 0.002)
bpm = float(max(fine, key=lambda b: fold(b, 96)[1]))
if abs(bpm - round(bpm)) < 0.02: bpm = float(round(bpm))
h, sharp = fold(bpm, 96); P = 60 / bpm / 4
phase = (np.argmax(h) + 0.5) / 96 * P
# which 16th of the bar is beat 1: kick-band energy at each quarter phase, minus snare-band energy
S = np.abs(librosa.stft(y, n_fft=2048, hop_length=256)); f = librosa.fft_frequencies(sr=SR, n_fft=2048)
ts = librosa.times_like(S, sr=SR, hop_length=256)
kick = S[(f >= 30) & (f < 110)].sum(0); snare = S[(f >= 1000) & (f < 4500)].sum(0)
kick /= kick.max(); snare /= snare.max()
bar = 16 * P; score = []
for q in range(16):
    tt = phase + q * P + np.arange(0, te[-1], bar)
    idx = np.clip(np.searchsorted(ts, tt), 0, len(ts) - 1)
    score.append(kick[idx].mean() - snare[idx].mean())
# beat 1 sits on a quarter note: the quarter with the most kick and least snare
q1 = max(range(0, 16, 4), key=lambda q: score[q])
q1 = (q1 + 4 * a.downbeat_shift) % 16
t0 = (phase + q1 * P) % bar
# bar 1 = the first bar that has drums in it (at least 30 % of an average bar's energy)
avg = env.sum() / max(1, te[-1] / bar)
k = 0
while t0 + (k + 1) * bar < te[-1] and env[(te >= t0 + k * bar - 0.02) & (te < t0 + (k + 1) * bar - 0.02)].sum() < 0.3 * avg: k += 1
t0 = float(t0 + k * bar)
print(f"tempo {bpm:.3f} BPM (librosa's guess {near:.2f}), fold sharpness {sharp:.2f} (3 of 96 bins), bar 1 at {t0:.3f} s, "
      f"kick-minus-snare by 16th from that downbeat: " + " ".join(f"{score[(q1 + k) % 16]:+.2f}" for k in range(16)))
json.dump({"t0": t0, "bpm": bpm, "sharpness": float(sharp), "librosa_bpm": near, "bars": int((len(y) / SR - t0) / bar)},
          open(os.path.join(a.out, "align.json"), "w"), indent=1)
