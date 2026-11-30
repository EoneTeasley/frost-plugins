# The Clavinet's LOW held notes, which a piano transcriber reads late or as their own overtones: for every low key
# (F1 to B2) the level of its 3rd, 5th and 7th harmonics (the ones the octave above does not have) in the record's
# split-out keys, in the cells that carry the Clavinet's left-right mark, over the same harmonics a semitone either
# side. Where all three stand 8 dB over their neighbours for 0.3 s or more the key is held; if the list has less than
# 60% of that stretch, the key is written in (or stretched) there. Prints what it changed.
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa python tools/clav_low_notes.py \
#       <keys-stem> <notes.csv> <out.csv> [--only-report] [--also second-reading.csv]
import sys, os, csv, numpy as np, soundfile as sf, librosa
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import clav_match as cm
stem, notes, out = sys.argv[1], sys.argv[2], sys.argv[3]
rows = [[float(r[0]), float(r[1]), int(float(r[2])), int(float(r[3]))] for r in list(csv.reader(open(notes)))[1:]]
a, b = cm.span([(r[0], r[1], r[2]) for r in rows]); x, sr = cm.read(stem, a, b)
HOP = 256; LO = 28; BPO = 36
CL = librosa.cqt(x[:, 0], sr=sr, hop_length=HOP, fmin=librosa.midi_to_hz(LO), n_bins=BPO * 6, bins_per_octave=BPO, tuning=0.03)
CR = librosa.cqt(x[:, 1], sr=sr, hop_length=HOP, fmin=librosa.midi_to_hz(LO), n_bins=BPO * 6, bins_per_octave=BPO, tuning=0.03)
P = (np.abs(CL) ** 2 + np.abs(CR) ** 2) * (np.degrees(np.angle(CL * np.conj(CR))) < -45)     # the Clavinet's cells only
T = P.shape[1]; sec = lambda i: a + i * HOP / sr; names = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B']
def band(key_float): row = int(round((key_float - LO) * BPO / 12)); return P[max(0, row - 1):row + 2].sum(axis=0) if 0 <= row < P.shape[0] else np.zeros(T)
smooth = lambda v: np.convolve(v, np.ones(9) / 9, mode='same')
changed = 0; floor = np.percentile(P.sum(axis=0), 95) * 1e-4
for key in range(29, 48):
    over = np.ones(T, bool)
    for h in (3, 5, 7):
        own = smooth(band(key + 12 * np.log2(h))); beside = 0.5 * (smooth(band(key + 1 + 12 * np.log2(h))) + smooth(band(key - 1 + 12 * np.log2(h))))
        over &= (own > 6.3 * beside) & (own > floor)
    i = 0
    while i < T:
        if not over[i]: i += 1; continue
        j = i
        while j + 1 < T and over[j + 1]: j += 1
        s, e = sec(i), sec(j)
        if e - s >= 0.3:
            have = sum(max(0.0, min(e, r[1]) - max(s, r[0])) for r in rows if r[2] == key) / (e - s)
            print(f'{names[key % 12]}{key // 12 - 1} held {s:6.2f}-{e:6.2f} s; the list has {100 * have:3.0f}% of it' + ('' if have >= 0.6 else '  -> written in'))
            if have < 0.6:
                mine = [r for r in rows if r[2] == key and r[1] > s - 0.1 and r[0] < e + 0.1]
                if mine: mine[0][0] = min(mine[0][0], s); mine[0][1] = max(mine[0][1], e); [rows.remove(r) for r in mine[1:]]
                else: rows.append([s, e, key, 100])
                changed += 1
        i = j + 1
# --also <a second reading's notes.csv>: its notes of 0.3 s or more, up to C#4, that the list has nothing of (the same key,
# overlapping) are taken too, when the key's own pitch stands 6 dB over a semitone either side in the Clavinet's cells
# for the length of the note (a second transcriber's reading, kept only where the record itself agrees)
if '--also' in sys.argv:
    for r in list(csv.reader(open(sys.argv[sys.argv.index('--also') + 1])))[1:]:
        s, e, key = float(r[0]), float(r[1]), int(float(r[2]))
        if e - s < 0.3 or key > 61 or key < 29 or any(q[2] == key and q[1] > s and q[0] < e for q in rows): continue
        i, j = int((s - a) * sr / HOP), int((e - a) * sr / HOP)
        if i < 0 or j >= T or j <= i: continue
        own = band(key)[i:j].mean(); beside = 0.5 * (band(key + 1)[i:j].mean() + band(key - 1)[i:j].mean())
        ok = own > 4 * beside and own > floor
        print(f'the second reading\'s {names[key % 12]}{key // 12 - 1} {s:6.2f}-{e:6.2f} s: {10 * np.log10(own / (beside + 1e-20)):+5.1f} dB over its neighbours' + ('  -> taken' if ok else ''))
        if ok: rows.append([s, e, key, int(float(r[3]))]); changed += 1
rows.sort()
if '--only-report' not in sys.argv:
    with open(out, 'w') as f:
        f.write('start_s,end_s,key,velocity\n'); [f.write(f'{r[0]:.4f},{r[1]:.4f},{r[2]},{r[3]}\n') for r in rows]
print(f'{changed} low notes written in or stretched -> {out}')
