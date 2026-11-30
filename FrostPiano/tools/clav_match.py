# How far is a Clavinet row from the record's keys? Plays a note list through tools/render (nothing aloud) and reads the
# render and the record's split-out keys the same way, over the same seconds:
# THE RECORD'S SPLIT-OUT "KEYS" ARE NOT ONLY THE CLAVINET: the machine left the synth bass's overtones in it (in the
# middle, left and right in step) and a bending instrument on the left (the guitar). The Clavinet has its own mark: its
# left side runs 60 to 170 degrees BEHIND its right at every pitch (tools/clav_sides.py). So the record is read only
# where that mark carries most of the sound (moments where 60% or more of the 200 Hz - 2 kHz energy has it), and only in
# the cells that have it; the render is read at the same moments, whole.
#   TONE    third-octave bands 100 Hz - 8 kHz, both sides' power added, the two made equally loud: rms of the difference, dB
#   STRIKE  the loudness from 40 ms before a strike to 300 ms after, averaged over the list's strikes: rms difference, dB
#   LET-GO  at the list's silences (every key up, the next strike 150 ms off or more): ms for the sound to fall from
#           6 dB to 26 dB under what it was (the median), as 6 dB for every doubling between the two
#   SIDES   left over right, octave bands 125 Hz - 4 kHz: rms of the difference, dB
#   score = TONE + STRIKE/2 + LET-GO/2 + SIDES/2      (0 = the same by these four readings; it is not a listen)
# Usage (RUN = uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile python):
#   $RUN tools/clav_match.py <keys-stem.flac> <notes.csv> [--piano id] [--clav "name=v,..."] [--row "name=v,..."] [--knob "name=v,..."]
#   $RUN tools/clav_match.py <keys-stem.flac> <notes.csv> --against <other-notes.csv>   the record's other passage by the same
#        readings (TONE, STRIKE, LET-GO, SIDES of one stretch of the record against another: how far the record is from itself)
#   --detail prints the bands; --keep out.wav keeps the render.
import sys, os, csv, subprocess, tempfile, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, sosfilt, stft
HERE = os.path.dirname(os.path.abspath(__file__)); RENDER = os.environ.get('CLAV_RENDER', f'{HERE}/render')
THIRDS = [100 * 2 ** (i / 3) for i in range(20)]           # 100 Hz ... 8 kHz
OCTS = [125, 250, 500, 1000, 2000, 4000]

def notes_of(path): return [(float(r[0]), float(r[1]), int(float(r[2]))) for r in list(csv.reader(open(path)))[1:] if len(r) >= 3]
def strikes_of(rows):
    out = []
    for s in sorted(r[0] for r in rows):
        if not out or s - out[-1] >= 0.06: out.append(s)
    return out
def stops_of(rows):
    out = []; ends = sorted(set(r[1] for r in rows)); starts = sorted(r[0] for r in rows)
    for e in ends:
        if any(s < e - 0.02 and x > e + 0.02 for s, x, _ in rows): continue          # something is still held
        nxt = next((s for s in starts if s > e - 0.02), None)
        if (nxt is None or nxt - e >= 0.15) and (not out or e - out[-1] > 0.3): out.append(e)
    return out

def cells(x, sr):
    """left and right as time-frequency cells: 46 ms windows every 10 ms, whatever the sample rate"""
    n = int(round(0.04644 * sr)); h = int(round(0.01 * sr))
    f, t, L = stft(x[:, 0], fs=sr, nperseg=n, noverlap=n - h, boundary=None, padded=False); _, _, R = stft(x[:, 1], fs=sr, nperseg=n, noverlap=n - h, boundary=None, padded=False)
    return f, L, R
def clav_mark(f, L, R):
    """which cells carry the Clavinet's mark (left behind right by 45 degrees or more), and which moments are mostly it"""
    ph = np.degrees(np.angle(L * np.conj(R))); mark = ph < -45
    k = (f >= 200) & (f < 2000); e = np.abs(L[k]) ** 2 + np.abs(R[k]) ** 2; tot = e.sum(axis=0) + 1e-20
    share = (e * mark[k]).sum(axis=0) / tot; loud = tot > np.percentile(tot, 95) * 10 ** (-25 / 10)
    blocks = np.convolve(share * loud, np.ones(5) / 5, mode='same')
    return mark, (blocks >= 0.6) & loud
