# evolve.py for a LONG note whose pitch moves while it is held (Maybe Your Baby's Moog bass creeps up 45 cents in a
# note's first 0.7 s): the level of each harmonic of the note's lowest oscillator in slices from 50 ms to 1.2 s, the
# pitch re-read in every slice (a 40-cent drift moves the 28th harmonic clean off a 100 ms window otherwise), and the
# note's loudness from before it starts. `key` is the key whose pitch is the LOWEST oscillator's (no octave shift).
#   evolve_long.py <file.wav> <notes.csv> <key> [--min s] [--json out.json] [--quiet] [--from s --to s] [--k 28] [--pick odd|even]
# Only notes that start from quiet are read (a note slid into has no start); --pick odd|even takes every other one of
# them, for scoring the record against itself.
import sys, json, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
SLICES = [0.05, 0.10, 0.15, 0.20, 0.30, 0.40, 0.50, 0.65, 0.80, 1.00, 1.20]; WIN = 0.10; K = 28; PAD = 65536
_F = {}
def FREQ(sr):
    if sr not in _F: _F[sr] = np.fft.rfftfreq(PAD, 1 / sr)
    return _F[sr]

def read(path, key, least=1.0, a=None, b=None):
    rows = [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(path))]
    return [(s, e) for s, e, k in rows if k == key and e - s >= least and (a is None or s >= a) and (b is None or e <= b)]

START = 0.06   # a note begins where its level passes this share of what it holds (-24 dB): its FIRST sound. (At a quarter,
               # the first try, a slow swell was cut off the front of every note and the fit made the synth come on too fast.)
def refine(x, sr, notes, clean=True):
    """each note's start moved to where its level comes up: the LAST moment, from 200 ms before the listed start to
    150 ms after, that the level is still under START (6%) of what the note holds (a pitch reader's starts are late, and
    a note that slides in from another has no start of its own). clean: notes with no such quiet moment are left out
    (they were slid into, so their filter is already part of the way down), as is one whose level never settles."""
    y = sosfiltfilt(butter(4, [30, 900], btype='band', fs=sr, output='sos'), x); h = int(0.004 * sr); out = []
    for s, e in notes:
        i0 = int((s - 0.2) * sr)
        if i0 < 0: i0 = 0
        s0 = i0 / sr; env = np.array([np.sqrt(np.mean(y[i0 + q * h:i0 + q * h + 3 * h] ** 2)) for q in range(int((e - s0) / 0.004))])
        first = int((s + 0.15 - s0) / 0.004); held = np.percentile(env[first:], 80)
        under = np.nonzero(env[:first] < START * held)[0]
        if len(under) == 0:
            if not clean: out.append((s, e))
            continue
        out.append((s0 + (under[-1] + 1) * 0.004, e))
    return out

def measure(x, sr, notes, key, k=K):
    f0 = 440 * 2 ** ((key - 69) / 12); n = int(WIN * sr); w = np.hanning(n); t = np.arange(n) / sr
    y = sosfiltfilt(butter(4, [25, 2000], btype='band', fs=sr, output='sos'), x)
    P = np.zeros((len(SLICES), k)); cnt = np.zeros(len(SLICES)); cents = [[] for _ in SLICES]; envs = []
    for s, e in notes:
        for j, c in enumerate(SLICES):
            if s + c + WIN / 2 > e: continue
            i = int((s + c - WIN / 2) * sr); seg = x[i:i + n]
            if len(seg) < n: continue
            # one long transform of the slice (0.7 Hz steps), read at the harmonics of the pitch that holds the most of
            # its first six (this slice's own pitch, within 80 cents of the key)
            S = np.abs(np.fft.rfft(seg * w, PAD)) * 2 / w.sum(); at = lambda fr: np.interp(fr, FREQ(sr), S)
            cand = f0 * 2 ** (np.linspace(-80, 80, 41) / 1200); v = sum(at(h * cand) for h in (1, 2, 3, 4, 5, 6)); f = cand[int(np.argmax(v))]
            P[j] += at(np.arange(1, k + 1) * f) ** 2; cnt[j] += 1; cents[j].append(1200 * np.log2(f / f0))
        i0 = int((s - 0.06) * sr); h = int(0.005 * sr); m = int(0.01 * sr)
        ev = [np.mean(y[i0 + q * h:i0 + q * h + m] ** 2) if i0 + q * h + m < len(y) and s - 0.06 + q * 0.005 < e else np.nan for q in range(270)]
        envs.append(ev)
    P /= np.maximum(1, cnt)[:, None]; env = np.nanmean(np.array(envs), axis=0)
    return {'notes': len(notes), 'hz': f0, 'slices': SLICES, 'count': cnt.tolist(), 'harm_db': (10 * np.log10(P + 1e-20)).tolist(),
            'cents': [float(np.median(c)) if c else float('nan') for c in cents], 'env_db': (10 * np.log10(env + 1e-20)).tolist()}

if __name__ == '__main__':
    p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3])
    opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
    x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
    a = opt('--from', None) if '--from' in sys.argv else None; b = opt('--to', None) if '--to' in sys.argv else None
    rows = refine(x, sr, read(notes, key, opt('--min', 1.0), a, b))
    if '--pick' in sys.argv: rows = rows[(0 if sys.argv[sys.argv.index('--pick') + 1] == 'odd' else 1)::2]
    m = measure(x, sr, rows, key, int(opt('--k', K)))
    if '--json' in sys.argv: json.dump(m, open(sys.argv[sys.argv.index('--json') + 1], 'w'))
    if '--quiet' not in sys.argv:
        H = np.array(m['harm_db']); H -= H.max()
        print('starts: ' + ' '.join(f'{s:.2f}' for s, e in rows))
        print(f"{p.split('/')[-1]}: {m['notes']} notes of key {key}; harmonics of {m['hz']:.2f} Hz (dB, 0 = the strongest cell)")
        print('  k     Hz | ' + ' '.join(f'{c * 1000:5.0f}' for c in SLICES) + '  ms after the start')
        for k in range(len(H[0])): print(f'{k + 1:3d} {(k + 1) * m["hz"]:6.0f} | ' + ' '.join(f'{H[j][k]:5.1f}' for j in range(len(SLICES))))
        print('cents     | ' + ' '.join(f'{c:+5.0f}' for c in m['cents']))
        print('notes     | ' + ' '.join(f'{c:5.0f}' for c in m['count']))
        e = np.array(m['env_db']); e -= np.nanmax(e[20:120]); print('loudness, dB under its top, every 20 ms from 60 ms before the start:')
        print(' '.join(f'{v:5.1f}' for v in e[::4][:60]))
