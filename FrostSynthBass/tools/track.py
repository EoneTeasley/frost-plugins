# The note a bass is on, over time: pYIN on a file (the bass split out of the record, or a render of the synth), drawn
# as a line and printed as held stretches and slides. Nothing is played.
#   track.py <file.wav> <from_s> <to_s> [--png out.png] [--lo hz] [--hi hz] [--npz out.npz] [--quiet]
# --npz keeps the readings (t, key with fractions, rms) for other tools (tools/slides.py, tools/pitch_vs_record.py)
import sys, numpy as np, soundfile as sf, librosa
p, a, b = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
lo, hi = opt('--lo', 30), opt('--hi', 400)
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
x = librosa.resample(x, orig_sr=sr, target_sr=11025); sr = 11025
hop = 64; f0, voiced, prob = librosa.pyin(x, fmin=lo, fmax=hi, sr=sr, frame_length=2048, hop_length=hop, fill_na=np.nan)
t = a + np.arange(len(f0)) * hop / sr; rms = librosa.feature.rms(y=x, frame_length=2048, hop_length=hop)[0][: len(f0)]
key = 69 + 12 * np.log2(f0 / 440)
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']; nm = lambda k: f'{names[int(round(k)) % 12]}{int(round(k)) // 12 - 1}'
# stretches: steady (within 0.35 semitone of its own median for 60 ms or more) or moving
i = 0; n = len(key); out = []
while i < n:
    if np.isnan(key[i]): i += 1; continue
    j = i
    while j + 1 < n and not np.isnan(key[j + 1]) and abs(key[j + 1] - np.median(key[i:j + 1])) < 0.35: j += 1
    if t[j] - t[i] >= 0.06: out.append((t[i], t[j], float(np.median(key[i:j + 1])), float(20 * np.log10(np.mean(rms[i:j + 1]) + 1e-9))))
    i = j + 1
if '--npz' in sys.argv: np.savez(sys.argv[sys.argv.index('--npz') + 1], t=t, key=key, rms=rms)
for s, e, k, l in ([] if '--quiet' in sys.argv else out): print(f'{s:8.3f} - {e:8.3f} s  {e - s:5.2f} s  {nm(k):>3} {k:6.2f}  {440 * 2 ** ((k - 69) / 12):7.1f} Hz  {l:6.1f} dB')
if '--png' in sys.argv:
    import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
    fig, ax = plt.subplots(figsize=(16, 6), dpi=110); ax.plot(t, key, '.', ms=3, color='k')
    ax.set_yticks(range(20, 64, 2)); ax.set_yticklabels([nm(k) for k in range(20, 64, 2)]); ax.set_ylim(np.nanmin(key) - 2, np.nanmax(key) + 2)
    ax.grid(True, alpha=0.4); ax.set_xlabel('seconds'); ax.set_title(p.split('/')[-1] + ': the note it is on'); fig.tight_layout(); fig.savefig(sys.argv[sys.argv.index('--png') + 1])
