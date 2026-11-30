# Find the row of numbers whose notes read most like the record's. The record's break note (key 34, 29 plays) is
# measured by evolve.py: each harmonic's level in 11 slices through the note, and the note's loudness as it comes on.
# The synth plays notes of the same lengths, is measured the same way, and the score is how far apart the two tables
# are, in dB (0 = the same). A random search, then rounds of small changes around the best.
#   fit.py <target.json> <notes.csv> [--rounds n] [--seed n] [--start "name=value,..."] [--only-score "name=value,..."]
#          [--against other.json] [--key k --min s --slices n --decay] [--out best.json]
# --against scores a second table of the record against the first (how far the record is from itself).
# --key/--min/--slices pick another note (the riff's long D: --key 38 --min 0.28 --slices 5); --decay lets a note die away.
# Nothing is played. The renderer is tools/render with --row.
import sys, os, json, csv, random, subprocess, tempfile, numpy as np, soundfile as sf
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import evolve
HERE = os.path.dirname(os.path.abspath(__file__)); TUNE = 31
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
KEY = arg('--key', 34); LEAST = arg('--min', 0.45)          # which note, and how long a play of it must be to count
if '--slices' in sys.argv: evolve.SLICES[:] = evolve.SLICES[:arg('--slices', 11)]   # a short note: only its first slices
RENDER = os.environ.get('FIT_RENDER', f'{HERE}/render')     # (a copy of tools/render, so the engine can be rebuilt while a search runs)
target = json.load(open(sys.argv[1])); TH = np.array(target['harm_db']); TE = np.array(target['env_db'])
# the notes the synth plays: the record's own long break notes, their real lengths, 1.3 s apart
lens = [float(r['end_s']) - float(r['start_s']) for r in csv.DictReader(open(sys.argv[2])) if int(r['pitch_midi']) == KEY and float(r['end_s']) - float(r['start_s']) >= LEAST]
T = tempfile.mkdtemp(); NOTES = f'{T}/notes.csv'
open(NOTES, 'w').write('start_s,end_s,pitch_midi,velocity\n' + ''.join(f'{0.5 + 1.3 * i:.4f},{0.5 + 1.3 * i + d:.4f},{KEY},100\n' for i, d in enumerate(lens)))
SPAN = {'underDb': (-8, 4), 'startHz': (100, 500), 'restHz': (250, 800), 'openHz': (400, 4000), 'peak': (0.0, 0.8), 'riseMs': (5, 400), 'fallMs': (30, 500),
        'onMs': (20, 160), 'thinHz': (55, 120), 'drive': (0.0, 1.0), 'bassLoss': (0.0, 1.0)}
FIXED = {'apartCents': 3.7, 'saw': 1, 'pulse': 0, 'follow': 0.3, 'offMs': 25}
if '--decay' in sys.argv: SPAN.update({'sag': (0, 18), 'sagMs': (30, 600)}); SPAN['underDb'] = (-20, 4); SPAN['restHz'] = (120, 800); SPAN['onMs'] = (2, 160)   # a played note that dies away

def score(row, tag='x', detail=False):
    wav = f'{T}/{tag}.wav'; full = dict(FIXED); full.update(row)
    subprocess.run([RENDER, NOTES, wav, '--set', f'tune={TUNE}', '--row', ','.join(f'{k}={v:.5g}' for k, v in full.items())], check=True, capture_output=True)
    x, sr = sf.read(wav); x = x[:, 0]
    m = evolve.measure(x, sr, evolve.read(NOTES, KEY, LEAST), KEY, TUNE); H = np.array(m['harm_db']); E = np.array(m['env_db'])
    # as loud as the record where the record is loud, then the distance cell by cell, the record's loud cells counting most
    ref = TH.max(); w = np.clip((TH - ref + 38) / 30, 0, 1); off = np.sum((TH - H) * w) / np.sum(w); d = (H + off - TH)
    harm = np.sqrt(np.sum(w * d * d) / np.sum(w))
    # how it comes on: the loudness 30 ms to 400 ms after the start (the record's first 30 ms has the kick drum in it)
    a, b = 18, min(92, 12 + int(LEAST / 0.005) - 4); mid = slice(max(a, b - 40), b)
    e = E[a:b] - E[mid].mean(); te = TE[a:b] - TE[mid].mean(); env = np.sqrt(np.mean((e - te) ** 2))
    return (harm + 0.5 * env, harm, env, (H + off, d)) if detail else harm + 0.5 * env

