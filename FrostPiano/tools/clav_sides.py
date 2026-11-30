# What sits where, left to right, in a stretch of a stereo file (the record, or its split-out keys): for four bands,
# how the energy is shared out by the PHASE between left and right, and left's level over right's. On "Maybe Your Baby"
# the Clavinet's cells run 60 to 170 degrees behind on the left (more the higher the pitch) and lean right below 1 kHz;
# the synth bass's overtones sit at 0 (the middle, in step); a bending guitar sits ahead on the left. This is the mark
# tools/clav_match.py reads the record's Clavinet by.
#   RUN="uv run --python 3.11 --with numpy<2 --with scipy --with soundfile python"
#   $RUN tools/clav_sides.py <stereo file> <from_s> <to_s>            the four bands
#   $RUN tools/clav_sides.py <stereo file> <from_s> <to_s> --peaks 30   the strongest partials: Hz, note, cents, L, R, phase
#   $RUN tools/clav_sides.py <stereo file> <from_s> <to_s> --when     a line of letters, 50 ms each: C the Clavinet's mark
#        carries 70% or more of 200 Hz - 2 kHz, c half or more, L something ahead on the left, m the middle, . quiet
import sys, numpy as np, soundfile as sf
from scipy.signal import stft
p, a, b = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int(a * r), stop=int(b * r))
if '--peaks' in sys.argv:
    N = int(sys.argv[sys.argv.index('--peaks') + 1]); n = len(x); w = np.hanning(n); nf = 1 << int(np.ceil(np.log2(n)) + 2)
    FL = np.fft.rfft(x[:, 0] * w, nf) * 2 / w.sum(); FR = np.fft.rfft(x[:, 1] * w, nf) * 2 / w.sum(); f = np.fft.rfftfreq(nf, 1 / sr)
    mag = np.sqrt(np.abs(FL) ** 2 + np.abs(FR) ** 2); k = np.where((mag[1:-1] > mag[:-2]) & (mag[1:-1] >= mag[2:]) & (f[1:-1] < 3500) & (f[1:-1] > 30))[0] + 1
    k = np.sort(k[np.argsort(-mag[k])][:N]); names = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B']
    for i in k:
        key = 69 + 12 * np.log2(f[i] / 440); kn = int(round(key))
        print(f'{f[i]:8.1f} Hz {names[kn % 12]}{kn // 12 - 1:<2d} {100 * (key - kn):+4.0f}c   L {20 * np.log10(abs(FL[i]) + 1e-9):6.1f}  R {20 * np.log10(abs(FR[i]) + 1e-9):6.1f}  left behind right by {-np.degrees(np.angle(FL[i] * np.conj(FR[i]))):+5.0f} deg')
    sys.exit(0)
n = int(round(0.04644 * sr)); h = int(round(0.01 * sr))
f, _, L = stft(x[:, 0], fs=sr, nperseg=n, noverlap=n - h, boundary=None, padded=False); _, _, R = stft(x[:, 1], fs=sr, nperseg=n, noverlap=n - h, boundary=None, padded=False)
ph = np.degrees(np.angle(L * np.conj(R))); e = np.abs(L) ** 2 + np.abs(R) ** 2
if '--when' in sys.argv:
    k = (f >= 200) & (f < 2000); tot = e[k].sum(axis=0) + 1e-20; ref = np.percentile(tot, 95); line = ''
    for i in range(0, e.shape[1] - 4, 5):
        t = e[k, i:i + 5].sum() + 1e-20; c = (e[k, i:i + 5] * (ph[k, i:i + 5] < -45)).sum() / t; lf = (e[k, i:i + 5] * (ph[k, i:i + 5] > 45)).sum() / t
        line += '.' if 10 * np.log10(t / 5 / ref) < -25 else 'C' if c >= 0.7 else 'c' if c >= 0.5 else 'L' if lf >= 0.5 else 'm'
    for i in range(0, len(line), 80): print(f'{a + i * 0.05:6.1f} s  ' + ' '.join(line[i + j:i + j + 20] for j in range(0, 80, 20)))
    print(f'the Clavinet\'s mark carries half or more of the sound in {100 * sum(ch in "Cc" for ch in line) / max(1, sum(ch != "." for ch in line)):.0f}% of the moments that are not quiet')
    sys.exit(0)
print(f'{p.split("/")[-1]} {a:g}-{b:g} s: share of the energy by how far the LEFT side is BEHIND the right, and left over right')
for lo, hi in [(200, 500), (500, 1000), (1000, 2000), (2000, 3000)]:
    k = (f >= lo) & (f < hi); hh, edges = np.histogram(-ph[k], bins=6, range=(-180, 180), weights=e[k]); hh /= hh.sum()
    lr = 10 * np.log10(np.sum(np.abs(L[k]) ** 2) / np.sum(np.abs(R[k]) ** 2))
    print(f'  {lo:4d}-{hi:<4d} Hz  ' + '  '.join(f'{edges[i]:+4.0f}..{edges[i + 1]:+4.0f}: {100 * hh[i]:3.0f}%' for i in range(6)) + f'   left over right {lr:+.1f} dB')
