# Find the row of Frost Synth Bass numbers whose riff reads most like the record's intro.
# The record: bars 1-3 of PANIC!!! (the synth alone), measured by panic_lib.table. The synth plays the same riff
# (same notes, same off-grid steps) for 6 bars through tools/render --row, is measured the same way, and the score is
# panic_lib.distance (dB; 0 = the same). Random search, then rounds of small changes. Nothing is played.
#   panic_fit.py <record.wav> <render binary> [--rounds n] [--seed n] [--start "k=v,..."] [--only "k=v,..."] [--out best.json] [--sound id]
import sys, os, json, random, subprocess, tempfile, numpy as np, soundfile as sf, panic_lib as P
from concurrent.futures import ThreadPoolExecutor
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
REC, RENDER = sys.argv[1], sys.argv[2]
x, sr = P.read_mono(REC); BW = 0.5
# the bars the search is fitted on (--fit-bars, default bars 1 and 3) and the one HELD OUT (the other of the first three).
# Not bars 1+2 against bar 3: the record builds, bar 3 is 1-5 dB brighter in every band, so a too-bright synth looked
# better on it (the second review). Bar 2 sits between the two it is held out from.
FITB = [int(b) for b in (sys.argv[sys.argv.index('--fit-bars') + 1] if '--fit-bars' in sys.argv else '0,2').split(',')]
HOLD = [b for b in (0, 1, 2) if b not in FITB][0]
def rec_notes(bars): return [n for b in bars for n in P.riff(P.T0, 1, b)]
T = P.table(x, sr, rec_notes(FITB)); TB = P.bands(x, sr, rec_notes(FITB))
TH = P.table(x, sr, rec_notes([HOLD])); TBH = P.bands(x, sr, rec_notes([HOLD]))    # the held-out bar
# the third measure: how spiky the wave is. A note's peak over its level (dB), from 50 ms in to its end, averaged.
# The record stands about 7.6 dB, the first row 4.9: Drive was flattening the wave (the second review). Counted at CW.
def crest(y, r, notes):
    v = []
    for s0, e0, k in notes:
        seg = y[int((s0 + 0.05) * r):int(e0 * r)]
        if len(seg) > 100: v.append(20 * np.log10(np.abs(seg).max() / (np.sqrt(np.mean(seg * seg)) + 1e-12)))
    return float(np.mean(v))
CW = 0.5; CR = crest(x, sr, rec_notes(FITB)); CRH = crest(x, sr, rec_notes([HOLD]))
TMP = tempfile.mkdtemp(); NOTES = f'{TMP}/riff.csv'; BARS = 6; LEAD = 0.5; OVER = 0.060
def write_riff(path, bars=BARS, lead=LEAD):
    """the riff as it seems to be played: every note ends where the next starts, except the F before the early G
    (step 6), which is still held 60 ms into the G: on the record that G alone slides up into its pitch"""
    rows = P.riff(lead, bars)
    with open(path, 'w') as f:
        f.write('start_s,end_s,key,velocity\n')
        for n, (s, e, k) in enumerate(rows): f.write(f'{s:.4f},{e + (OVER if n % 8 == 5 else 0):.4f},{k},100\n')
write_riff(NOTES)
# the limits: restHz and startHz stay over 40 Hz (tools/synthtest's sane-row check), peak over 0.04 (at 0 the Peak knob
# would do nothing and the knob check fails); everything else as wide as the engine takes
SPAN = {'saw': (0, 1), 'underDb': (-10, 24), 'underSquare': (0, 1), 'pulse': (0, 1), 'width': (0.08, 0.5), 'apartCents': (0, 14),
        'openHz': (600, 20000), 'peak': (0.04, 0.5), 'riseMs': (0.2, 25), 'fallMs': (15, 900), 'follow': (0, 1.2),
        'drive': (0, 1.5), 'thinHz': (8, 45), 'dipHz': (400, 5000), 'dipDb': (-15, 0), 'dipQ': (0.3, 3)}
LOGS = ('openHz', 'fallMs', 'riseMs', 'thinHz', 'dipHz')
FIXED = {'onMs': 3, 'offMs': 25, 'fresh': 1, 'touch': 0.3, 'glideHeld': 1, 'trimDb': 0, 'startHz': 41, 'restHz': 41, 'bassLoss': 0, 'glideMs': 85, 'sag': 0, 'sagMs': 300, 'bandLow': 0}
EXTRA = [a for a in sys.argv[3:] if a.startswith('--fix=')]
for a in EXTRA:
    k, v = a[6:].split('='); FIXED[k] = float(v); SPAN.pop(k, None)

def render(row, tag, sound=None, sets=()):
    wav = f'{TMP}/{tag}.wav'; cmd = [RENDER, NOTES, wav]
    if sound: cmd += ['--sound', sound]
    for s in sets: cmd += ['--set', s]
    if row is not None:
        full = dict(FIXED); full.update(row)
        if 'startHz' in full and 'restHz' in full: full['startHz'] = min(full['startHz'], full['restHz'])   # a note starts at or under rest
        if full.get('saw', 1) + full.get('pulse', 0) < 0.05: full['saw'] = 0.05
        cmd += ['--row', ','.join(f'{k}={v:.6g}' for k, v in full.items())]
    subprocess.run(cmd, check=True, capture_output=True)
    y, r = sf.read(wav); return y[:, 0], r
