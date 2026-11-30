# Find the Clavinet row whose playing of the record's notes reads most like the record's keys (tools/clav_match.py's
# score: tone, strike, let-go, sides). A random search over the Clavinet's own numbers, then rounds of small changes
# around the best; after every round the row's eight case bands are moved toward what the tone still lacks (never past
# +-9 dB: a band that wants more is the wrong Clavinet underneath, not the case). Nothing is played.
#   RUN="uv run --python 3.11 --with numpy<2 --with scipy --with soundfile python"
#   $RUN tools/clav_fit.py <keys-stem> <notes.csv> [--rounds 10] [--seed 1] [--start fit.json] [--out fit.json] [--holdout other-notes.csv]
# --holdout: a second passage the search never sees, scored at the end. The result is printed as --clav / --row text
# for tools/render and tools/clav_match.py, and as the lines to type into src/pianos.hpp.
import sys, os, json, random, numpy as np
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import clav_match as cm
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
stem, notes = sys.argv[1], sys.argv[2]
rows = cm.notes_of(notes); A, B = cm.span(rows); x, sr = cm.read(stem, A, B); REF = cm.measure(x, sr, rows, A)
CLAV = {'placeA': (0.03, 0.5), 'placeB': (0.03, 0.5), 'levelB': (-1, 1), 'soft': (0, 1), 'medium': (0, 1), 'treble': (0, 1), 'brilliant': (0, 1),
        'tip': (0, 1), 'thunk': (0, 1), 'ringLow': (1, 12), 'ringHigh': (0.3, 4), 'topRing': (0.1, 1), 'letGoMs': (20, 150), 'cluck': (0, 1),
        'secondMs': (0, 45), 'secondDb': (-12, 0), 'splitHz': (300, 3000), 'splitDepth': (0, 1)}
ROW = {'highCut': (2500, 14000), 'lowCut': (30, 160), 'roomMix': (0, 0.25), 'drive': (0, 0.6)}
BANDS = [100, 180, 320, 560, 1000, 1800, 3200, 5600]; LOGS = {'splitHz', 'highCut', 'lowCut', 'letGoMs', 'ringLow', 'ringHigh'}
SPAN = {**CLAV, **ROW}

def text(p, names): return ','.join(f'{k}={p[k]:.5g}' for k in names if k in p)
def score(p, bands, full=False):
    row = text(p, ROW) + ',' + ','.join(f'band{i}={b:.3g}' for i, b in enumerate(bands))
    y, sr2 = cm.render(notes, A, clav=text(p, CLAV), row=row); y = y[:int((B - A) * sr2)]
    d = cm.distance(REF, cm.measure(y, sr2, rows, A, REF['when'])); return d if full else d['score']
def clamp(p): return {k: float(min(SPAN[k][1], max(SPAN[k][0], v))) for k, v in p.items()}
def draw(): return {k: (float(np.exp(random.uniform(np.log(lo), np.log(hi)))) if k in LOGS else random.uniform(lo, hi)) for k, (lo, hi) in SPAN.items()}
def lean(bands, d):   # each band toward the tone's remaining error around its own pitch (the bands overlap: take 60% of it)
    out = []
    for hz, b in zip(BANDS, bands):
        near = [v for f, v in zip(cm.THIRDS, d['tone_diff']) if abs(np.log2(f / hz)) <= 0.45]
        out.append(float(np.clip(b - 0.6 * (np.mean(near) if near else 0.0), -9, 9)))
    return out

random.seed(arg('--seed', 1)); rounds = arg('--rounds', 10); pool = ThreadPoolExecutor(5)
bands = [0.0] * 8
if '--start' in sys.argv:
    j = json.load(open(arg('--start', ''))); best = clamp({**draw(), **j['row']}); bands = j['bands']; tries = [best]
else: tries = [draw() for _ in range(60)]
sc = list(pool.map(lambda p: score(p, bands), tries)); best = tries[int(np.argmin(sc))]; bs = min(sc); print(f'first {len(tries)}: best {bs:.2f}', flush=True)
step = 0.2
for r in range(rounds):
    tries = []
    for _ in range(42):
        t = dict(best)
        for k in random.sample(list(SPAN), random.choice((1, 1, 2, 3))):
            lo, hi = SPAN[k]
            t[k] = float(np.exp(np.log(t[k]) + random.gauss(0, step) * np.log(hi / lo))) if k in LOGS else t[k] + random.gauss(0, step) * (hi - lo)
        tries.append(clamp(t))
    sc = list(pool.map(lambda p: score(p, bands), tries)); i = int(np.argmin(sc))
    if sc[i] < bs: bs, best = sc[i], tries[i]
    else: step *= 0.65
    nb = lean(bands, score(best, bands, True)); s2 = score(best, nb)
    if s2 < bs: bs, bands = s2, nb
    d = score(best, bands, True)
    print(f'round {r + 1}: {bs:.2f} (tone {d["tone"]:.2f} strike {d["strike"]:.2f} let-go {d["letgo"]:.2f} sides {d["sides"]:.2f}) step {step:.3f}', flush=True)
    json.dump({'score': bs, 'row': best, 'bands': bands}, open(arg('--out', os.path.join(HERE := os.path.dirname(os.path.abspath(__file__)), 'clav_fit_best.json')), 'w'), indent=1)
print('--clav "' + text(best, CLAV) + '"'); print('--row "' + text(best, ROW) + ',' + ','.join(f'band{i}={b:.3g}' for i, b in enumerate(bands)) + '"')
if '--holdout' in sys.argv:
    notes = arg('--holdout', ''); rows = cm.notes_of(notes); A, B = cm.span(rows); x, sr = cm.read(stem, A, B); REF = cm.measure(x, sr, rows, A)
    d = score(best, bands, True); print(f'held-out passage {A:.1f}-{B:.1f} s: score {d["score"]:.2f} (tone {d["tone"]:.2f} strike {d["strike"]:.2f} let-go {d["letgo"]:.2f} sides {d["sides"]:.2f})')
