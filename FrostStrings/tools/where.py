# WHERE ARE THE STRINGS? Every 2 seconds of the record: how loud each split-out stem is, and how much of the "other"
# stem (strings, keys and guitar together, as Demucs leaves them) sits in the strings' upper range (1.2-5 kHz).
#   where.py <stems folder> [step_s]
# Prints a table; the stretches where "other" is loud and the rest is not are where the strings are most exposed.
import sys, glob, os, numpy as np, soundfile as sf, scipy.signal as sg
folder = sys.argv[1]; step = float(sys.argv[2]) if len(sys.argv) > 2 else 2.0
stems = {}
for p in sorted(glob.glob(os.path.join(folder, "*.wav")) + glob.glob(os.path.join(folder, "*.flac"))):
    # Demucs's own names (other.wav ...) or the library's ("1 Other - the strings are here ... (Demucs stem).wav"): the
    # key is the stem's kind, the first of these words in the name
    base = os.path.splitext(os.path.basename(p))[0].lower()
    kind = next((w for w in ("other", "bass", "drums", "guitar", "piano", "vocals") if w in base), base)
    y, sr = sf.read(p); stems[kind] = y.mean(axis=1) if y.ndim > 1 else y
assert "other" in stems, "no stem named other in %s" % folder
names = list(stems); n = min(len(v) for v in stems.values())
db = lambda x: 10 * np.log10(np.mean(x * x) + 1e-12)
hi = sg.sosfilt(sg.butter(4, [1200, 5000], btype="band", fs=sr, output="sos"), stems["other"]) if "other" in stems else None
print("  time  " + "  ".join(f"{k:>7}" for k in names) + "   other 1.2-5k   other minus the loudest of the rest")
for a in range(0, n - int(step * sr), int(step * sr)):
    b = a + int(step * sr); lv = {k: db(stems[k][a:b]) for k in names}
    rest = max(v for k, v in lv.items() if k != "other")
    print(f"{a / sr:6.0f}  " + "  ".join(f"{lv[k]:7.1f}" for k in names) + f"   {db(hi[a:b]):7.1f}        {lv['other'] - rest:+6.1f}")
