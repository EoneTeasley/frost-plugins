# How fast a note goes when it is let go: every long note of <key> lined up at the moment its level has fallen 3 dB
# from where it was held, and the level from there on averaged across them. Prints the fall and the time constant of
# the straight part (-6 to -30 dB). Run on the record and on the synth's render of the same notes.
#   letgo.py <file.wav> <notes.csv> <key>
import sys, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
p, notes, key = sys.argv[1], sys.argv[2], int(sys.argv[3])
x, sr = sf.read(p); x = x.mean(axis=1) if x.ndim > 1 else x
rows = [(float(r['start_s']), float(r['end_s'])) for r in csv.DictReader(open(notes)) if int(r['pitch_midi']) == key and float(r['end_s']) - float(r['start_s']) >= 0.45]
y = sosfiltfilt(butter(4, [70, 900], btype='band', fs=sr, output='sos'), x); h = int(0.002 * sr); w = int(0.036 * sr)   # 36 ms: a whole period of the lower oscillator and a bit
falls = []
for s, e in rows:
    a = int((s + 0.25) * sr); seg = y[a:int((e + 0.4) * sr)]
    env = np.array([np.sqrt(np.mean(seg[i:i + w] ** 2)) for i in range(0, len(seg) - w, h)]); db = 20 * np.log10(env + 1e-9); held = np.median(db[:60])
    below = np.where(db < held - 3)[0]
    if len(below) and below[0] + 110 < len(db): falls.append(db[below[0]:below[0] + 110] - held)
f = np.mean(falls, axis=0); t = np.arange(len(f)) * 0.002
print(f'{p.split("/")[-1]}: {len(falls)} notes. Level after the let-go (0 = held), every 10 ms: ' + ' '.join(f'{v:.0f}' for v in f[::5]))
m = (f < -6) & (f > -30); slope = np.polyfit(t[m], f[m], 1)[0]; print(f'  falls {-slope:.0f} dB a second between -6 and -30 dB: a time constant of {8.686 / -slope * 1000:.0f} ms (the 36 ms reading window adds a little)')
