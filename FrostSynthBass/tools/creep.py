# Does a held note's pitch move while it is held? The note's strongest low harmonic is band-passed and its frequency read
# from the turning of its phase (Hilbert), every 50 ms. A pitch reader's own drift cannot show here: a steady test tone
# reads flat (run it on a render of the synth, which holds its pitch: the control).
#   creep.py <file> <notes.csv> <key> [--harm 2] [--min 0.9] [--tune cents]
import sys, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt, hilbert
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3]); opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
h, least, tune = int(opt('--harm', 2)), opt('--min', 0.9), opt('--tune', 0)
rows = [(float(r['start_s']), float(r['end_s'])) for r in csv.DictReader(open(notes)) if int(r['pitch_midi']) == key and float(r['end_s']) - float(r['start_s']) >= least]
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
f0 = 440 * 2 ** ((key - 69 + tune / 100) / 12); fc = h * f0
y = hilbert(sosfiltfilt(butter(3, [fc * 0.9, fc * 1.1], btype='band', fs=sr, output='sos'), x)); ph = np.unwrap(np.angle(y))
out = []
for s, e in rows:
    v = []
    for c in np.arange(0.1, 1.45, 0.1):
        if s + c + 0.05 > e: v.append(np.nan); continue
        i0, i1 = int((s + c - 0.05) * sr), int((s + c + 0.05) * sr); f = (ph[i1] - ph[i0]) / (2 * np.pi * 0.1) / h
        v.append(1200 * np.log2(f / (440 * 2 ** ((key - 69) / 12))))
    out.append(v)
out = np.array(out); print(f'{len(rows)} notes of key {key}; cents above the key (A 440), by time into the note:')
print('   s   ' + ' '.join(f'{c:5.1f}' for c in np.arange(0.1, 1.45, 0.1)))
print('median ' + ' '.join(f'{v:+5.0f}' for v in np.nanmedian(out, axis=0)))
print('spread ' + ' '.join(f'{v:5.0f}' for v in (np.nanpercentile(out, 75, axis=0) - np.nanpercentile(out, 25, axis=0))))
