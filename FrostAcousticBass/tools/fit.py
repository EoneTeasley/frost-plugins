# Fit a sound's row to the record: render the record's own notes through the engine with a candidate row, measure it
# the way the record is measured (tools/measure.py), keep the closest. Random search over the ranges, then rounds of
# trying each field a step up and down, the step halving when nothing gets closer.
#   fit.py <ref.wav> <notes.csv> <out.json> [rounds] [--hold <ref2.wav> <notes2.csv>]
# The renders: tools/render with late=0 (the record's note times are already a hand's). Life (strike-to-strike change) is
# fitted too: its draws come from a seed set at reset, so a candidate reads the same every time it is tried.
# --hold: also score the best on a stretch it was NOT fitted on, so a fit that only learned one stretch shows.
import sys, json, os, subprocess, tempfile, numpy as np
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import measure

HERE = os.path.dirname(os.path.abspath(__file__))
RANGES = {   # field: (low, high, log scale?)
    'soft': (0, 1, 0), 'pluckAt': (0.06, 0.48, 0), 'ring': (0.4, 8, 1), 'topRing': (0.05, 4, 1),
    'lowCutHz': (22, 130, 1), 'highCutHz': (1500, 16000, 1), 'buzz': (0, 1, 0), 'finger': (0, 3, 0), 'thump': (0, 2, 0), 'squeeze': (0, 3, 0), 'life': (0, 1, 0),
    'm0hz': (55, 140, 1), 'm0q': (0.7, 14, 1), 'm0db': (-12, 14, 0),
    'm1hz': (120, 280, 1), 'm1q': (0.7, 14, 1), 'm1db': (-12, 14, 0),
    'm2hz': (250, 600, 1), 'm2q': (0.4, 14, 1), 'm2db': (-12, 14, 0),
    'm3hz': (550, 2200, 1), 'm3q': (0.7, 14, 1), 'm3db': (-12, 14, 0),
    'm4hz': (1400, 5000, 1), 'm4q': (0.7, 10, 1), 'm4db': (-12, 14, 0)}

def clip(k, v): lo, hi, _ = RANGES[k]; return min(hi, max(lo, v))
def score(args):
    params, ref, notes = args
    fd, out = tempfile.mkstemp(suffix='.wav'); os.close(fd)
    try:
        cmd = [os.path.join(HERE, 'render'), notes, out, 'late=0', 'tail=0.3'] + [f'row.{k}={v:.6g}' for k, v in params.items()]
        subprocess.run(cmd, check=True, capture_output=True)
        return measure.distance(ref, measure.features(out, measure.notes_of(notes)))['score']
    finally: os.unlink(out)

def main():
    a = sys.argv[1:]; hold = None
    if '--hold' in a: i = a.index('--hold'); hold = (a[i + 1], a[i + 2]); a = a[:i] + a[i + 3:]
    refp, notes, outp = a[0], a[1], a[2]; rounds = int(a[3]) if len(a) > 3 else 6
    ref = measure.features(refp, measure.notes_of(notes)); rng = np.random.default_rng(7)
    def rand():
        p = {}
        for k, (lo, hi, lg) in RANGES.items(): p[k] = float(np.exp(rng.uniform(np.log(lo), np.log(hi)))) if lg else float(rng.uniform(lo, hi))
        return p
    with ProcessPoolExecutor(max_workers=int(os.environ.get('FIT_WORKERS', 6))) as ex:
        pop = [rand() for _ in range(int(os.environ.get('FIT_RANDOM', 240)))]
        for start in filter(None, os.environ.get('FIT_START', '').split(',')):   # earlier fits' results join the first round
            p = rand(); p.update({k: clip(k, v) for k, v in json.load(open(start))['params'].items() if k in RANGES}); pop.append(p)
        sc = list(ex.map(score, [(p, ref, notes) for p in pop]))
        order = np.argsort(sc); best, bs = pop[order[0]], sc[order[0]]
        print(f'random: best {bs:.2f}, median {np.median(sc):.2f}', flush=True)
        step = 0.25
        for r in range(rounds):
            tries = []
            for k, (lo, hi, lg) in RANGES.items():
                for sgn in (-1, 1):
                    p = dict(best); p[k] = clip(k, p[k] * np.exp(sgn * step * np.log(hi / lo) * 0.5)) if lg else clip(k, p[k] + sgn * step * (hi - lo) * 0.5); tries.append(p)
            pairs = [('ring', 'topRing'), ('soft', 'highCutHz'), ('m0hz', 'm1hz')]   # moved together: one at a time cannot find a longer ring for both
            for a2, b2 in pairs:
                for sgn in (-1, 1):
                    p = dict(best)
                    for k in (a2, b2): lo, hi, lg = RANGES[k]; p[k] = clip(k, p[k] * np.exp(sgn * step * np.log(hi / lo) * 0.5)) if lg else clip(k, p[k] + sgn * step * (hi - lo) * 0.5)
                    tries.append(p)
            s2 = list(ex.map(score, [(p, ref, notes) for p in tries]))
            i = int(np.argmin(s2))
            # take every field whose move helped, together, if that is better still; else the single best move
            helped = [j for j in range(len(tries)) if s2[j] < bs]
            if helped:
                comb = dict(best)
                for j in [j for j in helped if j < 2 * len(RANGES)]:
                    k = list(RANGES)[j // 2]
                    if s2[j] == min(s2[jj] for jj in helped if jj < 2 * len(RANGES) and list(RANGES)[jj // 2] == k): comb[k] = tries[j][k]
                cs = score((comb, ref, notes))
                if cs < s2[i]: best, bs = comb, cs
                else: best, bs = tries[i], s2[i]
            else: step *= 0.5
            print(f'round {r + 1}: {bs:.2f} (step {step:.3f})', flush=True)
    res = {'score': bs, 'params': best}
    if hold:
        href = measure.features(hold[0], measure.notes_of(hold[1])); res['hold'] = score((best, href, hold[1]))
        print(f"held-out stretch: {res['hold']:.2f}")
    json.dump(res, open(outp, 'w'), indent=1); print(json.dumps(res, indent=1))

if __name__ == '__main__': main()
