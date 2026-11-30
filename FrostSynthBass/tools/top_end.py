# Is the record's bass really sounding above 1 kHz, or is that the drums leaking into the split-out bass? Two readings on
# the long notes of <key>: (1) the level in each band while a note sounds against the gaps between notes; (2) inside a
# note, the level ON the harmonics of the lower oscillator against the level halfway BETWEEN them (a pitched sound
# stands on its harmonics; leaked cymbals do not).
#   top_end.py <file.wav> <notes.csv> <key> [--tune cents]
import sys, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3]); tune = float(sys.argv[sys.argv.index('--tune') + 1]) if '--tune' in sys.argv else 0
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
rows = [(float(r['start_s']), float(r['end_s'])) for r in csv.DictReader(open(notes)) if int(r['pitch_midi']) == key and float(r['end_s']) - float(r['start_s']) >= 0.45]
f0 = 440 * 2 ** ((key - 12 - 69) / 12) * 2 ** (tune / 1200)
print(f'{p.split("/")[-1]}: {len(rows)} notes')
for lo, hi in ((250, 500), (500, 1000), (1000, 1600), (1600, 2500), (2500, 4000)):
    y = sosfiltfilt(butter(4, [lo, hi], btype='band', fs=sr, output='sos'), x)
    inn = np.mean([np.mean(y[int((s + 0.12) * sr):int((s + 0.45) * sr)] ** 2) for s, e in rows]); gap = np.mean([np.mean(y[int((e + 0.35) * sr):int((e + 1.2) * sr)] ** 2) for s, e in rows])
    on = off = 0
    for s, e in rows:
        seg = x[int((s + 0.14) * sr):int((s + 0.44) * sr)]; t = np.arange(len(seg)) / sr; w = np.hanning(len(seg))
        best = max(f0 * (1 + np.linspace(-0.015, 0.015, 31)), key=lambda f: sum(abs(np.sum(seg * w * np.exp(-2j * np.pi * k * f * t))) for k in (2, 3, 4, 6, 8)))
        ks = np.arange(int(np.ceil(lo / best)), int(hi / best) + 1)
        on += np.mean(np.abs(np.exp(-2j * np.pi * np.outer(ks * best, t)) @ (seg * w)) ** 2); off += np.mean(np.abs(np.exp(-2j * np.pi * np.outer((ks + 0.5) * best, t)) @ (seg * w)) ** 2)
    print(f'{lo:5d}-{hi:<5d} Hz: in a note {10 * np.log10(inn):6.1f} dB, between notes {10 * np.log10(gap):6.1f} dB (a note stands {10 * np.log10(inn / gap):+5.1f} dB over the gaps); on the harmonics {10 * np.log10(on / off):+5.1f} dB over between them')
