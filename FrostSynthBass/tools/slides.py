# What the record's bass does between notes, read from a saved pitch track (tools/track.py --npz): every slide (the
# pitch moving one way through 3 semitones or more without a gap), with how far, how long, and its shape: a straight
# line in semitones (a constant-rate slide) fits with error A, an eased curve toward the end key (a lag) with error B.
# Also the long held notes: which keys, how many cents off, how the pitch drifts inside a note.
#   slides.py <pitch.npz> [--least-held s]
import sys, numpy as np
d = np.load(sys.argv[1]); t, key = d['t'], d['key']; least = float(sys.argv[sys.argv.index('--least-held') + 1]) if '--least-held' in sys.argv else 0.9
dt = t[1] - t[0]; n = len(t); names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']; nm = lambda k: f'{names[int(round(k)) % 12]}{int(round(k)) // 12 - 1}'
# ---- held notes
held = []; i = 0
while i < n:
    if np.isnan(key[i]): i += 1; continue
    j = i
    while j + 1 < n and not np.isnan(key[j + 1]) and abs(key[j + 1] - np.median(key[i:j + 1])) < 0.35: j += 1
    if t[j] - t[i] >= least: held.append((t[i], t[j], float(np.median(key[i:j + 1])), float(np.nanmedian(key[i:i + int(0.15 / dt)])), float(np.nanmedian(key[j - int(0.15 / dt):j + 1]))))
    i = j + 1
print(f'{len(held)} notes held {least} s or more:')
by = {}
for s, e, k, k0, k1 in held: by.setdefault(int(round(k)), []).append((s, e, k, k0, k1))
for kk in sorted(by):
    v = by[kk]; print(f'  key {kk} {nm(kk)}: {len(v)} notes, median {np.median([x[2] for x in v]):.2f} ({(np.median([x[2] for x in v]) - kk) * 100:+.0f} cents), first 150 ms {np.median([x[3] for x in v]) - kk:+.2f}, last 150 ms {np.median([x[4] for x in v]) - kk:+.2f}, lengths {np.median([x[1] - x[0] for x in v]):.2f} s median')
# ---- slides
print('slides (3 semitones or more, one way):')
print('   start     end   from     to   semis   secs  st/s   straight-err  eased-err  (semitones rms)')
i = 0; rates = []
while i < n - 3:
    if np.isnan(key[i]) or np.isnan(key[i + 1]): i += 1; continue
    sgn = np.sign(key[i + 1] - key[i]); j = i
    while j + 1 < n and not np.isnan(key[j + 1]) and abs(key[j + 1] - key[j]) < 1.2 and (np.sign(key[j + 1] - key[j]) == sgn or abs(key[j + 1] - key[j]) < 0.02): j += 1
    span = key[j] - key[i]
    if abs(span) >= 3 and t[j] - t[i] >= 0.05:
        # trim the flat ends: from where it has moved 5% to where it has moved 95%
        seg = key[i:j + 1]; tt = t[i:j + 1]; u = (seg - seg[0]) / span; a = int(np.argmax(u > 0.05)); b = int(np.argmax(u > 0.95)); b = max(b, a + 3)
        ts, ks = tt[a:b + 1] - tt[a], seg[a:b + 1]
        A = np.polyfit(ts, ks, 1); e1 = np.sqrt(np.mean((np.polyval(A, ts) - ks) ** 2))
        best = 9
        for tau in np.geomspace(0.02, 2.0, 60):   # an eased slide: key = end + (start - end) exp(-t / tau), the end free
            x = np.exp(-ts / tau); B = np.polyfit(x, ks, 1); best = min(best, np.sqrt(np.mean((np.polyval(B, x) - ks) ** 2)))
        rate = abs(ks[-1] - ks[0]) / max(1e-6, ts[-1]); rates.append((abs(span), rate, e1, best))
        print(f'{t[i]:8.2f} {t[j]:7.2f}  {nm(key[i]):>4} {nm(key[j]):>5}  {span:+6.1f}  {t[j] - t[i]:5.2f}  {rate:5.1f}   {e1:8.2f}   {best:8.2f}')
    i = max(j, i + 1)
r = np.array(rates)
if len(r): print(f'{len(r)} slides: rate median {np.median(r[:, 1]):.1f} st/s (quartiles {np.percentile(r[:, 1], 25):.1f}, {np.percentile(r[:, 1], 75):.1f}); straight-line error median {np.median(r[:, 2]):.2f}, eased {np.median(r[:, 3]):.2f}; rate against distance correlation {np.corrcoef(r[:, 0], r[:, 1])[0, 1]:+.2f}')
