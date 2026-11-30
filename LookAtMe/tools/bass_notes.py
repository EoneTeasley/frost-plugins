import sys, wave, numpy as np
def load(p):
    try:
        w = wave.open(p); n = w.getnframes(); a = np.frombuffer(w.readframes(n), np.int16).reshape(-1, w.getnchannels()) / 32768.0
        return a.mean(1), w.getframerate()
    except wave.Error:
        import librosa; y, sr = librosa.load(p, sr=None, mono=True); return y, sr
x, sr = load(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3])
hop = int(0.025 * sr); win = int(0.12 * sr); nfft = 1 << 16
names = "C C# D D# E F F# G G# A A# B".split()
def nn(hz): m = 69 + 12 * np.log2(hz / 440); r = int(round(m)); return f"{names[r%12]}{r//12-1}{(m-r)*100:+4.0f}c", m
for i in range(int(t0 * sr), int(t1 * sr), hop):
    seg = x[i:i + win]; rms = np.sqrt(np.mean(seg ** 2))
    if rms < 0.01: print(f"{i/sr:7.3f}  ."); continue
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), nfft)); f = np.fft.rfftfreq(nfft, 1 / sr)
    m = (f > 22) & (f < 200); k = np.argmax(S * m); hz = f[k]
    print(f"{i/sr:7.3f} {20*np.log10(rms):6.1f} dB {hz:6.1f} Hz {nn(hz)[0]}")
