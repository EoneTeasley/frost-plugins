# DOES THE NOTE LIST PLAY WHAT THE RECORD PLAYS? For every note of a list, in the stem while the note lasts: the note's
# own tone (within 40 cents of the key) must stand at least 3 dB over the keys a semitone under and over it, and must be
# within 25 dB of the loudest note of the list (it is really sounding). Prints one line a note and how many failed.
#   notes_vs_record.py <stem> <notes.csv> [--up keys] [--late s] [--tune cents]
# A list's optional fifth number is the harmonic a note is read by (1 = its own tone).
# CONTROLS (each must fail many): --up 1 reads the list a semitone too high; --late 0.94 reads it half a bar late.
import sys, numpy as np, soundfile as sf
args = sys.argv[1:]; opt = lambda k, d: float(args[args.index(k) + 1]) if k in args else d
stem, listing = args[0], args[1]; up, late, tune = opt("--up", 0), opt("--late", 0), opt("--tune", 0)
notes = []
for text in open(listing):
    part = text.strip().split(",")
    try: notes.append((float(part[0]) + late, float(part[1]) + late, int(part[2]) + up, int(part[3]), int(part[4]) if len(part) > 4 else 1))
    except (ValueError, IndexError): continue
sr = sf.info(stem).samplerate; names = "C C# D D# E F F# G G# A A# B".split()
def tone(y, key, harmonic):   # the power within 40 cents of the key (or of one of its harmonics)
    N = len(y); m = np.abs(np.fft.rfft(y * np.hanning(N), 8 * N)) ** 2; f = np.fft.rfftfreq(8 * N, 1 / sr)
    hz = harmonic * 440 * 2 ** ((key - 69 + tune / 100) / 12); sel = (f > hz * 2 ** (-40 / 1200)) & (f < hz * 2 ** (40 / 1200))
    return m[sel].max()
rows = []
for a, b, key, vel, harmonic in notes:
    a2 = a + min(0.03, (b - a) * 0.2); y, _ = sf.read(stem, start=int(a2 * sr), stop=int(b * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
    own, under, over = tone(y, key, harmonic), tone(y, key - 1, harmonic), tone(y, key + 1, harmonic)
    rows.append((a, b, key, 10 * np.log10(own + 1e-20), 10 * np.log10(own / max(under, over) + 1e-20), harmonic))
top = max(r[3] for r in rows); failed = 0
for a, b, key, level, stands, harmonic in rows:
    ok = stands >= 3 and level >= top - 25; failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {a:8.3f}-{b:8.3f}  {names[int(key) % 12]}{int(key) // 12 - 1:<2} ({int(key)})  {level - top:+6.1f} dB under the loudest, {stands:+5.1f} dB over its neighbours{'' if harmonic == 1 else f'  (read by harmonic {harmonic})'}")
print(f"{len(rows) - failed} of {len(rows)} notes are on the record where the list says; {failed} failed")
sys.exit(1 if failed else 0)
