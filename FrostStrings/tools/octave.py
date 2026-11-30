# IS THERE AN OCTAVE ON TOP, AND HOW LOUD? A note with the same note an octave up has its EVEN harmonics lifted (the
# octave's own harmonics land on them), its odd ones untouched. For each note read here: the levels of its harmonics 1-8,
# each against a sawtooth's own fall (1/n), and "even over odd" = the mean of 2,4,6,8 minus the mean of 1,3,5,7, dB.
# A plain sawtooth reads near 0; an octave at the same level reads about +7, 3 dB under it about +5 (powers add).
#   octave.py <file> <its from_s> <start_s,end_s,key> ...
# The tone bands shape both a render and the record alike, so read a render beside the record, never the number alone.
import sys, numpy as np, soundfile as sf
path, shift = sys.argv[1], float(sys.argv[2]); sr = sf.info(path).samplerate
for spec in sys.argv[3:]:
    a, b, key = spec.split(","); a, b, key = float(a), float(b), int(key)
    y, _ = sf.read(path, start=int((a - shift + 0.04) * sr), stop=int((b - shift - 0.01) * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
    N = len(y); m = np.abs(np.fft.rfft(y * np.hanning(N), 8 * N)) ** 2; f = np.fft.rfftfreq(8 * N, 1 / sr); f0 = 440 * 2 ** ((key - 69) / 12)
    lev = []
    for n in range(1, 9):
        sel = (f > n * f0 * 2 ** (-40 / 1200)) & (f < n * f0 * 2 ** (40 / 1200)); lev.append(10 * np.log10(m[sel].max() + 1e-20) + 20 * np.log10(n))
    lev = np.array(lev); eo = lev[1::2].mean() - lev[0::2].mean()
    print(f"  {a:8.3f} key {key}: even over odd {eo:+5.1f} dB   (harmonics 1-8 against a sawtooth: {' '.join(f'{v - lev[0]:+.0f}' for v in lev)})")