def loudness(x, sr):   # the sound's power every 5 ms (150 Hz - 5 kHz), both sides added
    y = sosfiltfilt(butter(4, [150, 5000], btype='band', fs=sr, output='sos'), x, axis=0); p = (y ** 2).sum(axis=1) if y.ndim > 1 else y ** 2
    h = int(0.005 * sr); n = len(p) // h; return p[:n * h].reshape(n, h).mean(axis=1) + 1e-20

def read(path, a, b):
    r = sf.info(path).samplerate; x, sr = sf.read(path, start=int(max(0, a) * r), stop=int(b * r), always_2d=True)
    if x.shape[1] == 1: x = np.repeat(x, 2, axis=1)
    return x, sr

def measure(x, sr, rows, a, when=None):
    """the four readings of a stretch that starts at `a` seconds of the record. when=None: this IS the record (its
    Clavinet moments and cells are found and used); when=<moments>: a render, read whole at the record's moments"""
    f, L, R = cells(x, sr)
    if when is None: mark, when = clav_mark(f, L, R)
    else: mark = np.ones(L.shape, bool)
    n = min(L.shape[1], len(when)); use = when[:n]
    PL = (np.abs(L[:, :n]) ** 2 * mark[:, :n])[:, use].sum(axis=1); PR = (np.abs(R[:, :n]) ** 2 * mark[:, :n])[:, use].sum(axis=1)
    band = lambda P, lo, hi: float(P[(f >= lo) & (f < hi)].sum()) + 1e-20
    tone = np.array([10 * np.log10(band(PL, c / 2 ** (1 / 6), c * 2 ** (1 / 6)) + band(PR, c / 2 ** (1 / 6), c * 2 ** (1 / 6))) for c in THIRDS])
    sides = np.array([10 * np.log10(band(PL, c / 2 ** 0.5, c * 2 ** 0.5) / band(PR, c / 2 ** 0.5, c * 2 ** 0.5)) for c in OCTS])
    env = loudness(x, sr); at = lambda t: int(round((t - a) / 0.005)); clavAt = lambda t: bool(when[min(len(when) - 1, max(0, int(round((t - a) / 0.01)) - 2))])
    curves = []
    for s in strikes_of(rows):
        i = at(s)
        if i - 8 >= 0 and i + 60 < len(env) and clavAt(s + 0.06) and clavAt(s + 0.15): curves.append(env[i - 8:i + 60])
    strike = 10 * np.log10(np.mean(curves, axis=0)); strike -= strike.max()
    falls = []
    for e in stops_of(rows):
        i = at(e)
        if i - 30 < 0 or i + 50 >= len(env): continue
        seg = 10 * np.log10(env[i - 30:i + 50]); was = np.median(seg[:24])
        under26 = [j for j in range(24, len(seg)) if seg[j] < was - 26]
        if under26:   # from the last moment it was within 6 dB of what it had been, to the first 26 dB under
            j26 = under26[0]; j6 = next((q for q in range(j26, -1, -1) if seg[q] >= was - 6), 0)
            falls.append(max(5.0, (j26 - j6) * 5.0))
    return {'tone': tone, 'sides': sides, 'strike': strike, 'letgo': float(np.median(falls)) if falls else float('nan'), 'stops': len(falls), 'strikes': len(curves), 'when': when}

def distance(ref, got):
    w = np.ones(len(THIRDS)); off = np.sum((ref['tone'] - got['tone']) * w) / w.sum()
    tone = float(np.sqrt(np.mean((got['tone'] + off - ref['tone']) ** 2)))
    lo = np.maximum(ref['strike'], -30); la = np.maximum(got['strike'], -30); strike = float(np.sqrt(np.mean((lo - la) ** 2)))
    letgo = 6 * abs(np.log2(got['letgo'] / ref['letgo'])) if np.isfinite(ref['letgo']) and np.isfinite(got['letgo']) else 6.0
    sides = float(np.sqrt(np.mean((np.clip(ref['sides'], -20, 20) - np.clip(got['sides'], -20, 20)) ** 2)))
    return {'score': tone + 0.5 * strike + 0.5 * letgo + 0.5 * sides, 'tone': tone, 'strike': strike, 'letgo': float(letgo), 'sides': sides, 'tone_diff': got['tone'] + off - ref['tone']}

