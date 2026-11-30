# Our WHOLE MIDI against the record, the whole song (his ask, 2026-11-25: "you should be comparing it to our whole midi").
# For every note of all three parts (roots, octave line, main), how loud its own pitch is in the record and in ours, read
# in the same 30-170 ms after the strike. A note is only read where no note of another part sits on it or an octave/
# twelfth below it (that note's harmonics would be read instead). Each source is put on the roots part's median (0 dB),
# so the table is the BALANCE of the parts: how loud the octave line and the main part stand against the roots, on the
# record and in ours, section by section. The record is read without its singing (bass + other stems; and bass alone).
# Also: where each part's strike lands (onset of its pitch's energy, record minus ours, ms). Offline, nothing played.
#   wholemidi.py <dir with proj-{roots,secondary,main}.wav> <dir with stems/> [octave_db] [main_db] [main_db for keys 40 and up: needs proj-mainlo.wav + proj-mainhi.wav]
import soundfile as sf, numpy as np, csv, sys
from scipy.signal import resample_poly
S, T = sys.argv[1:3]; OCT = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0; MAIN = float(sys.argv[4]) if len(sys.argv) > 4 else 0.0; HI = float(sys.argv[5]) if len(sys.argv) > 5 else MAIN
sr = 48000; N = '~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x, r = sf.read(p); x = x.mean(1) if x.ndim > 1 else x
    return resample_poly(x, 480, 441) if r == 44100 else x
st = {k: mono(f'{T}/stems/{k}.wav') for k in ('bass', 'other')}
parts = {p: mono(f'{S}/proj-{p}.wav') for p in ('roots', 'secondary', 'main')}
L = min(len(st['bass']), *map(len, parts.values()))
fit = lambda x: np.pad(x, (0, max(0, L - len(x))))[:L]
parts = {k: v[:L] for k, v in parts.items()}; parts["secondary"] = parts["secondary"] * 10 ** (OCT / 20); parts["main"] = parts["main"] * 10 ** (MAIN / 20) if HI == MAIN else fit(mono(f"{S}/proj-mainlo.wav")) * 10 ** (MAIN / 20) + fit(mono(f"{S}/proj-mainhi.wav")) * 10 ** (HI / 20)
src = {'record bass+other': st['bass'][:L] + st['other'][:L], 'record bass stem': st['bass'][:L], 'ours': sum(parts.values())}
rd = lambda f: [(float(r['start_time_s']), float(r['end_time_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(f'{N}/whole-song-{f}.csv'))]
notes = {p: rd(p) for p in ('roots', 'secondary', 'main')}
hz = lambda k: 440 * 2 ** ((k - 69) / 12)
def tone(x, f, a, b):
    i, j = int(a * sr), int(b * sr); seg = x[i:j]; n = len(seg)
    if n < 64: return np.nan
    w = np.hanning(n); t = np.arange(n) / sr
    return np.abs((seg * w * np.exp(-2j * np.pi * f * t)).sum()) / w.sum()
def onset(x, f, a):   # time the pitch's energy first reaches half its peak, -40..+120 ms around the written strike
    ts = np.arange(a - 0.04, a + 0.12, 0.002)
    e = np.array([tone(x, f, t - 0.015, t + 0.015) for t in ts]); k = np.argmax(e >= 0.5 * np.nanmax(e)); return (ts[k] - a) * 1000
SEC = [('intro (no singing)', 0, 29.2), ('verse 1', 29.2, 76.2), ('interlude', 76.2, 99.7), ('verse 2 to the end', 99.7, 200)]
rows = []
for p, ns in notes.items():
    others = [n for q, m in notes.items() if q != p for n in m]
    for a, b, k in ns:
        if b - a < 0.12: continue
        w0, w1 = a + 0.03, min(b, a + 0.17)
        if any(oa < w1 and ob > w0 and k - ok in (0, 12, 19, 24) for oa, ob, ok in others): continue
        lv = {s: 20 * np.log10(tone(x, hz(k), w0, w1) + 1e-12) for s, x in src.items()}
        rows.append((p, a, k, lv))
print(f'{len(rows)} notes read clear of the other parts, of {sum(map(len, notes.values()))}; octave line {OCT:+.0f} dB, main part {MAIN:+.0f} dB (its notes from key 40 up {HI:+.0f} dB) in ours')
name = {'roots': 'roots', 'secondary': 'octave line', 'main': 'main part'}
for s in src:
    ref = np.median([r[3][s] for r in rows if r[0] == 'roots'])
    for r in rows: r[3][s + ' rel'] = r[3][s] - ref
print('\neach part against the roots (median dB), the record without its singing vs ours:')
print('%-20s %-12s %6s %14s %14s %8s %9s' % ('section', 'part', 'notes', 'rec bass+other', 'rec bass stem', 'ours', 'ours-rec'))
for sn, s0, s1 in SEC + [('WHOLE SONG', 0, 999)]:
    for p in ('roots', 'secondary', 'main'):
        rr = [r for r in rows if r[0] == p and s0 <= r[1] < s1]
        if not rr: continue
        m = {s: np.median([r[3][s + ' rel'] for r in rr]) for s in src}
        print('%-20s %-12s %6d %+14.1f %+14.1f %+8.1f %+9.1f' % (sn, name[p], len(rr), m['record bass+other'], m['record bass stem'], m['ours'], m['ours'] - m['record bass+other']))
print('\nmain part by register, against the roots (median dB):')
for lo, hi in ((0, 40), (40, 48), (48, 55), (55, 80)):
    rr = [r for r in rows if r[0] == 'main' and lo <= r[2] < hi]
    if len(rr) < 5: continue
    print(f'  keys {lo}-{hi-1}: {len(rr)} notes, record {np.median([r[3]["record bass+other rel"] for r in rr]):+.1f}, ours {np.median([r[3]["ours rel"] for r in rr]):+.1f}')
print('\nwhere the strike lands, record minus ours (ms, median and middle half), from the pitch\'s own energy:')
for p in ('roots', 'secondary', 'main'):
    rr = [r for r in rows if r[0] == p]; rr = rr[::max(1, len(rr) // 60)]
    d = np.array([onset(src['record bass+other'], hz(r[2]), r[1]) - onset(src['ours'], hz(r[2]), r[1]) for r in rr])
    print(f'  {name[p]}: {len(d)} notes, {np.median(d):+.0f} ms (middle half {np.percentile(d,25):+.0f}..{np.percentile(d,75):+.0f})')
