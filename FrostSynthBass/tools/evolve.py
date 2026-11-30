# How ONE kind of note is built and how it moves, averaged over every time it is played: the level of each harmonic
# (of the oscillator an octave UNDER the key, so both oscillators' harmonics are counted) in slices through the note,
# and the note's loudness from before it starts to after it ends. Run on the record's bass and on the synth's render
# of the same notes, the two tables are what "sounds like it" is measured by (tools/fit.py compares them).
#   evolve.py <file.wav> <notes.csv> <key> [--tune cents] [--min s] [--slices n] [--refine] [--json out.json] [--quiet] [--from s --to s]
# --slices n reads only a note's first n slices (short notes); --refine moves each listed start to where the level comes up
import sys, json, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
K = 28; SLICES = [0.06 + 0.04 * j for j in range(11)]; WIN = 0.12   # slice centres, seconds after the note starts

def read(path, key, least=0.45, a=None, b=None):
    rows = [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(path))]
    return [(s, e) for s, e, k in rows if k == key and e - s >= least and (a is None or s >= a) and (b is None or e <= b)]

def refine(x, sr, notes):
    """each note's start moved to where its level really comes up: the first moment, from 150 ms before the listed start
    to 100 ms after, that the level passes a quarter of what the note holds (a pitch reader's starts are 20-140 ms late)"""
    y = sosfiltfilt(butter(4, [45, 900], btype='band', fs=sr, output='sos'), x); h = int(0.004 * sr); out = []
    for s, e in notes:
        i0 = int((s - 0.15) * sr)
        if i0 < 0: out.append((s, e)); continue
        env = np.array([np.sqrt(np.mean(y[i0 + q * h:i0 + q * h + 3 * h] ** 2)) for q in range(int((e - s + 0.15) / 0.004))])
        held = np.percentile(env[int(0.15 / 0.004):], 80) if len(env) > 45 else env.max(); quiet = env[:20].min()
        if quiet > 0.5 * held: out.append((s, e)); continue      # it never was quiet before the note: nothing to find, keep the listed start
        q = int(np.argmax(env[:int(0.25 / 0.004)] > 0.25 * held)); out.append((s - 0.15 + q * 0.004, e))
    return out


def measure(x, sr, notes, key, tune=0.0, shift=0.0):
    f0 = 440 * 2 ** ((key - 12 - 69) / 12) * 2 ** (tune / 1200)   # the oscillator an octave under the key
    n = int(WIN * sr); w = np.hanning(n); t = np.arange(n) / sr
    y = sosfiltfilt(butter(4, [25, 2000], btype='band', fs=sr, output='sos'), x)
    P = np.zeros((len(SLICES), K)); envs = []; used = 0
    for s, e in notes:
        s += shift
        # the note's true pitch, within 1.5% of where the key says (the record drifts a little)
        c = int((s + 0.25) * sr); seg = x[c - n:c + n]
        if len(seg) < 2 * n: continue
        tt = np.arange(len(seg)) / sr; ww = np.hanning(len(seg)); best = (0, f0)
        for f in f0 * (1 + np.linspace(-0.015, 0.015, 31)):
            v = sum(abs(np.sum(seg * ww * np.exp(-2j * np.pi * k * f * tt))) for k in (2, 3, 4, 6, 8))
            if v > best[0]: best = (v, f)
        f = best[1]; E = np.exp(-2j * np.pi * np.outer(np.arange(1, K + 1) * f, t))
        for j, c in enumerate(SLICES):
            i = int((s + c - WIN / 2) * sr); seg = x[i:i + n]
            if len(seg) == n: P[j] += (2 * np.abs(E @ (seg * w)) / w.sum()) ** 2
        i0 = int((s - 0.06) * sr); h = int(0.005 * sr); m = int(0.01 * sr)
        envs.append([np.mean(y[i0 + q * h:i0 + q * h + m] ** 2) for q in range(170)]); used += 1
    P /= max(1, used); env = np.mean(envs, axis=0)
    return {'notes': used, 'hz': f0, 'harm_db': (10 * np.log10(P + 1e-20)).tolist(), 'env_db': (10 * np.log10(env + 1e-20)).tolist(),
            'env_t': [(-0.06 + 0.005 * q + 0.005) for q in range(170)]}

if __name__ == '__main__':
    p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3])
    opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
    x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
    a = opt('--from', None) if '--from' in sys.argv else None; b = opt('--to', None) if '--to' in sys.argv else None
    if '--slices' in sys.argv: SLICES[:] = SLICES[:int(opt('--slices', 11))]   # a short note: only its first slices
    rows = read(notes, key, opt('--min', 0.45), a, b)
    if '--refine' in sys.argv: rows = refine(x, sr, rows)
    m = measure(x, sr, rows, key, opt('--tune', 0))
    if '--json' in sys.argv: json.dump(m, open(sys.argv[sys.argv.index('--json') + 1], 'w'))
    if '--quiet' not in sys.argv:
        H = np.array(m['harm_db']); H -= H[3:8].max()
        print(f"{p.split('/')[-1]}: {m['notes']} notes of key {key}; harmonics of {m['hz']:.2f} Hz (dB, 0 = the strongest in the note's middle)")
        print('  k     Hz | ' + ' '.join(f'{c * 1000:5.0f}' for c in SLICES) + '  ms after the start')
        for k in range(K): print(f'{k + 1:3d} {(k + 1) * m["hz"]:6.0f} | ' + ' '.join(f'{H[j][k]:5.1f}' for j in range(len(SLICES))))
        e = np.array(m['env_db']); e -= e[20:80].max(); print('loudness, dB under its top, every 10 ms from 55 ms before the start:')
        print(' '.join(f'{v:5.1f}' for v in e[::2]))
