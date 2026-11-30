# The notes of a bass that is held and let go cleanly (a gated synth): where each starts and ends, by its level, and its
# pitch, by the comb of harmonics that holds the most. Writes "start_s,end_s,key,velocity" lines (the plugin's render
# takes them). The key written is the LOUD oscillator's (the comb's own fundamental is the octave under it when the
# even harmonics carry the note: --sub-octave says the comb sits an octave under the key, as on Holy Ghost).
#   notes.py <file.wav> <from_s> <to_s> <out.csv> [--tune cents] [--floor dB under the loudest] [--sub-octave]
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
p, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
tune, floor, sub = opt('--tune', 0), opt('--floor', 14), '--sub-octave' in sys.argv
r = sf.info(p).samplerate; x, sr = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
y = sosfiltfilt(butter(4, [45, 900], btype='band', fs=sr, output='sos'), x)
hop = int(0.005 * sr); win = int(0.030 * sr)
env = np.array([np.sqrt(np.mean(y[i:i + win] ** 2)) for i in range(0, len(y) - win, hop)]); db = 20 * np.log10(env + 1e-9)
top = np.percentile(db, 95); on = db > top - floor
def amp(seg, f):
    t = np.arange(len(seg)) / sr; w = np.hanning(len(seg)); return 2 * abs(np.sum(seg * w * np.exp(-2j * np.pi * f * t))) / w.sum()
rows = []; i = 0
while i < len(on):
    if not on[i]: i += 1; continue
    j = i
    while j + 1 < len(on) and on[j + 1]: j += 1
    s, e = i * hop / sr, (j * hop + win) / sr
    if e - s >= 0.07:
        seg = x[int((s + 0.02) * sr):int((e - 0.02) * sr)]
        cand = 27.5 * 2 ** (np.arange(0, 30, 0.05) / 12)   # A0 .. D#3, in 5-cent steps
        score = [sum(amp(seg, k * f) for k in range(1, 17)) - 0.5 * sum(amp(seg, (k + 0.5) * f) for k in range(1, 17)) for f in cand]
        f = cand[int(np.argmax(score))]; key = 69 + 12 * np.log2(f / 440) - tune / 100 + (12 if sub else 0)
        rows.append((a + s, a + e, key, float(np.max(db[i:j + 1]) - top)))
    i = j + 1
with open(out, 'w') as f:
    f.write('start_s,end_s,pitch_midi,velocity\n')
    for s, e, k, l in rows: f.write(f'{s:.4f},{e:.4f},{int(round(k))},100\n')
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
for s, e, k, l in rows: print(f'{s:8.3f} {e:8.3f}  {e - s:5.2f} s  key {k:6.2f} {names[int(round(k)) % 12]}{int(round(k)) // 12 - 1}  {l:+5.1f} dB')
print(len(rows), 'notes ->', out)
