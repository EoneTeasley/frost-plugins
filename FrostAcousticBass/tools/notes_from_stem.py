# The bass part of the record, as a note list, read off the split-out bass (Demucs htdemucs "bass" stem).
#   notes_from_stem.py <bass-stem.flac> <out.csv>
# Each note: an onset (librosa, backtracked to the start of the rise) to the next onset or to where the level falls
# 24 dB under the note's peak; its pitch the median of pYIN's voiced frames inside it (30-400 Hz), rounded to a key.
# Velocity: the note's peak level, mapped so the loudest tenth are 112 and 24 dB under that is 40.
# Then the CONTROL (printed): the list played back as plain tones at those pitches, against the stem, scored on a
# constant-Q picture of 30-400 Hz; the same list moved one semitone up and down must score clearly worse, or the list
# says nothing about the record.
import sys, csv, numpy as np, librosa

src, out = sys.argv[1], sys.argv[2]
sr = 22050
y, _ = librosa.load(src, sr=sr, mono=True)
hop = 128
f0, voiced, _ = librosa.pyin(y, fmin=30, fmax=400, sr=sr, frame_length=4096, hop_length=hop)
rms = librosa.feature.rms(y=y, frame_length=2048, hop_length=hop)[0]
db = 20 * np.log10(rms + 1e-9)
ons = librosa.onset.onset_detect(y=y, sr=sr, hop_length=hop, backtrack=True, units='frames', delta=0.08, wait=6)
floor = np.percentile(db, 95) - 40
notes = []
for i, a in enumerate(ons):
    b = ons[i + 1] if i + 1 < len(ons) else len(db) - 1
    seg = db[a:b]
    if len(seg) < 4: continue
    pk = a + int(np.argmax(seg[: max(4, min(len(seg), 40))]))
    if db[pk] < floor: continue
    end = b
    for j in range(pk, b):
        if db[j] < db[pk] - 24: end = j; break
    fr = [f for f, v in zip(f0[pk:end], voiced[pk:end]) if v and f > 0]
    if len(fr) < 3: continue
    key = int(round(np.median(librosa.hz_to_midi(np.array(fr)))))
    notes.append([a * hop / sr, end * hop / sr, key, db[pk]])
top = np.percentile([n[3] for n in notes], 90)
for n in notes: n[3] = int(np.clip(112 - (top - n[3]) * (72 / 24), 20, 127))
with open(out, 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['start_time_s', 'end_time_s', 'pitch_midi', 'velocity'])
    for n in notes: w.writerow([f'{n[0]:.4f}', f'{n[1]:.4f}', n[2], n[3]])
keys = [n[2] for n in notes]
print(f'{len(notes)} notes, keys {min(keys)}-{max(keys)} ({librosa.midi_to_note(min(keys))}-{librosa.midi_to_note(max(keys))}), most common',
      [librosa.midi_to_note(k) for k, _ in sorted(((k, keys.count(k)) for k in set(keys)), key=lambda t: -t[1])[:6]])

def tones(shift):
    z = np.zeros_like(y); t = np.arange(len(y)) / sr
    for a, b, k, v in notes:
        i0, i1 = int(a * sr), int(b * sr); hz = librosa.midi_to_hz(k + shift)
        z[i0:i1] += np.sin(2 * np.pi * hz * t[i0:i1]) * np.hanning(max(2, i1 - i0))
    return z
def cq(x): return np.abs(librosa.cqt(x, sr=sr, hop_length=512, fmin=30, n_bins=48, bins_per_octave=12))
S = cq(y); S /= (np.linalg.norm(S, axis=0, keepdims=True) + 1e-9)
for shift in (0, 1, -1):
    T = cq(tones(shift)); T /= (np.linalg.norm(T, axis=0, keepdims=True) + 1e-9)
    print(f'shift {shift:+d}: match {np.mean(np.sum(S * T, axis=0)):.3f}')
