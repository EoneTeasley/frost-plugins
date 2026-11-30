# fit.py for a record whose bass notes are LONG and move for a second (Maybe Your Baby): find the row of numbers whose
# notes read most like the record's on TWO keys at once (so how far the filter follows the keyboard is fitted too).
# The record's notes are measured by evolve_long.py (each harmonic's level in 11 slices from 50 ms to 1.2 s, the pitch
# re-read per slice, and the loudness as the note comes on and settles). The synth plays notes of the same keys, is
# measured the same way, and the score is how far apart the tables are, in dB (0 = the same).
#   fit_long.py <key:target.json> <key:target.json> [--rounds n] [--seed n] [--start "name=value,..."] [--out best.json]
#   fit_long.py ... --start "<a whole row>" --only a,b,c   search only those numbers, the rest held at --start
#   fit_long.py ... --only-score "name=value,..."      one row's score, with the table of differences
#   fit_long.py ... --sound holyghost                  a sound of the list as it is (the wrong-sound control)
#   fit_long.py <key:a.json> ... --against <key:b.json> ...   the record against itself (two halves of the song)
# `key` is the RECORD's key (its lowest tone); the synth is played an octave higher (its lower oscillator is the low tone).
# --tune cents is the record's tuning (default 30). Nothing is played. The renderer is tools/render with --row.
import sys, os, json, random, subprocess, tempfile, numpy as np, soundfile as sf
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import evolve_long as ev
HERE = os.path.dirname(os.path.abspath(__file__))
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
TUNE = arg('--tune', 30.0); RENDER = os.environ.get('FIT_RENDER', f'{HERE}/render'); FLOOR = 42.0
pairs = [a for a in sys.argv[1:] if ':' in a and a.split(':')[0].isdigit()]
cut = sys.argv.index('--against') if '--against' in sys.argv else len(sys.argv)
first = [a for a in sys.argv[1:cut] if a in pairs]; second = [a for a in sys.argv[cut:] if a in pairs]
load = lambda a: (int(a.split(':')[0]), json.load(open(a.split(':', 1)[1])))
TARGETS = [load(a) for a in first]
T = tempfile.mkdtemp(); NOTES = f'{T}/notes.csv'
# the notes the synth plays: four of each key, 1.5 s long, 2.6 s apart (the filter is back at rest before the next)
with open(NOTES, 'w') as f:
    f.write('start_s,end_s,pitch_midi,velocity\n'); t = 0.5
    for key, _ in TARGETS:
        for _ in range(4): f.write(f'{t:.4f},{t + 1.5:.4f},{key + 12},100\n'); t += 2.6
SPAN = {'underDb': (-6, 30), 'underSquare': (0, 1), 'restHz': (15, 160), 'openHz': (80, 2500), 'peak': (0.0, 0.92), 'riseMs': (0.5, 150), 'fallMs': (60, 900),
        'follow': (0.3, 1.2), 'bassLoss': (0.0, 1.0), 'onMs': (1, 400), 'thinHz': (20, 130), 'drive': (0.0, 1.0), 'sag': (0, 14), 'sagMs': (100, 1500), 'bandLow': (0.05, 1.0), 'sinkOct': (0.0, 3.0), 'sinkMs': (150, 4000)}
LOGS = ('restHz', 'openHz', 'fallMs', 'riseMs', 'sagMs', 'onMs', 'sinkMs')
FIXED = {'apartCents': 0, 'saw': 1, 'pulse': 0, 'offMs': 25, 'startHz': 2000, 'glideMs': 0, 'touch': 0}   # startHz over rest: the engine starts a note AT rest

def distance(TH, TE, H, E, cnt):
    """two tables: the harmonics (the record's loud cells counting most, cells fewer than half the notes reach left out),
    and the loudness from 30 ms to 1.2 s after the start"""
    TH, H = np.array(TH), np.array(H); ok = (np.array(cnt) >= 0.5 * max(cnt))[:, None] * np.ones_like(TH, bool)
    w = np.clip((TH - TH[ok].max() + FLOOR) / 30, 0, 1) * ok; off = np.sum((TH - H) * w) / np.sum(w); d = H + off - TH
    harm = np.sqrt(np.sum(w * d * d) / np.sum(w))
    a, b = 18, 250; e = np.array(E[a:b]); te = np.array(TE[a:b]); m = np.isfinite(e) & np.isfinite(te)
    env = np.sqrt(np.mean(((e[m] - e[m].mean()) - (te[m] - te[m].mean())) ** 2))
    return harm, env, d

def measure_row(row, tag='x', sound=None):
    wav = f'{T}/{tag}.wav'; cmd = [RENDER, NOTES, wav, '--tail', '1.0', '--set', f'tune={TUNE}']
    if sound: cmd += ['--sound', sound]
    else: full = dict(FIXED); full.update(row); cmd += ['--row', ','.join(f'{k}={v:.5g}' for k, v in full.items())]
    subprocess.run(cmd, check=True, capture_output=True)
    x, sr = sf.read(wav); x = x[:, 0]; out = []
    # (the synth's notes are lined up exactly as the record's were: by where their level comes up)
    for key, _ in TARGETS: out.append(ev.measure(x, sr, ev.refine(x, sr, ev.read(NOTES, key + 12, 1.0)), key, len(TARGETS[0][1]['harm_db'][0])))
    return out

