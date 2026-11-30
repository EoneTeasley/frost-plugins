# Can ONE synth play the main riff's bass (on the record a bass guitar with the synth under its long D)? A search for the
# row of numbers whose rendering of the riff's own notes is closest to the record's, by tools/riff_score.py's
# note-by-note measure. A random search, then rounds of small changes around the best.
#   riff_fit.py <record-bass.wav|flac> <riff-notes.csv> [--rounds n] [--seed n] [--only n] [--out best.json]
#   riff_fit.py <record-bass> <riff-notes.csv> --score "name=value,..." [--only n]     one row's score, and each note's level
# --only n fits on the list's first n notes only (the first bar); the printed "held out" score is then the rest of
# the list, which the search never saw.
# Nothing is played. The renderer is tools/render with --row (FIT_RENDER names a copy, so the engine can be rebuilt meanwhile).
import sys, os, json, random, subprocess, tempfile, numpy as np
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import riff_score as rs
HERE = os.path.dirname(os.path.abspath(__file__)); RENDER = os.environ.get('FIT_RENDER', f'{HERE}/render'); TUNE = 31
stem, notes = sys.argv[1], sys.argv[2]
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
rows = rs.notes(notes); ONLY = arg('--only', len(rows)); A, B = rows[0][0] - 0.05, rows[-1][1] + 0.25
record = rs.clip(stem, A, B); REC = rs.cells(record, rows, A); T = tempfile.mkdtemp()
# The limits. Where a first search (2026-11-25, limits in attic/riff_fit-first-limits.txt) ended ON a limit that could move, it
# was moved: openHz 5000 -> 12000, sagMs 800 -> 2500, thinHz 30 -> 20. Four are floors kept on purpose, so that every knob
# still does something on the sound: underDb -9 (Under), peak 0.08 (Peak), drive 0.1 (Drive), follow 0..1 (a keyboard).
SPAN = {'saw': (0, 1), 'pulse': (0, 1), 'width': (0.1, 0.5), 'underDb': (-9, 4), 'underSquare': (0, 1), 'startHz': (60, 900), 'restHz': (80, 1200),
        'openHz': (150, 12000), 'peak': (0.08, 0.8), 'riseMs': (0.3, 150), 'fallMs': (20, 900), 'follow': (0, 1), 'onMs': (0.5, 80), 'offMs': (5, 80),
        'sag': (0, 18), 'sagMs': (20, 2500), 'thinHz': (20, 110), 'drive': (0.1, 1), 'bassLoss': (0, 1)}
LOG = ('startHz', 'restHz', 'openHz', 'riseMs', 'fallMs', 'onMs', 'sagMs')
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']

def cells_of(row, tag):
    wav = f'{T}/{tag}.wav'
    subprocess.run([RENDER, notes, wav, '--set', f'tune={TUNE}', '--row', ','.join(f'{k}={v:.5g}' for k, v in row.items())], check=True, capture_output=True)
    x = rs.clip(wav, A, B); x = np.pad(x, (0, max(0, len(record) - len(x))))[:len(record)]
    return rs.cells(x, rows, A)
def score(row, tag='x', part=slice(None)):
    row = dict(row)
    if row.get('saw', 1) + row.get('pulse', 0) < 0.05: row['saw'] = 0.05     # an oscillator that is off is not a sound
    return rs.distance(REC[part], cells_of(row, tag)[part])
def clamp(row): return {k: float(min(SPAN[k][1], max(SPAN[k][0], v))) for k, v in row.items()}
def parse(text): return {a.split('=')[0]: float(a.split('=')[1]) for a in text.split(',')}
def levels(d, part=slice(None)): return ' '.join(f'{names[k % 12]}{v:+.0f}' for (_, _, k), v in zip(rows[part], d))

if '--score' in sys.argv:
    row = parse(arg('--score', '')); d, lv = score(row, 'one')
    print(f'score {d:.2f} over all {len(rows)} notes; each note\'s level against the record\'s: {levels(lv)}')
    if ONLY < len(rows): print(f'  the first {ONLY} notes: {score(row, "a", slice(0, ONLY))[0]:.2f}; the other {len(rows) - ONLY} (held out): {score(row, "b", slice(ONLY, None))[0]:.2f}')
    sys.exit(0)

random.seed(arg('--seed', 1)); pool = ThreadPoolExecutor(8); part = slice(0, ONLY)
def many(batch): return list(pool.map(lambda a: score(a[1], f't{a[0]}', part)[0], enumerate(batch)))
draw = lambda k: float(np.exp(random.uniform(np.log(SPAN[k][0]), np.log(SPAN[k][1])))) if k in LOG else random.uniform(*SPAN[k])
batch = [{k: draw(k) for k in SPAN} for _ in range(240)]
sc = many(batch); best = batch[int(np.argmin(sc))]; bs = min(sc); print(f'random search of {len(batch)}: best {bs:.2f}', flush=True)
step = 0.2
for r in range(arg('--rounds', 12)):
    tries = []
    for _ in range(64):
        t = dict(best)
        for k in random.sample(list(SPAN), random.choice((1, 1, 2, 3))):
            lo, hi = SPAN[k]
            t[k] = float(np.exp(np.log(t[k]) + random.gauss(0, step) * np.log(hi / lo))) if k in LOG else t[k] + random.gauss(0, step) * (hi - lo)
        tries.append(clamp(t))
    sc = many(tries); i = int(np.argmin(sc))
    if sc[i] < bs: bs, best = sc[i], tries[i]
    else: step *= 0.6
    print(f'round {r + 1}: {bs:.3f}  step {step:.3f}', flush=True)
pinned = [k for k, v in best.items() if abs(v - SPAN[k][0]) < 1e-6 * (SPAN[k][1] - SPAN[k][0]) or abs(v - SPAN[k][1]) < 1e-6 * (SPAN[k][1] - SPAN[k][0])]
d, lv = score(best, 'best'); print(f'BEST {bs:.2f} on the {ONLY} notes fitted' + (f'; the other {len(rows) - ONLY} (held out): {score(best, "h", slice(ONLY, None))[0]:.2f}' if ONLY < len(rows) else '') + f'; all {len(rows)}: {d:.2f}')
print('each note\'s level against the record\'s: ' + levels(lv)); print('numbers on a limit of what was tried: ' + (', '.join(pinned) or 'none'))
print(','.join(f'{k}={v:.5g}' for k, v in best.items()))
json.dump({'score': bs, 'row': best, 'pinned': pinned}, open(arg('--out', os.path.join(HERE, 'riff_fit_best.json')), 'w'), indent=1)