def score(row, tag='x', detail=False, sound=None, sets=()):
    y, r = render(row, tag, sound, sets); H = P.table(y, r, P.riff(LEAD, BARS)); HB = P.bands(y, r, P.riff(LEAD, BARS)); C = crest(y, r, P.riff(LEAD, BARS))
    if detail: total, d, w = P.distance(T, H, detail=True); return total, d, w, P.band_distance(TB, HB, True), (P.distance(TH, H), P.band_distance(TBH, HB)), C
    return P.distance(T, H) + BW * P.band_distance(TB, HB) + CW * abs(C - CR)
def clamp(row): return {k: float(min(SPAN[k][1], max(SPAN[k][0], v))) for k, v in row.items() if k in SPAN}
def parse(text): return {a.split('=')[0]: float(a.split('=')[1]) for a in text.split(',') if a}

if __name__ == '__main__':
    if '--self' in sys.argv:
        # the record against itself: the floor for the scores above (bar 4 is left out: something else comes in on its last beat)
        for a, b, what in (((0, 2), (1,), 'bars 1+3 against bar 2 (the floor for the held-out score)'), ((0,), (1,), 'bar 1 against bar 2'),
                           ((0, 1), (2,), 'bars 1+2 against bar 3 (bar 3 is brighter: the record builds)')):
            A, B = rec_notes(a), rec_notes(b)
            h = P.distance(P.table(x, sr, A), P.table(x, sr, B)); bd = P.band_distance(P.bands(x, sr, A), P.bands(x, sr, B))
            print(f'the record, {what}: harmonics {h:.2f} dB, top-end bands {bd:.2f} dB, spikiness {crest(x, sr, A):.1f} against {crest(x, sr, B):.1f}')
        sys.exit(0)
    if '--only' in sys.argv or '--sound' in sys.argv:
        row = parse(arg('--only', '')) if '--only' in sys.argv else None
        total, d, w, (bd, bdd), (hh, hb), C = score(row, 'one', True, arg('--sound', '') or None, [a[6:] for a in sys.argv if a.startswith('--set=')])
        print(f'fitted bars {[b + 1 for b in FITB]}: harmonics {total:.2f} dB, top-end bands {bd:.2f} dB, spikiness {C:.1f} dB against the record {CR:.1f}; together {total + BW * bd + CW * abs(C - CR):.2f}')
        print(f'held-out bar {HOLD + 1}: harmonics {hh:.2f} dB, top-end bands {hb:.2f} dB, spikiness against {CRH:.1f}; together {hh + BW * hb + CW * abs(C - CRH):.2f}')
        if '--bands' in sys.argv:
            np.set_printoptions(precision=0, suppress=True, linewidth=250)
            print('bands, the synth minus the record, dB: mean over the 8 steps; looks across (5..245 ms), bands down (160-400, 400-1k, 1-2.5k, 2.5-6k, 6-12k)')
            print(np.round(np.nanmean(bdd, axis=0).T))
        if '--detail' in sys.argv:
            np.set_printoptions(precision=0, suppress=True, linewidth=250)
            print('the synth minus the record, dB (weighted mean by step, look and harmonic):')
            print('by step   ', np.round((d * w).sum(axis=(1, 2)) / w.sum(axis=(1, 2)), 1))
            print('by look   ', np.round((d * w).sum(axis=(0, 2)) / w.sum(axis=(0, 2)), 1))
            print('by harm   ', np.round((d * w).sum(axis=(0, 1)) / np.maximum(1e-9, w.sum(axis=(0, 1))), 1))
            print('rms by harm', np.round(np.sqrt((d * d * w).sum(axis=(0, 1)) / np.maximum(1e-9, w.sum(axis=(0, 1)))), 1))
        sys.exit(0)
    rounds = arg('--rounds', 8); random.seed(arg('--seed', 1)); pool = ThreadPoolExecutor(8)
    def many(rows): return list(pool.map(lambda a: score(a[1], f't{a[0]}'), enumerate(rows)))
    def rand(k): lo, hi = SPAN[k]; return float(np.exp(random.uniform(np.log(lo), np.log(hi)))) if k in LOGS else random.uniform(lo, hi)
    rows = [{k: rand(k) for k in SPAN} for _ in range(arg('--first', 96))]
    if '--start' in sys.argv: rows[0] = clamp({**rows[0], **parse(arg('--start', ''))})
    sc = many(rows); best = rows[int(np.argmin(sc))]; bs = min(sc); print(f'random search of {len(rows)}: best {bs:.2f}', flush=True)
    step = 0.22
    for r in range(rounds):
        tries = []
        for _ in range(64):
            t = dict(best)
            for k in random.sample(list(SPAN), random.choice((1, 1, 2, 3))):
                lo, hi = SPAN[k]
                if k in LOGS: t[k] = float(np.exp(np.log(t[k]) + random.gauss(0, step) * (np.log(hi) - np.log(lo))))
                else: t[k] = t[k] + random.gauss(0, step) * (hi - lo)
            tries.append(clamp(t))
        sc = many(tries); i = int(np.argmin(sc))
        if sc[i] < bs: bs, best = sc[i], tries[i]
        else: step *= 0.6
        print(f'round {r + 1}: {bs:.3f}  step {step:.3f}  ' + ','.join(f'{k}={v:.4g}' for k, v in best.items()), flush=True)
    print('BEST ' + ','.join(f'{k}={v:.5g}' for k, v in best.items()))
    json.dump({'score': bs, 'row': best, 'fixed': FIXED}, open(arg('--out', f'{TMP}/best.json'), 'w'), indent=1)