def score(row, tag='x', detail=False, sound=None):
    ms = measure_row(row, tag, sound); total = 0; parts = []
    for (key, tg), m in zip(TARGETS, ms):
        k = min(len(tg['harm_db'][0]), len(m['harm_db'][0]))
        harm, env, d = distance(np.array(tg['harm_db'])[:, :k], tg['env_db'], np.array(m['harm_db'])[:, :k], m['env_db'], tg['count'])
        total += harm + 0.5 * env; parts.append((key, harm, env, d, m))
    total /= len(TARGETS)
    return (total, parts) if detail else total

def show(total, parts):
    print(f'score {total:.2f}  ' + '  '.join(f'[key {k}: harmonics {h:.2f} dB, loudness {e:.2f} dB]' for k, h, e, _, _ in parts))

def clamp(row): return {k: float(min(SPAN[k][1], max(SPAN[k][0], v))) for k, v in row.items()}
def parse(text): return {a.split('=')[0]: float(a.split('=')[1]) for a in text.split(',')}

if __name__ == '__main__':
    if second:   # the record against itself
        tot = 0
        for (key, a), (key2, b) in zip(TARGETS, [load(x) for x in second]):
            k = min(len(a['harm_db'][0]), len(b['harm_db'][0])); cnt = np.minimum(a['count'], b['count'])
            harm, env, _ = distance(np.array(a['harm_db'])[:, :k], a['env_db'], np.array(b['harm_db'])[:, :k], b['env_db'], cnt)
            print(f'key {key}: harmonics {harm:.2f} dB, loudness {env:.2f} dB'); tot += harm + 0.5 * env
        print(f'score {tot / len(TARGETS):.2f}'); sys.exit(0)
    if '--sound' in sys.argv: show(*score({}, 'snd', True, arg('--sound', ''))); sys.exit(0)
    if '--only-score' in sys.argv:
        total, parts = score(parse(arg('--only-score', '')), 'one', True); show(total, parts)
        for key, harm, env, d, m in parts:
            tg = dict(TARGETS)[key]; TH = np.array(tg['harm_db'])[:, :d.shape[1]]
            print(f'key {key}: the synth minus the record, dB, by harmonic (down) and slice (across: ' + ' '.join(f'{int(c * 1000)}' for c in ev.SLICES) + ' ms)')
            for k in range(d.shape[1]): print(f'{k + 1:3d} {(k + 1) * tg["hz"]:5.0f} | ' + ' '.join(f'{d[j][k]:+5.1f}' if TH[j][k] > TH.max() - FLOOR else '    .' for j in range(len(ev.SLICES))))
            print('cents     | ' + ' '.join(f'{c:+5.0f}' for c in m['cents']) + '   (the record: ' + ' '.join(f'{c:+.0f}' for c in tg['cents']) + ')')
        sys.exit(0)
    if '--only' in sys.argv:   # search only these numbers; every other one is held where --start puts it
        held = parse(arg('--start', '')); free = arg('--only', '').split(',')
        FIXED.update({k: v for k, v in held.items() if k not in free}); SPAN = {k: SPAN[k] for k in free}
    rounds = arg('--rounds', 8); random.seed(arg('--seed', 1)); pool = ThreadPoolExecutor(8)
    def many(rows): return list(pool.map(lambda a: score(a[1], f't{a[0]}'), enumerate(rows)))
    draw = lambda k: float(np.exp(random.uniform(np.log(SPAN[k][0]), np.log(SPAN[k][1])))) if k in LOGS else random.uniform(*SPAN[k])
    rows = [{k: draw(k) for k in SPAN} for _ in range(arg('--random', 96))]
    if '--start' in sys.argv: rows[0] = clamp({k: v for k, v in {**rows[0], **parse(arg('--start', ''))}.items() if k in SPAN})
    sc = many(rows); best = rows[int(np.argmin(sc))]; bs = min(sc); print(f'random search of {len(rows)}: best {bs:.2f}', flush=True)
    step = 0.25
    for r in range(rounds):
        tries = []
        for _ in range(64):
            t = dict(best)
            for k in random.sample(list(SPAN), random.choice((1, 1, 2, 3))):
                lo, hi = SPAN[k]
                if k in LOGS: t[k] = float(np.exp(np.log(t[k]) + random.gauss(0, step) * (np.log(hi) - np.log(lo)) * 0.5))
                else: t[k] = t[k] + random.gauss(0, step) * (hi - lo)
            tries.append(clamp(t))
        sc = many(tries); i = int(np.argmin(sc))
        if sc[i] < bs: bs, best = sc[i], tries[i]
        else: step *= 0.6
        print(f'round {r + 1}: {bs:.3f}  step {step:.3f}  ' + ','.join(f'{k}={v:.4g}' for k, v in best.items()), flush=True)
    print('BEST ' + ','.join(f'{k}={v:.5g}' for k, v in {**FIXED, **best}.items()))
    json.dump({'score': bs, 'row': best, 'fixed': FIXED}, open(arg('--out', os.path.join(HERE, 'fit_long_best.json')), 'w'), indent=1)
