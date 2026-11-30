# Integrated loudness (ITU-R BS.1770-4: K-weighting, 400 ms blocks with 75% overlap, -70 LUFS and -10 LU gates), written
# out here because pyloudnorm is not installed. Control: a 997 Hz sine at -20 dBFS peak in one channel reads -23.0 LUFS
# in the standard; `loud.py --control` prints what this reads for it. Nothing here plays anything.
import sys, numpy as np
from scipy.signal import bilinear, lfilter

def _k_filters(sr):
    # the two stages of the standard, from their analogue prototypes (the 48 kHz coefficients printed in BS.1770 come out)
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196   # the head's shelf
    K = np.tan(np.pi * f0 / sr); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    f0, Q = 38.13547087602444, 0.5003270373238773                          # the high-pass
    K = np.tan(np.pi * f0 / sr)
    b2 = [1, -2, 1]; a2 = [1, 2 * (K * K - 1) / (1 + K / Q + K * K), (1 - K / Q + K * K) / (1 + K / Q + K * K)]
    return (b1, a1), (b2, a2)

def lufs(x, sr):
    """x: (n,) or (n, channels), float. Returns integrated loudness in LUFS (-inf for silence)."""
    x = np.asarray(x, dtype=np.float64)
    if x.ndim == 1: x = x[:, None]
    (b1, a1), (b2, a2) = _k_filters(sr)
    y = lfilter(b2, a2, lfilter(b1, a1, x, axis=0), axis=0)
    n, hop = int(0.4 * sr), int(0.1 * sr)
    if len(y) < n: return float('-inf')
    sq = np.cumsum(np.vstack([np.zeros((1, y.shape[1])), y ** 2]), axis=0)
    starts = np.arange(0, len(y) - n + 1, hop)
    z = (sq[starts + n] - sq[starts]) / n            # mean square per block, per channel
    l = -0.691 + 10 * np.log10(np.maximum(z.sum(axis=1), 1e-20))
    keep = l > -70
    if not keep.any(): return float('-inf')
    rel = -0.691 + 10 * np.log10(z[keep].sum(axis=1).mean()) - 10
    keep &= l > rel
    return float(-0.691 + 10 * np.log10(z[keep].sum(axis=1).mean()))

if __name__ == '__main__':
    if sys.argv[1:] == ['--control']:
        sr = 48000; t = np.arange(sr * 10) / sr; s = 0.1 * np.sin(2 * np.pi * 997 * t)
        print(f'997 Hz at -20 dBFS, one channel of two: {lufs(np.stack([s, 0 * s], 1), sr):.2f} LUFS (the standard: -23.0)')
        (b1, a1), (b2, a2) = _k_filters(48000); print('48 kHz stage 1', np.round(b1, 8), np.round(a1, 8)); print('48 kHz stage 2', np.round(a2, 8))
    else:
        import soundfile as sf
        for p in sys.argv[1:]:
            x, sr = sf.read(p, always_2d=True); print(f'{lufs(x, sr):7.2f} LUFS  peak {20 * np.log10(np.max(np.abs(x))):6.2f} dBFS  {p}')
