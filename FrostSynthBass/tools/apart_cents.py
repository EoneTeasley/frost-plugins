# How far apart the two oscillators are tuned, in cents off a true octave. The lower one is read from its odd harmonics
# (only it sounds them); the upper from the even ones (it is the stronger there, so the tone's own frequency is the
# upper's). Each frequency is the phase's advance between the note's two halves.
#   apart_cents.py <file.wav> <notes.csv> <key> [--tune cents]      control: run it on a render with a known --set apart
import sys, csv, numpy as np, soundfile as sf
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3]); tune = float(sys.argv[sys.argv.index('--tune') + 1]) if '--tune' in sys.argv else 0
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
f0 = 440 * 2 ** ((key - 12 - 69) / 12) * 2 ** (tune / 1200)
rows = [(float(r['start_s']), float(r['end_s'])) for r in csv.DictReader(open(notes)) if int(r['pitch_midi']) == key and float(r['end_s']) - float(r['start_s']) >= 0.45]
def freq(s, f):   # the true frequency of the tone near f, from its phase at two windows 0.14 s apart
    ph = []
    for a in (0.12, 0.26):
        i = int((s + a) * sr); seg = x[i:i + int(0.2 * sr)]; t = (i + np.arange(len(seg))) / sr
        ph.append(np.angle(np.sum(seg * np.hanning(len(seg)) * np.exp(-2j * np.pi * f * t))))
    d = (ph[1] - ph[0] + np.pi) % (2 * np.pi) - np.pi; return f + d / (2 * np.pi * 0.14)
res = []
for s, e in rows:
    under = np.median([freq(s, k * f0) / k for k in (3, 5, 7)]); own = np.median([freq(s, k * f0) / k for k in (2, 4, 8)]) * 2
    res.append(1200 * np.log2(own / (2 * under)))
res = np.array(res); print(' '.join(f'{v:+5.1f}' for v in res))
print(f'{len(res)} notes: the upper oscillator against a true octave over the lower: median {np.median(res):+.1f} cents, middle half {np.percentile(res, 25):+.1f} to {np.percentile(res, 75):+.1f}')
