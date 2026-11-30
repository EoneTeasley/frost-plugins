#!/usr/bin/env python3
"""Find dry clips inside a long wet recording, at playback rates from 0.80x to 1.25x.
usage: tools/py.sh tools/find_in_video.py <long.wav> <out.json> <clip.wav> ...
Match on the 10 ms log-envelope, then refine the time on the waveform at the best rate. Prints rate, place, score."""
import sys, json, numpy as np, soundfile as sf, librosa, scipy.signal as ss
SR = 8000
def env(x):
    h = 80; k = len(x) // h
    e = np.log(np.mean(x[:k*h].reshape(k, h)**2, axis=1) + 1e-7); return e
def z(v): return (v - v.mean()) / (v.std() + 1e-9)
def main():
    big, sr = sf.read(sys.argv[1], always_2d=True); big = librosa.resample(big.mean(1), orig_sr=sr, target_sr=SR)
    E = env(big); res = []
    for p in sys.argv[3:]:
        c, csr = sf.read(p, always_2d=True); c = c.mean(1)
        best = None
        for rate in np.arange(0.80, 1.251, 0.01):
            # a clip played at `rate` x its own rate: same samples, csr*rate per second
            y = librosa.resample(c, orig_sr=csr * rate, target_sr=SR)
            e = z(env(y)); n = len(e)
            if n < 30 or n >= len(E): continue
            # normalised cross-correlation
            num = ss.correlate(E, e, mode="valid", method="fft")
            cs = np.cumsum(np.r_[0, E]); cs2 = np.cumsum(np.r_[0, E**2])
            mu = (cs[n:] - cs[:-n]) / n; sd = np.sqrt(np.maximum((cs2[n:] - cs2[:-n]) / n - mu**2, 1e-9))
            r = num / (n * sd); i = int(np.argmax(r))
            if best is None or r[i] > best[0]: best = (float(r[i]), float(rate), i * 0.01, n * 0.01)
        res.append({"clip": p.split("/")[-1], "score": round(best[0], 3), "rate": round(best[1], 2), "at_s": round(best[2], 2), "len_s": round(best[3], 2)})
        print(res[-1], flush=True)
    json.dump(res, open(sys.argv[2], "w"), indent=1)
if __name__ == "__main__": main()
