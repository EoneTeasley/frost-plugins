# Does a list of the keys' notes stand on the record? Two readings on the split-out keys, each beside its controls
# (the same list a semitone up, a semitone down, and half a beat late: a list that only "looks busy" scores the same
# on all of them).
#   SOUNDING  of the stem's energy that sits on the notes' first eight harmonics while each note is held, how much more
#             there is than on the same number of cells picked by the shifted lists (a share, 0..1)
#   STARTS    how many of the list's note starts have one of the note's own first four harmonics come UP within 120 ms
#             (a rise of 6 dB) and stand 3 dB over the rows a semitone either side at that moment
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa python tools/clav_notes_check.py \
#       <keys-stem> <notes.csv> [--beat 0.672]
import sys, csv, numpy as np, soundfile as sf, librosa
stem, notes = sys.argv[1], sys.argv[2]
beat = float(sys.argv[sys.argv.index('--beat') + 1]) if '--beat' in sys.argv else 0.672
rows = [(float(r[0]), float(r[1]), int(r[2])) for r in list(csv.reader(open(notes)))[1:]]
a, b = min(r[0] for r in rows) - 0.3, max(r[1] for r in rows) + 0.3; a = max(0, a)
r0 = sf.info(stem).samplerate; x, sr = sf.read(stem, start=int(a * r0), stop=int(b * r0)); x = x.mean(axis=1) if x.ndim > 1 else x
LO, BPO, HOP = 28, 36, 256
C = np.abs(librosa.cqt(x, sr=sr, hop_length=HOP, fmin=librosa.midi_to_hz(LO), n_bins=BPO * 6, bins_per_octave=BPO, tuning=0.03)) ** 2
T = C.shape[1]; fr = lambda t: int(np.clip((t - a) * sr / HOP, 0, T - 1))
def cells(lst):
    m = np.zeros(C.shape, bool)
    for s, e, k in lst:
        for h in range(1, 9):
            row = int(round((k + 12 * np.log2(h) - LO) * BPO / 12))
            if 0 <= row < C.shape[0]: m[max(0, row - 1):row + 2, fr(s):fr(e) + 1] = True
    return m
def sounding(lst): m = cells(lst); return C[m].sum() / C.sum(), m.mean()
def starts(lst):
    ok = 0
    for s, e, k in lst:
        best = -99
        for h in (1, 2, 3, 4):
            row = int(round((k + 12 * np.log2(h) - LO) * BPO / 12))
            if not 0 <= row < C.shape[0]: continue
            band = C[max(0, row - 1):row + 2].sum(axis=0); i = fr(s); d = int(0.06 * sr / HOP)
            before = band[max(0, i - 2 * d):max(1, i - d // 2)].mean() + 1e-12; j = i + int(np.argmax(band[i:i + 2 * d])); after = band[j] + 1e-12
            # ... and stand over the same harmonic a semitone either side at that moment (a drum-like start lights every row)
            beside = 0.5 * (C[max(0, row - 4):row - 1, j].sum() + C[row + 2:row + 5, j].sum()) + 1e-12
            if after / beside >= 2: best = max(best, 10 * np.log10(after / before))
        ok += best >= 6
    return ok / len(lst)
lists = {'the list': rows, 'a semitone up': [(s, e, k + 1) for s, e, k in rows], 'a semitone down': [(s, e, k - 1) for s, e, k in rows],
         'half a beat late': [(s + beat / 2, e + beat / 2, k) for s, e, k in rows]}
print(f'{len(rows)} notes, {a:.1f}-{b:.1f} s of {stem.split("/")[-1]}')
res = {}
for name, lst in lists.items():
    share, area = sounding(lst); st = starts(lst); res[name] = (share, st)
    print(f'  {name:17s} sounding {share:.3f} of the energy on {100 * area:4.1f}% of the cells   starts {100 * st:3.0f}%')
worst_s = max(res[k][0] for k in res if k != 'the list'); worst_t = max(res[k][1] for k in res if k != 'the list')
good = res['the list'][0] > worst_s + 0.08 and res['the list'][1] > worst_t + 0.15
print('STANDS: the list beats every control' if good else 'DOES NOT STAND APART from its controls')
sys.exit(0 if good else 1)
