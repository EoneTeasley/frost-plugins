# Level of each harmonic k*f0 (k=1..N) in a stretch, against the median level of the bins between harmonics (the floor).
import sys, wave, numpy as np
def load(p):
    try:
        w = wave.open(p); n = w.getnframes(); a = np.frombuffer(w.readframes(n), np.int16).reshape(-1, w.getnchannels()) / 32768.0
        return a.mean(1), w.getframerate()
    except wave.Error:
        import librosa; y, sr = librosa.load(p, sr=None, mono=True); return y, sr
p, t0, t1, f0 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]); N = int(sys.argv[5]) if len(sys.argv) > 5 else 16
x, sr = load(p); seg = x[int(t0 * sr):int(t1 * sr)]
nfft = 1 << 20; S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), nfft)); f = np.fft.rfftfreq(nfft, 1 / sr)
def peak(hz, w=1.0): m = (f > hz - w) & (f < hz + w); return S[m].max()
# refine f0 on the fundamental
m = (f > f0 - 2) & (f < f0 + 2); f0 = f[m][np.argmax(S[m])]
h1 = peak(f0)
out = []
for k in range(1, N + 1):
    hk = peak(k * f0); floor = np.median(S[(f > (k - 0.5) * f0 + 3) & (f < (k + 0.5) * f0 - 3)])
    out.append((k, 20 * np.log10(hk / h1), 20 * np.log10(hk / floor)))
print(f"f0 {f0:.2f} Hz  " + "  ".join(f"h{k}:{a:+.0f}({s:.0f})" for k, a, s in out))
