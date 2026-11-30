# A picture of a stretch of a sound file: pitch (log, 30 Hz - 8 kHz) against time, louder = lighter. For LOOKING at the
# record and at the synth side by side; nothing is played.
#   look.py <file.wav> <from_s> <to_s> <out.png> [--top hz] [--title text]
import sys, numpy as np, soundfile as sf, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy.signal import stft
p, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
top = float(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 8000
title = sys.argv[sys.argv.index('--title') + 1] if '--title' in sys.argv else p.split('/')[-1]
x, sr = sf.read(p, start=int(a * sf.info(p).samplerate), stop=int(b * sf.info(p).samplerate)); x = x.mean(axis=1) if x.ndim > 1 else x
n = 8192 if top <= 1000 else 4096
f, t, Z = stft(x, sr, nperseg=n, noverlap=n - n // 16, window='hann'); S = 20 * np.log10(np.abs(Z) + 1e-9)
keep = (f >= 30) & (f <= top); S = S[keep]; f = f[keep]
fig, ax = plt.subplots(figsize=(16, 7), dpi=110)
ax.pcolormesh(t + a, f, S, vmin=S.max() - 70, vmax=S.max(), cmap='gray', shading='auto')
ax.set_yscale('log'); ax.set_ylim(30, top); ax.set_xlabel('seconds'); ax.set_ylabel('Hz'); ax.set_title(title)
ax.set_yticks([41.2, 55, 82.4, 110, 165, 220, 330, 440, 880, 1760, 3520][: 7 if top <= 1000 else 11]); ax.get_yaxis().set_major_formatter(matplotlib.ticker.ScalarFormatter())
ax.grid(True, which='major', axis='x', alpha=0.3); fig.tight_layout(); fig.savefig(out); print(out)