def clamp(row): return {k: float(min(SPAN[k][1], max(SPAN[k][0], v))) for k, v in row.items()}
def parse(text): return {a.split('=')[0]: float(a.split('=')[1]) for a in text.split(',')}

if '--only-score' in sys.argv:
    row = parse(sys.argv[sys.argv.index('--only-score') + 1]); total, harm, env, (H, d) = score(row, 'one', True)
    print(f'score {total:.2f} (harmonics {harm:.2f} dB, coming on {env:.2f} dB)')
    print('the synth minus the record, dB, by harmonic (down) and slice (across):')
    for k in range(evolve.K): print(f'{k + 1:3d} {(k + 1) * target["hz"]:5.0f} | ' + ' '.join(f'{d[j][k]:+5.1f}' if TH[j][k] > TH.max() - 38 else '    .' for j in range(len(evolve.SLICES))))
    sys.exit(0)

if '--against' in sys.argv:   # one of the record's tables against another, by the same score: how far the record is from itself
    other = json.load(open(arg('--against', ''))); H = np.array(other['harm_db']); E = np.array(other['env_db'])
    ref = TH.max(); w = np.clip((TH - ref + 38) / 30, 0, 1); off = np.sum((TH - H) * w) / np.sum(w); d = H + off - TH; harm = np.sqrt(np.sum(w * d * d) / np.sum(w))
    a, b = 18, min(92, 12 + int(LEAST / 0.005) - 4); mid = slice(max(a, b - 40), b); env = np.sqrt(np.mean(((E[a:b] - E[mid].mean()) - (TE[a:b] - TE[mid].mean())) ** 2))
    print(f'score {harm + 0.5 * env:.2f} (harmonics {harm:.2f} dB, coming on {env:.2f} dB)'); sys.exit(0)

rounds = int(sys.argv[sys.argv.index('--rounds') + 1]) if '--rounds' in sys.argv else 6
random.seed(int(sys.argv[sys.argv.index('--seed') + 1]) if '--seed' in sys.argv else 1)
pool = ThreadPoolExecutor(8)
def many(rows): return list(pool.map(lambda a: score(a[1], f't{a[0]}'), enumerate(rows)))
start = parse(sys.argv[sys.argv.index('--start') + 1]) if '--start' in sys.argv else None
rows = [{k: (random.uniform(*SPAN[k]) if k not in ('startHz', 'restHz', 'openHz', 'fallMs', 'riseMs') else float(np.exp(random.uniform(np.log(SPAN[k][0]), np.log(SPAN[k][1]))))) for k in SPAN} for _ in range(72)]
if start: rows[0] = clamp({**rows[0], **start})
sc = many(rows); best = rows[int(np.argmin(sc))]; bs = min(sc); print(f'random search of {len(rows)}: best {bs:.2f}', flush=True)
step = 0.25
for r in range(rounds):
    tries = []
    for _ in range(64):
        t = dict(best)
        for k in random.sample(list(SPAN), random.choice((1, 1, 2, 3))):
            lo, hi = SPAN[k]; t[k] = t[k] + random.gauss(0, step) * (hi - lo) * (0.5 if k in ('startHz', 'restHz', 'openHz') else 1)
        tries.append(clamp(t))
    sc = many(tries); i = int(np.argmin(sc))
    if sc[i] < bs: bs, best = sc[i], tries[i]
    else: step *= 0.6
    print(f'round {r + 1}: {bs:.3f}  step {step:.3f}  ' + ','.join(f'{k}={v:.4g}' for k, v in best.items()), flush=True)
print('BEST ' + ','.join(f'{k}={v:.5g}' for k, v in best.items()))
json.dump({'score': bs, 'row': best, 'fixed': FIXED}, open(arg('--out', os.path.join(HERE, 'fit_best.json')), 'w'), indent=1)