def render(notes_csv, a, piano='maybe-your-baby-clav', clav='', row='', knob='', keep=None):
    """the list's notes (record seconds) through the plugin's engine, as a stretch starting at `a`"""
    rows = notes_of(notes_csv); tmp = tempfile.mkdtemp(); shifted = f'{tmp}/n.csv'; wav = keep or f'{tmp}/r.wav'
    vel = [r for r in list(csv.reader(open(notes_csv)))[1:] if len(r) >= 4]
    with open(shifted, 'w') as f:
        f.write('start_s,end_s,key,velocity\n')
        for r in vel: f.write(f'{float(r[0]) - a + 0.5:.4f},{float(r[1]) - a + 0.5:.4f},{int(float(r[2]))},{int(float(r[3]))}\n')
    cmd = [RENDER, shifted, wav, '--piano', piano, '--tail', '1']
    for flag, text in (('--clav', clav), ('--row', row), ('--knob', knob)):
        for kv in [t for t in text.split(',') if t]: cmd += [flag, kv]
    subprocess.run(cmd, check=True, capture_output=True)
    x, sr = sf.read(wav, always_2d=True); return x[int(0.5 * sr):], sr     # (half a second of lead-in, taken off again)

def span(rows): return max(0.0, min(r[0] for r in rows) - 0.3), max(r[1] for r in rows) + 0.6

if __name__ == '__main__':
    stem, notes = sys.argv[1], sys.argv[2]
    opt = lambda k, d: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
    rows = notes_of(notes); a, b = span(rows); x, sr = read(stem, a, b); ref = measure(x, sr, rows, a)
    if '--against' in sys.argv:
        rows2 = notes_of(opt('--against', '')); a2, b2 = span(rows2); x2, sr2 = read(stem, a2, b2); got = measure(x2, sr2, rows2, a2); what = f'the record {a2:.1f}-{b2:.1f} s'
    else:
        y, sr2 = render(notes, a, opt('--piano', 'maybe-your-baby-clav'), opt('--clav', ''), opt('--row', ''), opt('--knob', ''), opt('--keep', None))
        y = y[:int((b - a) * sr2)]; got = measure(y, sr2, rows, a, ref['when']); what = f'{opt("--piano", "maybe-your-baby-clav")} playing the list'
    d = distance(ref, got)
    print(f'{what} against the record\'s keys {a:.1f}-{b:.1f} s ({ref["strikes"]} strikes, {ref["stops"]} silences, the Clavinet\'s mark on {100 * ref["when"].mean():.0f}% of the time):')
    print(f'  score {d["score"]:.2f}   TONE {d["tone"]:.2f} dB   STRIKE {d["strike"]:.2f} dB   LET-GO {d["letgo"]:.2f} (record {ref["letgo"]:.0f} ms, this {got["letgo"]:.0f} ms)   SIDES {d["sides"]:.2f} dB')
    if '--detail' in sys.argv:
        print('  third-octave, this minus the record (dB): ' + ' '.join(f'{f:.0f}:{v:+.1f}' for f, v in zip(THIRDS, d['tone_diff'])))
        print('  left over right (dB), record: ' + ' '.join(f'{f}:{v:+.1f}' for f, v in zip(OCTS, ref['sides'])) + '   this: ' + ' '.join(f'{f}:{v:+.1f}' for f, v in zip(OCTS, got['sides'])))
        print('  strike, dB under its top every 25 ms from -40 ms, record: ' + ' '.join(f'{v:.0f}' for v in ref['strike'][::5]) + '   this: ' + ' '.join(f'{v:.0f}' for v in got['strike'][::5]))
