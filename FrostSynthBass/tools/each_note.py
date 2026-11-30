# One line per played note: its first six harmonics at four moments, so it can be seen how much the record's bass
# changes from one play of a note to the next (the player and the engineers move the filter through the song).
#   each_note.py <file> <notes.csv> <key> [--min s]
import sys, numpy as np, soundfile as sf
import evolve_long as ev
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3]); least = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 1.0
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
rows = ev.refine(x, sr, ev.read(notes, key, least)); pick = [1, 4, 6, 8]
print('  start   len | ' + ' | '.join(f'{int(ev.SLICES[j] * 1000):4d} ms: h1..h6'.ljust(36) for j in pick))
for s, e in rows:
    m = ev.measure(x, sr, [(s, e)], key, 6); H = np.array(m['harm_db'])
    print(f'{s:7.2f} {e - s:5.2f} | ' + ' | '.join(' '.join(f'{v:5.0f}' for v in H[j]) for j in pick))
