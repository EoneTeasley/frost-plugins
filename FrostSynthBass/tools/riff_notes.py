# The notes of a PLAYED bass line (a bass guitar, notes of any length run together), read from a split-out bass: the
# pitch every 10 ms by the comb of harmonics that holds the most, then stretches where it stays on one key.
# tools/notes.py is for a gated synth (one note per burst of level); this one follows the pitch inside a burst.
#   riff_notes.py <file.wav> <from_s> <to_s> <out.csv> [--tune cents] [--low key] [--high key] [--least s]
# Writes "start_s,end_s,pitch_midi,velocity". The key is the lowest in [--low, --high] whose harmonics hold the level
# (default 31-51, G1 to D-sharp 3: a four-string bass tuned down to D reads from its second harmonic up, and the synth
# an octave under it is not taken for the note). Check the list with tools/notes_vs_record.py before using it.
import sys, numpy as np, soundfile as sf
from scipy.signal import resample_poly, butter, sosfiltfilt
p, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
tune, low, high, least = opt('--tune', 0), int(opt('--low', 31)), int(opt('--high', 51)), opt('--least', 0.07)
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int((a - 0.1) * r), stop=int((b + 0.1) * r)); x = x.mean(axis=1) if x.ndim > 1 else x
x = resample_poly(x, 8000, sr); sr = 8000; x = sosfiltfilt(butter(4, [40, 1500], btype='band', fs=sr, output='sos'), x)
win = int(0.09 * sr); hop = int(0.01 * sr); pad = 16384; w = np.hanning(win); freqs = np.fft.rfftfreq(pad, 1 / sr)
keys = np.arange(low, high + 0.01, 0.1); hz = 440 * 2 ** ((keys - 69 + tune / 100) / 12)
frames = []; t0 = int(0.1 * sr)
for i in range(t0, len(x) - win - t0, hop):
    seg = x[i - win // 2:i + win // 2]; S = np.abs(np.fft.rfft(seg * w, pad)) * 2 / w.sum()
    at = lambda f: np.interp(f, freqs, S)
    score = sum(at(n * hz) for n in range(1, 9)) - 0.6 * sum(at((n + 0.5) * hz) for n in range(1, 9))
    j = int(np.argmax(score)); frames.append((a + (i - t0) / sr, keys[j], 20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9), score[j] / (sum(at(n * hz[j]) for n in range(1, 9)) + 1e-12)))
t = np.array([f[0] for f in frames]); k = np.array([f[1] for f in frames]); lv = np.array([f[2] for f in frames]); sure = np.array([f[3] for f in frames])
on = (lv > np.percentile(lv, 95) - 16) & (sure > 0.45); kr = np.round(k)
rows = []; i = 0
while i < len(t):
    if not on[i]: i += 1; continue
    j = i
    while j + 1 < len(t) and on[j + 1] and kr[j + 1] == kr[i] and lv[j + 1] > lv[j] - 6 + (0 if j > i + 3 else -99): j += 1   # a new strike of the same key shows as the level jumping back up
    if t[j] - t[i] + 0.01 >= least: rows.append((t[i] - 0.02, t[j] + 0.01, int(kr[i]), float(lv[i:j + 1].max())))
    i = j + 1
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
with open(out, 'w') as f:
    f.write('start_s,end_s,pitch_midi,velocity\n')
    for s, e, key, level in rows: f.write(f'{s:.3f},{e:.3f},{key},100\n')
for s, e, key, level in rows: print(f'{s:8.3f} {e:8.3f}  {e - s:5.2f} s  {names[key % 12]}{key // 12 - 1} ({key})  {level:6.1f} dB')
print(len(rows), 'notes ->', out)
