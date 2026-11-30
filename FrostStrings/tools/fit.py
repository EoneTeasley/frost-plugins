# HOW FAR IS THE SYNTH FROM THE RECORD, NOTE BY NOTE? For every note of a list, while it lasts (a long note in 0.6 s
# pieces), the level of each of its harmonics up to 10.5 kHz is read in the record's stem and in the synth's render of
# the same list (the most within 45 cents of where the harmonic belongs). ONE level match for the whole stretch, and the
# distance is the root-mean-square of what is left, dB, over every harmonic the record has within 40 dB of that note's
# strongest. Reading the notes' own harmonics leaves out what else is in the stem (the keys and horns Demucs leaves in).
#   fit.py <stem> <notes.csv> [--row "name=value,..."] [--set knob=value ...] [--bands N] [--against <file> <its from_s>]
#     --bands N   N rounds of moving the row's tone bands toward the record, printing the row it ends on
#     --play F    render the notes of F but score by the notes of <notes.csv> (one key sounding two octaves, against two keys)
#     --against   score another file against the stem instead of a render (the stem against itself reads 0)
# A first version read third-octave bands of whole pieces: it scored what else was in the stem (12 dB, zig-zag by band).
# Needs tools/render built. Nothing is played.
import sys, os, subprocess, tempfile, numpy as np, soundfile as sf
here = os.path.dirname(os.path.abspath(__file__)); args = sys.argv[1:]
stem, listing = args[0], args[1]
def opts(k): return [args[i + 1] for i, a in enumerate(args) if a == k]
row = dict(p.split("=") for o in opts("--row") for p in o.split(",") if p); knobs = opts("--set"); rounds = int((opts("--bands") or [0])[0])
notes = []
for text in open(listing):
    part = text.strip().split(",")
    try: notes.append((float(part[0]), float(part[1]), int(part[2])))
    except (ValueError, IndexError): continue
t0 = min(n[0] for n in notes) - 0.2
pieces = []   # (from, to, key)
for a, b, key in notes:
    n = max(1, int(round((b - a) / 0.6)))
    pieces += [(a + (b - a) * k / n, a + (b - a) * (k + 1) / n, key) for k in range(n)]
points = [(i, h, 440 * 2 ** ((key - 69) / 12) * h) for i, (_, _, key) in enumerate(pieces) for h in range(1, 40) if 440 * 2 ** ((key - 69) / 12) * h < 10500]
def levels(path, shift):   # every piece's every harmonic, dB
    sr = sf.info(path).samplerate; spectra = []
    for a, b, key in pieces:
        y, _ = sf.read(path, start=int((a - shift + 0.03) * sr), stop=int((b - shift) * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
        N = len(y); spectra.append((np.abs(np.fft.rfft(y * np.hanning(N), 4 * N)) ** 2 / N ** 2, np.fft.rfftfreq(4 * N, 1 / sr)))
    out = []
    for i, h, hz in points:
        m, f = spectra[i]; sel = (f > hz * 2 ** (-45 / 1200)) & (f < hz * 2 ** (45 / 1200)); out.append(10 * np.log10(m[sel].max() + 1e-20))
    return np.array(out)
target = levels(stem, 0.0)
heard = np.array([target[j] >= max(target[k] for k, p in enumerate(points) if p[0] == points[j][0]) - 40 for j in range(len(points))])
hz = np.array([p[2] for p in points])
def distance(got):
    d = (got - target)[heard]; d = d - np.median(d); d = np.clip(d, -25, 25)
    return np.sqrt(np.mean(d ** 2)), d
def render(row):
    out = os.path.join(tempfile.gettempdir(), f"fs-fit-{os.getpid()}.wav")
    cmd = [os.path.join(here, "render"), (opts("--play") or [listing])[0], out, "--from", f"{t0}"]
    if row: cmd += ["--row", ",".join(f"{k}={v}" for k, v in row.items())]
    for k in knobs: cmd += ["--set", k]
    if opts("--seed"): cmd += ["--seed", opts("--seed")[0]]   # another seating of the players (tools/render --seed)
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    got = levels(out, t0); os.remove(out); return got
def by_octave(d):
    edges = [400, 800, 1600, 3200, 6400, 10500]; f = hz[heard]
    return "  ".join(f"{a}-{b} Hz: {np.mean(d[(f >= a) & (f < b)]):+.1f} ({np.sum((f >= a) & (f < b))})" for a, b in zip(edges, edges[1:]) if np.any((f >= a) & (f < b)))
if "--against" in args:
    i = args.index("--against"); score, d = distance(levels(args[i + 1], float(args[i + 2])))
    print(f"{os.path.basename(args[i + 1])} against the stem: {score:.2f} dB over {int(heard.sum())} harmonics of {len(pieces)} pieces"); print("  synth minus record, by octave (how many harmonics): " + by_octave(d)); sys.exit()
# THE FLOOR: the record against itself. A held note's 0.6 s pieces are the same note at different moments; how far one
# piece's harmonics are from the next piece's is as close as anything can be expected to come (a section's harmonics
# never hold still), read the same way
def itself(lev):
    pair = {(p[0], p[1]): j for j, p in enumerate(points)}; same = []
    for i in range(len(pieces) - 1):
        if pieces[i][2] == pieces[i + 1][2] and abs(pieces[i][1] - pieces[i + 1][0]) < 1e-6:
            same += [lev[pair[(i, h)]] - lev[pair[(i + 1, h)]] for h in range(1, 40) if (i, h) in pair and heard[pair[(i, h)]]]
    same = np.clip(np.array(same) - np.median(same), -25, 25) if len(same) else np.array([np.nan])
    return np.sqrt(np.mean(same ** 2)), len(same)
bandHz = [200, 315, 500, 800, 1250, 2000, 3150, 5000, 8000, 12500]
got = render(row); score, d = distance(got)
for r in range(rounds):
    f = hz[heard]
    for k in range(2, 10):
        near = np.exp(-0.5 * (np.log2(f / bandHz[k]) / 0.4) ** 2)
        if near.sum() < 1.5: continue
        row[f"band{k}"] = f"{float(row.get(f'band{k}', 0)) - 0.5 * np.sum(d * near) / np.sum(near):.1f}"
    got = render(row); score, d = distance(got); print(f"round {r + 1}: {score:.2f} dB")
print(f"the synth against the stem: {score:.2f} dB over {int(heard.sum())} harmonics of {len(pieces)} pieces")
print("  synth minus record, by octave (how many harmonics): " + by_octave(d))
if "--notes" in args:   # each note's own harmonics: how far off on average (its level), and how far its first harmonic is off against the rest
    names = "C C# D D# E F F# G G# A A# B".split(); idx = np.nonzero(heard)[0]; seen = []
    for a, b, key in notes:
        mine = [k for k, j in enumerate(idx) if a - 1e-6 <= pieces[points[j][0]][0] < b and pieces[points[j][0]][2] == key]
        firsts = [k for k in mine if points[idx[k]][1] == 1]
        print(f"    {a:8.3f} {names[key % 12]}{key // 12 - 1:<2} synth minus record: all its harmonics {np.mean(d[mine]):+5.1f} dB, its own tone {np.mean(d[firsts]) if firsts else float('nan'):+5.1f} dB")
floor, n = itself(target); own, _ = itself(got)
print(f"  the floor: the record's held notes, one piece against the next: {floor:.2f} dB ({n} harmonics); the synth's own, the same way: {own:.2f} dB")
if rounds: print("  row: " + ",".join(f"{k}={v}" for k, v in row.items()))
