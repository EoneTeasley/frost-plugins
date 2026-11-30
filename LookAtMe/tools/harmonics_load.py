import wave, numpy as np
def load(p):
    try:
        w = wave.open(p); n = w.getnframes(); a = np.frombuffer(w.readframes(n), np.int16).reshape(-1, w.getnchannels()) / 32768.0
        return a.mean(1), w.getframerate()
    except wave.Error:
        import librosa; y, sr = librosa.load(p, sr=None, mono=True); return y, sr
