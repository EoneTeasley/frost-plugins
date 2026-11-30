# WHICH KEYS SOUND BETWEEN TWO MOMENTS of a stem, by the same test tools/notes_vs_record.py applies: a key is listed when
# its own tone stands 3 dB or more over the keys a semitone either side. Prints each with its level under the strongest.
#   chord.py <stem> <from_s> <to_s> [more from/to pairs] [--low 65] [--high 100] [--within 25]
# A reading aid for writing a note list: a listed key may be another key's harmonic (one an octave, or an octave and a
# fifth, over a stronger key is marked "?").
import sys, numpy as np, soundfile as sf
args = sys.argv[1:]; opt = lambda k, d: float(args[args.index(k) + 1]) if k in args else d
cut = min([args.index(a) for a in args if a.startswith("--")] + [len(args)])
stem, spans = args[0], [float(a) for a in args[1:cut]]; low, high, within = int(opt("--low", 65)), int(opt("--high", 100)), opt("--within", 25)
sr = sf.info(stem).samplerate; names = "C C# D D# E F F# G G# A A# B".split()
for a, b in zip(spans[0::2], spans[1::2]):
    y, _ = sf.read(stem, start=int(a * sr), stop=int(b * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
    N = len(y); m = np.abs(np.fft.rfft(y * np.hanning(N), 8 * N)) ** 2; f = np.fft.rfftfreq(8 * N, 1 / sr)
    def tone(key):
        hz = 440 * 2 ** ((key - 69) / 12); sel = (f > hz * 2 ** (-40 / 1200)) & (f < hz * 2 ** (40 / 1200)); return 10 * np.log10(m[sel].max() + 1e-20)
    lev = {k: tone(k) for k in range(low - 1, high + 2)}; top = max(lev.values()); out = []
    for k in range(low, high + 1):
        if lev[k] - max(lev[k - 1], lev[k + 1]) >= 3 and lev[k] >= top - within:
            ghost = any(lev.get(k - d, -999) > lev[k] + 3 for d in (12, 19, 24))
            out.append(f"{names[k % 12]}{k // 12 - 1}({k}){'?' if ghost else ''} {lev[k] - top:+.0f}")
    print(f"{a:8.3f}-{b:8.3f}  " + "  ".join(out))
