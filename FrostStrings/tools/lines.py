# WHICH KEYS SOUND, sixteenth by sixteenth, in a stretch of a stem: for every key from C4 to C8 the strength of its own
# tone and of its next four harmonics (a note with harmonics, not a lone partial of a lower note), read in each
# sixteenth-note slot of the record's grid (tools/grid.py). Prints, per slot, the keys that stand out.
#   lines.py <stem> <from_s> <to_s> [--bpm 128.105] [--beat 0.014] [--top 4] [--floor -18] [--tune cents] [--low 60]
# This is a reading aid for writing a note list by hand; tools/notes_vs_record.py is what checks the list.
import sys, numpy as np, soundfile as sf
args = sys.argv[1:]; opt = lambda k, d: float(args[args.index(k) + 1]) if k in args else d
path, t0, t1 = args[0], float(args[1]), float(args[2])
bpm, beat, top, floor, tune = opt("--bpm", 128.105), opt("--beat", 0.014), int(opt("--top", 4)), opt("--floor", -18), opt("--tune", 0)
sr = sf.info(path).samplerate; pad = 0.2
first = max(0, int((t0 - pad) * sr))   # never before the file's start (a negative start reads from its END)
y, _ = sf.read(path, start=first, stop=int((t1 + pad) * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
N = 8192; hop = 256; win = np.hanning(N)
frames = np.array([np.abs(np.fft.rfft(win * y[i:i + N])) for i in range(0, len(y) - N, hop)])
times = first / sr + (np.arange(len(frames)) * hop + N / 2) / sr
freqs = np.fft.rfftfreq(N, 1 / sr)
keys = np.arange(int(opt('--low', 60)), 109); names = "C C# D D# E F F# G G# A A# B".split()
def strength(spec, key):   # the key's own tone and four harmonics, each the most within 35 cents, the weaker ones counting less
    hz = 440 * 2 ** ((key - 69 + tune / 100) / 12); s = 0; own = 0
    for h in range(1, 6):
        f = hz * h
        if f > sr / 2 - 200: break
        sel = (freqs > f * 2 ** (-35 / 1200)) & (freqs < f * 2 ** (35 / 1200)); v = spec[sel].max() if sel.any() else 0
        if h == 1: own = v
        s += v * 0.75 ** (h - 1)
    return s, own
six = 60 / bpm / 4; k0 = int(np.ceil((t0 - beat) / six))
print("slot  time     bar.beat.16th   keys standing out (dB under the stretch's strongest; * = its own tone is the strongest thing near it)")
rows = []
for k in range(k0, int((t1 - beat) / six)):
    a, b = beat + k * six, beat + (k + 1) * six
    sel = (times >= a + 0.02) & (times < b - 0.005)
    if not sel.any(): continue
    spec = frames[sel].mean(axis=0)
    rows.append((k, a, [strength(spec, key) for key in keys]))
peak = max(max(s for s, _ in r[2]) for r in rows)
for k, a, st in rows:
    s = np.array([x[0] for x in st]); db = 20 * np.log10(s / peak + 1e-9)
    # a key stands out when it is a local peak over its neighbours and is not just the octave-under ghost of a stronger key
    out = []
    for i in np.argsort(-db):
        if db[i] < floor or len(out) >= top: break
        if (i > 0 and s[i - 1] > s[i]) or (i < len(s) - 1 and s[i + 1] > s[i]): continue
        out.append(f"{names[keys[i] % 12]}{keys[i] // 12 - 1}({keys[i]}) {db[i]:+.0f}")
    bar, rem = divmod(k, 16); print(f"{k:5d} {a:7.3f}  {bar + 1:3d}.{rem // 4 + 1}.{rem % 4 + 1}   " + "  ".join(out))
