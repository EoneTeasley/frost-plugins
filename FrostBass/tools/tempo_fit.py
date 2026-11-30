#!/usr/bin/env python3
"""FROST FUNK BASS: the record's tempo and where the tab's first bar sits in it. A part's strikes (a CSV made by
tools/tab_notes.py at some tempo and start) are slid and stretched over the record's strike strength (how fast the bass
stem's spectrum grows, 5.8 ms steps); the best tempo and start are printed with their score, in units of that curve's
spread. The control is the same strikes moved 45 ms: it must score far lower, or the fit has found nothing.
    uv run --python 3.11 --with numpy --with soundfile --with librosa python tools/tempo_fit.py [part.csv made at] [bpm] [bar-1 seconds]
Default: reference/notes/whole-song-roots.csv, made at 81.7 with bar 1 at 0.0648 s."""
import sys, os, warnings, numpy as np, soundfile as sf, librosa
warnings.simplefilter("ignore")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); a = sys.argv[1:]
path = a[0] if a else os.path.join(root, "reference/notes/whole-song-roots.csv"); bpm0 = float(a[1]) if len(a) > 1 else 81.7; t00 = float(a[2]) if len(a) > 2 else 0.0648
beats = np.array([(float(l.split(",")[0]) - t00) * bpm0 / 60 for l in open(path) if l[:1].isdigit()])     # strikes in beats from bar 1
y, sr = sf.read(os.path.join(root, "reference/record-bass-stem.flac")); hop = 128
env = librosa.onset.onset_strength(y=y, sr=sr, hop_length=hop); env = (env - env.mean()) / env.std(); tt = np.arange(len(env)) * hop / sr
score = lambda bpm, t0: float(np.interp(t0 + beats * 60 / bpm, tt, env, right=0).mean())
best = max(((score(b, t), b, t) for b in np.arange(80.0, 84.01, 0.05) for t in np.arange(t00 - 0.3, t00 + 0.3, 0.005)))
fine = max(((score(b, t), b, t) for b in np.arange(best[1] - 0.1, best[1] + 0.1, 0.01) for t in np.arange(best[2] - 0.02, best[2] + 0.02, 0.001)))
print("%d strikes of %s" % (len(beats), os.path.basename(path)))
print("best fit:   %.2f a minute, bar 1 at %.3f s (bar 3 at %.3f s), score %.2f" % (fine[1], fine[2], fine[2] + 8 * 60 / fine[1], fine[0]))
print("as kept:    %.2f a minute, bar 1 at %.3f s, score %.2f" % (bpm0, t00, score(bpm0, t00)))
print("control:    the kept fit moved 45 ms late, score %.2f; at 83.2 a minute (my first guess), score %.2f" % (score(bpm0, t00 + 0.045), score(83.2, t00)))
