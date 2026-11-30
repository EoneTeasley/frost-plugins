# The keys' notes in a stretch of a record, from basic-pitch's reading of the split-out keys, tidied: octave and fifth
# ghosts of a lower note that starts with them are dropped, repeats merged, and each note's loudness read off the stem.
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa python tools/clav_notes.py \
#       <keys-stem.flac|wav> <basic_pitch.csv> <from_s> <to_s> <out.csv> [--offset s]
# basic_pitch.csv comes from: uvx --python 3.11 --with "setuptools<81" basic-pitch <outdir> <stem cut>.wav --save-note-events
# (--offset: where the cut that basic-pitch read starts in the record). Writes start_s,end_s,key,velocity in RECORD seconds.
# It is a machine reading: tools/clav_notes_check.py says how well it stands on the audio, with its controls.
import sys, csv, numpy as np, soundfile as sf, librosa
stem, bp, a, b, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), sys.argv[5]
off = float(sys.argv[sys.argv.index('--offset') + 1]) if '--offset' in sys.argv else 0.0
rows = []
for r in list(csv.reader(open(bp)))[1:]:
    s, e, k = float(r[0]) + off, float(r[1]) + off, int(r[2])
    if a <= s < b and 29 <= k <= 88: rows.append([s, e, k, int(r[3])])       # a Clavinet's keys: F1 to E6
rows.sort()
# a higher note that starts with a lower one and sits on its overtones (octave, twelfth, two octaves, +major third,
# +fifth, +flat seventh) is that note's overtone, not a key: basic-pitch hears a clavinet's loud 2nd-7th harmonics as keys
ghost = {12, 19, 24, 28, 31, 34}
keep = []
for n in rows:
    if any(m is not n and n[2] - m[2] in ghost and abs(n[0] - m[0]) < 0.06 and m[1] > n[0] + 0.05 for m in rows): continue
    keep.append(n)
# the same key again inside 60 ms of its own end is one note
merged = []
for n in keep:
    prev = next((m for m in reversed(merged) if m[2] == n[2]), None)
    if prev and n[0] - prev[1] < 0.06 and n[0] - prev[0] < 0.2: prev[1] = max(prev[1], n[1])
    else: merged.append(n)
# loudness: the level of the note's first four harmonics in its first 80 ms, against the loudest note's -> velocity 40..120
r = sf.info(stem).samplerate; x, sr = sf.read(stem, start=int(a * r), stop=int((b + 1) * r)); x = x.mean(axis=1) if x.ndim > 1 else x
def level(s, k):
    i = int((s - a) * sr); seg = x[i:i + int(0.08 * sr)]
    if len(seg) < 64: return 1e-9
    t = np.arange(len(seg)) / sr; w = np.hanning(len(seg)); f = 440 * 2 ** ((k - 69) / 12)
    return np.sqrt(sum(abs(np.sum(seg * w * np.exp(-2j * np.pi * h * f * t))) ** 2 for h in (1, 2, 3, 4))) / w.sum()
lv = np.array([20 * np.log10(level(n[0], n[2]) + 1e-12) for n in merged]); top = np.percentile(lv, 95)
with open(out, 'w') as f:
    f.write('start_s,end_s,key,velocity\n')
    for n, l in zip(merged, lv): f.write(f'{n[0]:.4f},{n[1]:.4f},{n[2]},{int(np.clip(110 + 2.5 * (l - top), 40, 120))}\n')
print(f'{len(rows)} read by basic-pitch, {len(rows) - len(keep)} overtone ghosts dropped, {len(keep) - len(merged)} repeats merged -> {len(merged)} notes in {out}')
