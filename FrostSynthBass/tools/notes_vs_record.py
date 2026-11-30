# Is a note list the record's? For every note: the record's bass is sounding through it, and the pitch the comb reads
# there is the note's key. Between notes: the record's bass is quiet, and a gap the list leaves inside a phrase is a gap
# on the record too (a list with holes the record does not have fails). Run with --control the same list is moved half a
# bar late, which must fail.
#   notes_vs_record.py <record-bass.wav> <notes.csv> [--tune cents] [--control]
import sys, csv, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
p, notes = sys.argv[1], sys.argv[2]; tune = float(sys.argv[sys.argv.index('--tune') + 1]) if '--tune' in sys.argv else 0
rows = [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(notes))]
if '--control' in sys.argv: rows = [(s + 1.15, e + 1.15, k) for s, e, k in rows]
a, b = rows[0][0] - 0.5, rows[-1][1] + 0.5; r = sf.info(p).samplerate
x, sr = sf.read(p, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
y = sosfiltfilt(butter(4, [45, 900], btype='band', fs=sr, output='sos'), x); h = int(0.005 * sr)
db = 20 * np.log10(np.array([np.sqrt(np.mean(y[i:i + 2 * h] ** 2)) for i in range(0, len(y) - 2 * h, h)]) + 1e-9); db -= np.percentile(db, 95)
on = db > -14; t = a + np.arange(len(db)) * 0.005 + 0.005; inside = np.zeros(len(db), bool); bad = 0
def amp(seg, f):
    tt = np.arange(len(seg)) / sr; w = np.hanning(len(seg)); return abs(np.sum(seg * w * np.exp(-2j * np.pi * f * tt))) / w.sum()
for s, e, k in rows:
    m = (t >= s + (0.03 if e - s >= 0.12 else 0.02)) & (t <= e + (0 if e - s >= 0.12 else 0.02));   # (a short stab is read to just past its end)
    inside |= (t >= s - 0.02) & (t <= e + 0.09)   # (a note takes ~20 ms to come up and ~80 ms to go)
    held = on[m].mean() if m.any() else 0
    seg = x[int((s + 0.02 - a) * sr):int((e - a) * sr)]; cand = np.arange(k - 12 - 2.5, k - 12 + 2.55, 0.1)   # the comb sits an octave under the key
    sc = [sum(amp(seg, n * 440 * 2 ** ((c - 69 + tune / 100) / 12)) for n in range(2, 11)) for c in cand]; read = cand[int(np.argmax(sc))] + 12
    ok = held >= (0.8 if e - s >= 0.12 else 0.6) and (abs(read - k) <= 0.5 or e - s < 0.12)   # (a note under 0.12 s is too short for the comb to tell a semitone)
    bad += not ok; print(f'{"ok  " if ok else "FAIL"} {s:8.3f}-{e:8.3f}  key {k}  sounding {held * 100:3.0f}% of it, pitch read {read:5.1f}')
# a hole in the list must be a hole on the record: where one note ends 30 ms or more before the next begins (and they are
# less than half a second apart, so it is inside a phrase), the record's bass must fall quiet in between
for (s0, e0, _), (s1, _, _) in zip(rows, rows[1:]):
    if 0.03 <= s1 - e0 < 0.5:
        m = (t >= e0) & (t <= s1); dips = (~on[m]).any() if m.any() else False
        bad += not dips; print(f'{"ok  " if dips else "FAIL"} {e0:8.3f}-{s1:8.3f}  the list is silent here: the record {"falls quiet too" if dips else "plays straight through"}')
quiet = 1 - on[~inside].mean(); print(f'{"ok  " if quiet >= 0.9 else "FAIL"} between the notes the record\'s bass is quiet {quiet * 100:.0f}% of the time')
bad += quiet < 0.9; print(f'{bad} failed'); sys.exit(1 if bad else 0)
