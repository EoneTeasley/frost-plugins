# A whole passage, NOTE BY NOTE: the synth plays a note list (tools/render, nothing aloud) and every note of 0.2 s or
# more is compared with the record's bass over that note's own span, by third-octave bands from 40 Hz to 1.3 kHz, in
# three parts of the note (its first 120 ms, its middle, its last 120 ms), with ONE level for the whole passage (so a
# note that is too loud against its neighbours counts). The score is the average distance in dB, each note weighing
# as much as it lasts. A whole-clip average spectrum hides a wrong note behind a loud one; this does not.
#   passage_bands.py <record-bass.wav> <notes.csv> [--sound id] [--row "a=b,..."] [--tune 30] [--late s] [--table]
# Controls to run beside it: --sound holyghost (the wrong sound on the same notes) and --late 0.33 (the right sound
# half a beat late); both must read clearly worse.
import sys, os, csv, subprocess, tempfile, numpy as np, soundfile as sf
from scipy.signal import resample_poly
HERE = os.path.dirname(os.path.abspath(__file__)); rec, notes = sys.argv[1], sys.argv[2]
opt = lambda k, d: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
tune, late = float(opt('--tune', 30)), float(opt('--late', 0))
rows = [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi']), int(r['velocity'])) for r in csv.DictReader(open(notes))]
T = tempfile.mkdtemp(); csvp = f'{T}/n.csv'; wav = opt('--keep', f'{T}/s.wav')
open(csvp, 'w').write('start_s,end_s,pitch_midi,velocity\n' + ''.join(f'{s + late:.4f},{e + late:.4f},{k},{v}\n' for s, e, k, v in rows))
cmd = [os.environ.get('FIT_RENDER', f'{HERE}/render'), csvp, wav, '--tail', '0.6', '--set', f'tune={tune}']
for flag in ('--sound', '--row'):
    if flag in sys.argv: cmd += [flag, opt(flag, '')]
subprocess.run(cmd, check=True, capture_output=True)
S, sr = sf.read(wav); S = S[:, 0]
R, rr = sf.read(rec); R = R.mean(axis=1) if R.ndim > 1 else R; R = resample_poly(R, sr, rr) if rr != sr else R
n = min(len(R), len(S)); R, S = R[:n], S[:n]
centres = [40 * 2 ** (i / 3) for i in range(16)]   # 40 Hz ... 1.28 kHz

def bands(x, a, b):
    seg = x[int(a * sr):int(b * sr)]
    if len(seg) < 256: return None
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16)) ** 2 / len(seg); f = np.fft.rfftfreq(1 << 16, 1 / sr)
    return np.array([10 * np.log10(X[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-30) for c in centres])

cells = []   # (weight, record bands, synth bands, label)
for s, e, k, _ in rows:
    if e - s < 0.2: continue
    parts = [(s, s + 0.12, 'start'), (s + 0.12, e - 0.12, 'middle'), (e - 0.12, e, 'end')] if e - s >= 0.4 else [(s, e, 'whole')]
    for a, b, name in parts:
        rb, sb = bands(R, a, b), bands(S, a, b)
        if rb is not None and sb is not None: cells.append((b - a, rb, sb, f'{s:6.2f} key {k} {name}'))
# one level for the passage: the synth brought to the record over every cell's loud bands
num = den = 0
for w, rb, sb, _ in cells:
    m = rb > rb.max() - 30; num += w * np.sum((rb - sb)[m]); den += w * m.sum()
off = num / den; total = wsum = 0; out = []
for w, rb, sb, label in cells:
    m = rb > rb.max() - 30; d = np.sqrt(np.mean((sb + off - rb)[m] ** 2)); total += w * d; wsum += w; out.append((label, d, (sb + off - rb), m))
print(f'{len(cells)} parts of {len(set(c[3][:13] for c in cells))} notes; the synth brought {off:+.1f} dB to the record; distance {total / wsum:.2f} dB')
if '--table' in sys.argv:
    print('                         ' + ' '.join(f'{c:5.0f}' for c in centres))
    for label, d, diff, m in out: print(f'{label:<22} {d:4.1f} ' + ' '.join(f'{v:+5.0f}' if ok else '    .' for v, ok in zip(diff, m)))
