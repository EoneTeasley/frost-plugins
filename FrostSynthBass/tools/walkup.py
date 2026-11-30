# Does the bass SLIDE from one note to the next, or is each note struck afresh? The pitch (by the comb of harmonics that
# holds the most, read as the oscillator an octave under the key) and the level, every 30 ms through a stretch.
# A slide shows as pitches in between two notes over several lines; a fresh strike as a jump with a dip in level.
# The reading window is 120 ms, so a slide shorter than about 40 ms cannot be told from a jump.
#   walkup.py <file.wav> <from_s> <to_s> [--tune cents]      (the record's walk-up: 201.86 203.52 --tune 31)
#   control: tools/render a run of notes with --set glide=0.15 and the in-between pitches appear
import sys, numpy as np, soundfile as sf
p, a, b = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]); tune = float(sys.argv[sys.argv.index('--tune') + 1]) if '--tune' in sys.argv else 0
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int((a - 0.1) * r), stop=int((b + 0.1) * r)); x = x.mean(axis=1) if x.ndim > 1 else x
def amp(seg, f):
    t = np.arange(len(seg)) / sr; w = np.hanning(len(seg)); return abs(np.sum(seg * w * np.exp(-2j * np.pi * f * t))) / w.sum()
cand = 27.5 * 2 ** (np.arange(-4, 26, 0.1) / 12)
for c in np.arange(a, b, 0.03):
    i = int((c - a + 0.1) * sr); seg = x[i - int(0.06 * sr):i + int(0.06 * sr)]
    score = [sum(amp(seg, k * f) for k in range(2, 13)) - 0.5 * sum(amp(seg, (k + 0.5) * f) for k in range(2, 13)) for f in cand]
    f = cand[int(np.argmax(score))]; level = 20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9)
    print(f'{c:7.2f} s  {f:6.2f} Hz  key {69 + 12 * np.log2(f / 440) - tune / 100 + 12:6.2f}  {level:6.1f} dB')
