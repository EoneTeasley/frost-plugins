# How far the record's intro sits from concert pitch: for every note of bars 1-3, the cents shift (-50..+50) whose
# harmonics 2-16 of the low oscillator catch the most energy in a zero-padded FFT of the note's middle 200 ms.
# The reader leans: the PANIC!!! row rendered at Tune 0 reads -8 (its two oscillators stand 4.8 cents apart), so compare
# the record against that render, never against 0. Control: the same render with Tune -20 must read 20 lower (it reads -28).
import sys, numpy as np, panic_lib as P
def tuning(path, notes):
    x, sr = P.read_mono(path); out = []
    for s, e, k in notes:
        a = int((s + 0.02) * sr); seg = x[a:a + int(0.2 * sr)] * np.hanning(int(0.2 * sr))
        N = 1 << 20; S = np.abs(np.fft.rfft(seg, N)); f = np.fft.rfftfreq(N, 1 / sr)
        best = max(range(-50, 51), key=lambda c: sum(np.interp(h * P.hz(k - 12, c), f, S) for h in range(2, 17)))
        out.append(best)
    return np.array(out)
if __name__ == '__main__':
    notes = P.riff(float(sys.argv[2]) if len(sys.argv) > 2 else P.T0, 3)
    t = tuning(sys.argv[1], notes); print(f'{sys.argv[1].split("/")[-1]}: median {np.median(t):+.0f} cents, spread {np.percentile(t,25):+.0f}..{np.percentile(t,75):+.0f}, per note {t.tolist()}')
