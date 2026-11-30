import sys, wave, numpy as np
def load(p):
    w = wave.open(p); n = w.getnframes(); a = np.frombuffer(w.readframes(n), np.int16).reshape(-1, 2) / 32768.0
    return a.mean(1), w.getframerate()
d = sys.argv[1]
for name in ["bass", "drums", "other", "vocals"]:
    x, sr = load(f"{d}/{name}.wav")
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / sr)
    tot = np.sum(np.abs(X) ** 2)
    def band(a, b): return np.sum(np.abs(X[(f >= a) & (f < b)]) ** 2) / tot
    rms = np.sqrt(np.mean(x ** 2))
    print(f"{name:7s} rms {20*np.log10(rms+1e-12):6.1f} dB  share <60Hz {band(20,60):.2f}  60-120 {band(60,120):.2f}  120-500 {band(120,500):.2f}  >500 {band(500,20000):.2f}")
