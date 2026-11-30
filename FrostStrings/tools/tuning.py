# WHERE THE RECORD SITS AGAINST CONCERT PITCH: every strong steady peak between 250 Hz and 2 kHz in a stretch of a stem,
# how many cents it is from the nearest key, weighted by its strength. Prints the middle of them.
#   tuning.py <file> <from_s> <to_s>
# Control: the same reading on a file played 30 cents sharp must say about +30 (tools/render --set tune=30).
import sys, numpy as np, soundfile as sf
path, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]); sr = sf.info(path).samplerate
y, _ = sf.read(path, start=int(t0 * sr), stop=int(t1 * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
N = 16384; hop = 4096; win = np.hanning(N); cents = []; weight = []
for i in range(0, len(y) - N, hop):
    m = np.abs(np.fft.rfft(win * y[i:i + N])); top = m.max()
    for k in np.nonzero((m[1:-1] > m[:-2]) & (m[1:-1] > m[2:]) & (m[1:-1] > 0.1 * top))[0] + 1:
        a, b, c = np.log(m[k - 1] + 1e-12), np.log(m[k] + 1e-12), np.log(m[k + 1] + 1e-12)
        f = (k + 0.5 * (a - c) / (a - 2 * b + c)) * sr / N
        if 250 < f < 2000:
            key = 69 + 12 * np.log2(f / 440); cents.append(100 * (key - round(key))); weight.append(m[k])
cents, weight = np.array(cents), np.array(weight)
# the middle of a ring of cents (-50 and +50 are the same place): the weighted mean angle
ang = np.angle(np.sum(weight * np.exp(2j * np.pi * cents / 100))) * 100 / (2 * np.pi)
spread = np.sqrt(np.average((((cents - ang + 50) % 100) - 50) ** 2, weights=weight))
print(f"{len(cents)} peaks: {ang:+.1f} cents from concert pitch (they scatter {spread:.0f} cents either side)")
