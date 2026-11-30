# Each note of our whole MIDI made as loud, against its own part, as the same note is on the record (2026-11-25, his
# "you should be comparing it to our whole midi"). For every note read clear of the other parts (as wholemidi.py reads
# them), record minus ours, less that part's median: how much harder or softer the record plays THAT note than the
# part's middle note. That becomes a velocity through Soft's own measured curve (velocity -> level of the note's pitch,
# 30-170 ms, keys 31/43/55: only about 20 dB from velocity 8 to 127, because the squeeze evens it). Notes that cannot be
# read keep 88. The part's median offset is printed as the Volume knob change. Writes <out>/whole-song-<part>.csv.
#   velfit.py <dir with proj-*.wav as now (all at velocity 88)> <dir with stems/> <out dir> [bass|bassother]
import soundfile as sf, numpy as np, csv, sys, os
from scipy.signal import resample_poly
S, T, OUT = sys.argv[1:4]; REF = sys.argv[4] if len(sys.argv) > 4 else 'bassother'
sr = 48000; N = '~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x, r = sf.read(p); x = x.mean(1) if x.ndim > 1 else x
    return resample_poly(x, 480, 441) if r == 44100 else x
st = {k: mono(f'{T}/stems/{k}.wav') for k in ('bass', 'other')}
parts = {p: mono(f'{S}/proj-{p}.wav') for p in ('roots', 'secondary', 'main')}
L = min(len(st['bass']), *map(len, parts.values()))
rec = st['bass'][:L] + (st['other'][:L] if REF == 'bassother' else 0); ours = sum(v[:L] for v in parts.values())
hz = lambda k: 440 * 2 ** ((k - 69) / 12)
def tone(x, f, a, b):
    seg = x[int(a * sr):int(b * sr)]; n = len(seg)
    if n < 64: return np.nan
    w = np.hanning(n); t = np.arange(n) / sr
    return np.abs((seg * w * np.exp(-2j * np.pi * f * t)).sum()) / w.sum()
# Soft's velocity curve (dB against velocity 88), the mean of keys 31, 43 and 55, measured with tools/render
VEL = np.array([8, 16, 24, 32, 44, 56, 72, 88, 104, 127]); DB = np.array([-18.7, -11.2, -7.5, -5.2, -3.3, -2.1, -0.8, 0.0, 0.7, 1.8])
vel_for = lambda d: int(round(np.interp(np.clip(d, DB[0], DB[-1]), DB, VEL)))
rows = {p: [r for r in csv.DictReader(open(f'{N}/whole-song-{p}.csv'))] for p in parts}
os.makedirs(OUT, exist_ok=True)
name = {'roots': 'roots', 'secondary': 'octave line', 'main': 'main part'}
for p, rs in rows.items():
    others = [(float(r['start_time_s']), float(r['end_time_s']), int(r['pitch_midi'])) for q in rows if q != p for r in rows[q]]
    diff = {}
    for i, r in enumerate(rs):
        a, b, k = float(r['start_time_s']), float(r['end_time_s']), int(r['pitch_midi'])
        if b - a < 0.12: continue
        w0, w1 = a + 0.03, min(b, a + 0.17)
        if any(oa < w1 and ob > w0 and k - ok in (0, 12, 19, 24) for oa, ob, ok in others): continue
        diff[i] = 20 * np.log10((tone(rec, hz(k), w0, w1) + 1e-12) / (tone(ours, hz(k), w0, w1) + 1e-12))
    med = np.median(list(diff.values()))
    # one reading is noisy (the stems are a machine's split); a player's accents REPEAT with the riff. So a note's
    # velocity comes from every note of the same pitch at the same sixteenth of the two-bar riff (its group), the median
    # of their readings. Printed: how much of the note-to-note spread the groups explain (0 noise .. 1 all pattern).
    BAR = 4 * 60 / 81.7; X = 0.0648; grp = lambda r: (int(r['pitch_midi']), int(round(((float(r['start_time_s']) - X) % (2 * BAR)) / (BAR / 16))) % 32)
    G = {}
    for i in diff: G.setdefault(grp(rs[i]), []).append(diff[i] - med)
    gm = {g: np.median(v) for g, v in G.items() if len(v) >= 2}
    tot = np.var([diff[i] - med for i in diff]); within = np.mean([(diff[i] - med - gm[grp(rs[i])]) ** 2 for i in diff if grp(rs[i]) in gm])
    print(f'  {name[p]}: groups explain {1 - within / tot:.2f} of the spread ({len(gm)} groups of 2+ readings, {sum(grp(r) in gm for r in rs)} of {len(rs)} notes in one)')
    vs = []
    for i, r in enumerate(rs):
        g = grp(r); v = vel_for(gm[g]) if g in gm else 88; r['velocity'] = str(v); vs.append(v)
    with open(f'{OUT}/whole-song-{p}.csv', 'w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(rs[0].keys())); w.writeheader(); w.writerows(rs)
    d = np.array([diff[i] - med for i in diff]); vs = np.array(vs)
    print(f'{name[p]}: {len(diff)} of {len(rs)} notes read; the part sits {med:+.1f} dB from the record (its Volume change, '
          f'against the other parts\' offsets); notes spread {np.percentile(d,10):+.1f}..{np.percentile(d,90):+.1f} dB (10-90%); '
          f'velocities {vs.min()}..{vs.max()}, median {int(np.median(vs))}, {int((vs<=16).sum())} ghost notes (16 or less), {int((vs>=104).sum())} accents (104 or more)')
