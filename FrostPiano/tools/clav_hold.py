# Hold a key through a short gap the machine reading left in it, when the record shows the key still sounding there.
# The note lists are basic-pitch/transkun readings; they end a held chord just before the same keys are struck again,
# which in the plugin is a silence the record does not have (review 2026-11-25: bar 1's chord stopped 0.50-0.67 s while
# the record's tone runs on). For each note whose SAME key is struck again within --gap seconds of its end, it reads the
# split-out keys on that key's first four harmonics: if the quietest moment in the gap (a 3-frame median) stays within
# --drop dB of the note's own level over its last 80 ms, the note is held to 5 ms before the next strike. Otherwise the
# record went quiet there too and the gap stays (those are counted: the control that the rule can say no).
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa python tools/clav_hold.py \
#       <keys-stem> <notes.csv> <out.csv> [--gap 0.4] [--drop 12]
import sys, csv, numpy as np, soundfile as sf, librosa
from scipy.ndimage import median_filter
stem, notes, out = sys.argv[1], sys.argv[2], sys.argv[3]
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
GAP, DROP = opt('--gap', 0.4), opt('--drop', 12.0)
rows = [[float(r[0]), float(r[1]), int(r[2]), int(r[3])] for r in list(csv.reader(open(notes)))[1:]]
a = max(0.0, min(r[0] for r in rows) - 0.3); b = max(r[1] for r in rows) + GAP + 0.3
r0 = sf.info(stem).samplerate; x, sr = sf.read(stem, start=int(a * r0), stop=int(b * r0)); x = x.mean(axis=1) if x.ndim > 1 else x
LO, BPO, HOP = 28, 36, 256
C = np.abs(librosa.cqt(x, sr=sr, hop_length=HOP, fmin=librosa.midi_to_hz(LO), n_bins=BPO * 6, bins_per_octave=BPO, tuning=0.03)) ** 2
T = C.shape[1]; fr = lambda t: int(np.clip((t - a) * sr / HOP, 0, T - 1))
def track(k):   # the key's level over time: its first four harmonics, a bin either side, in dB
    e = np.zeros(T)
    for h in (1, 2, 3, 4):
        row = int(round((k + 12 * np.log2(h) - LO) * BPO / 12))
        if 0 <= row < C.shape[0]: e += C[max(0, row - 1):row + 2].sum(axis=0)
    return 10 * np.log10(median_filter(e, 3) + 1e-12)
held = refused = 0; log = []
tracks = {}
for n in rows:
    nxt = min((m for m in rows if m[2] == n[2] and m[0] > n[0] + 0.02), key=lambda m: m[0], default=None)
    if nxt is None or not (0 < nxt[0] - n[1] <= GAP): continue
    lv = tracks.setdefault(n[2], track(n[2]))
    own = np.median(lv[fr(max(n[0], n[1] - 0.08)):fr(n[1]) + 1]); low = lv[fr(n[1]):fr(nxt[0]) + 1].min()
    if low >= own - DROP: held += 1; log.append(f'  held  key {n[2]} {n[1]:.3f}->{nxt[0] - 0.005:.3f} (gap at {low - own:+.1f} dB)'); n[1] = nxt[0] - 0.005
    else: refused += 1; log.append(f'  quiet key {n[2]} {n[1]:.3f}..{nxt[0]:.3f} stays (gap at {low - own:+.1f} dB)')
with open(out, 'w') as f:
    f.write('start_s,end_s,key,velocity\n')
    for n in rows: f.write(f'{n[0]:.4f},{n[1]:.4f},{n[2]},{n[3]}\n')
print('\n'.join(log)); print(f'{held} held through, {refused} left as gaps (the record goes quiet there too) -> {out}')
