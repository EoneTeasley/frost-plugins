# Are the two oscillators locked together or free? Where both sound the same harmonic (the even ones of the lower
# oscillator) two free oscillators add up differently every note, and drift within a note; two locked ones never do.
# Prints, for each long note of <key>, the even harmonics against their odd neighbours early and late in the note, the
# spread across notes, and the pitch each note is really at.
#   apart.py <file.wav> <notes.csv> <key> [--tune cents]
import sys, csv, numpy as np, soundfile as sf
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3]); tune = float(sys.argv[sys.argv.index('--tune') + 1]) if '--tune' in sys.argv else 0
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
f0 = 440 * 2 ** ((key - 12 - 69) / 12) * 2 ** (tune / 1200)
rows = [(float(r['start_s']), float(r['end_s'])) for r in csv.DictReader(open(notes)) if int(r['pitch_midi']) == key and float(r['end_s']) - float(r['start_s']) >= 0.45]
def lv(seg, f):
    t = np.arange(len(seg)) / sr; w = np.hanning(len(seg)); return 20 * np.log10(2 * abs(np.sum(seg * w * np.exp(-2j * np.pi * f * t))) / w.sum() + 1e-12)
out = []
for s, e in rows:
    seg = x[int((s + 0.15) * sr):int((s + 0.47) * sr)]; best = (-1e9, f0)
    for f in f0 * (1 + np.linspace(-0.02, 0.02, 81)):
        v = sum(10 ** (lv(seg, k * f) / 20) for k in (3, 5, 7, 9))
        if v > best[0]: best = (v, f)
    f = best[1]; halves = []
    for a, b in ((0.14, 0.30), (0.30, 0.46)):
        seg = x[int((s + a) * sr):int((s + b) * sr)]
        halves.append([lv(seg, k * f) - 0.5 * (lv(seg, (k - 1) * f) + lv(seg, (k + 1) * f)) for k in (4, 6, 8, 10)])
    out.append((s, f, halves))
    print(f'{s:8.2f} s  {f:6.3f} Hz ({1200 * np.log2(f / f0):+5.1f} c)  even over odd, early: ' + ' '.join(f'{v:5.1f}' for v in halves[0]) + '   late: ' + ' '.join(f'{v:5.1f}' for v in halves[1]))
E = np.array([h[0] for _, _, h in out]); L = np.array([h[1] for _, _, h in out])
print('k = 4, 6, 8, 10:  mean ' + ' '.join(f'{v:5.1f}' for v in E.mean(0)) + '   spread across notes (sd) ' + ' '.join(f'{v:4.1f}' for v in E.std(0)) + '   change within a note (mean |late - early|) ' + ' '.join(f'{v:4.1f}' for v in np.abs(L - E).mean(0)))
print('pitch: mean %+.1f cents of the key at this tuning, sd %.1f cents' % (np.mean([1200 * np.log2(f / f0) for _, f, _ in out]), np.std([1200 * np.log2(f / f0) for _, f, _ in out])))
