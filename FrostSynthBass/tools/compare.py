# Two files over the same stretch, band by band: third-octave levels from 31 Hz to 4 kHz, the second against the first,
# once both are brought to the same level over 80-500 Hz (where a bass lives). For reading the synth against the
# record's bass, and the record's drums + synth against the record.
#   compare.py <first.wav> <second.wav> <from_s> <to_s> [--control]     (--control: the second with 6 dB taken off above 300 Hz must show it)
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt, resample_poly
a, b = float(sys.argv[3]), float(sys.argv[4])
def clip(p):
    r = sf.info(p).samplerate; x, _ = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
    return resample_poly(x, 48000, r) if r != 48000 else x
one, two = clip(sys.argv[1]), clip(sys.argv[2])
if '--control' in sys.argv: lo = sosfilt(butter(4, 300, fs=48000, output='sos'), two); two = lo + 0.5 * (two - lo)
def spectrum(x):
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / 48000); return f, X
f, A = spectrum(one); _, B = spectrum(two)
band = lambda P, lo, hi: 10 * np.log10(P[(f >= lo) & (f < hi)].sum() + 1e-30)
off = band(A, 80, 500) - band(B, 80, 500); centres = [31.5 * 2 ** (i / 3) for i in range(22)]
print(f'{sys.argv[2].split("/")[-1]} against {sys.argv[1].split("/")[-1]}, {a}-{b} s (the second brought {off:+.1f} dB to match 80-500 Hz)')
print('   Hz   first  second  second-first')
worst = 0
for c in centres:
    x, y = band(A, c / 2 ** (1 / 6), c * 2 ** (1 / 6)), band(B, c / 2 ** (1 / 6), c * 2 ** (1 / 6)) + off; top = band(A, 80, 500)
    mark = '' if x < top - 35 else ('  <<' if abs(y - x) > 4 else ''); print(f'{c:6.0f} {x - top:6.1f} {y - top:6.1f}  {y - x:+6.1f}{mark}')
    if x >= top - 35: worst = max(worst, abs(y - x))
print(f'the furthest band among those within 35 dB of the bass range: {worst:.1f} dB')
