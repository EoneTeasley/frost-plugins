# THE SONG FOLDER'S TAKES AND MIDI, made offline, never played.
#   takes.py <song folder> <the record's split-out "other" stem> <render dir>
# For each stretch: the record's strings (the "other" stem, which also holds the horns and keys), and Frost Strings
# playing the same notes (tools/render), each at -19 LUFS (pyloudnorm), held under -1 dBTP (true peak), with a 5 ms fade
# at either end. The renders are made by tools/render_takes.sh, which puts each stretch at the record's own time there
# (the outro 18 ms later than the grid: README "The record's beat drifts"). Then the string line as MIDI, both stretches at their own place in the song, at the
# record's tempo (128.105 BPM), counted from the record's beat 1 (0.014 s in), the hook and run on the grid and the outro 18 ms
# after it, where the record has drifted to: dropped at bar 1 over
# "Full song/2 Canned Heat - from beat 1 ...wav" (the record with those 14 ms cut off), it lines up.
import sys, os, struct, numpy as np, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
folder, stem, renders = sys.argv[1], sys.argv[2], sys.argv[3]
here = os.path.dirname(os.path.abspath(__file__)); ref = os.path.join(here, "..", "reference")
STRETCH = [("run and held chord (bars 74-76)", "run-and-held-chord-notes.csv", 137.0, 141.8),
           ("the hook (bars 26-28)", "hook-notes.csv", 48.0, 52.3),
           ("the outro line (bars 104-112)", "outro-line-notes.csv", 194.0, 210.3)]
SR = 44100; meter = pyln.Meter(SR)
def ready(x):   # stereo, 5 ms fades
    x = x if x.ndim > 1 else np.stack([x, x], 1); f = int(0.005 * SR); r = np.linspace(0, 1, f)[:, None]
    x = x.copy(); x[:f] *= r; x[-f:] *= r[::-1]; return x
def notes(name):
    out = []
    for t in open(os.path.join(ref, name)):
        p = t.strip().split(",")
        try: out.append((float(p[0]), float(p[1]), int(p[2]), int(p[3])))
        except (ValueError, IndexError): pass
    return out
n = 1
for label, csv, a, b in STRETCH:
    rec, r = sf.read(stem, start=int(a * SR), stop=int(b * SR)); assert r == SR
    syn, r2 = sf.read(os.path.join(renders, csv.replace(".csv", ".wav")), stop=int((b - a) * SR)); assert r2 == SR
    # every take at -19 LUFS (so the folder browses level), unless that would put a TRUE peak (4x oversampled, as a meter
    # in dBTP reads it) over -1.05 dBTP: then the pair is turned down together, so it stays matched
    lr, ls = meter.integrated_loudness(rec), meter.integrated_loudness(syn)
    rec = rec * 10 ** ((-19 - lr) / 20); syn = syn * 10 ** ((-19 - ls) / 20)
    tp = lambda x: np.abs(resample_poly(x, 4, 1, axis=0)).max()
    top = max(tp(rec), tp(syn)); g = min(1.0, 10 ** (-1.05 / 20) / top)
    for x, name in ((rec, f"{n} Canned Heat strings - {label} - the record (split-out other stem).wav"),
                    (syn, f"{n + 1} Frost Strings - {label} - same notes.wav")):
        sf.write(os.path.join(folder, name), ready(x * g), SR, subtype="PCM_24")
        print(f"{name}: {meter.integrated_loudness(x * g):.1f} LUFS, peak {20 * np.log10(np.abs(x * g).max()):.2f} dBFS, true peak {20 * np.log10(tp(x * g)):.2f} dBTP")
    n += 2
# ---- the MIDI: one track, every note of every stretch at its own time in the song, as each list stands: the hook and the
# outro are on the sixteenths (reference/hook-notes.csv says why it was snapped; hook-notes-as-read.csv keeps the reading),
# and the printout says how far any note sits off them. The notes were read off the "other" stem, which holds the horns and
# keys too, so the file says so in its name.
PPQ, BPM, BEAT0 = 960, 128.105, 0.014
def grid(t): s = 60 / BPM / 4; return BEAT0 + round((t - BEAT0) / s) * s
# from the record's beat 1, so the notes sit on the grid (under the record trimmed to its beat 1). The lists are written
# to the millisecond, so a time within 2 ms of a sixteenth IS that sixteenth (a tick here is 0.49 ms): it is written on it
def tick(t): return int(round(((grid(t) if abs(grid(t) - t) <= 0.002 else t) - BEAT0) * BPM / 60 * PPQ))
# ... and the outro 18 ms after its sixteenths, where the record plays it (its beat has drifted that much later by then:
# README "The record's beat drifts"; 37 ticks here). The hook and the run stay on the grid
LATE = {"outro-line-notes.csv": int(round(0.018 * BPM / 60 * PPQ))}
ev = []; moved = []
for _, csv, _, _ in STRETCH:
    for s0, s1, key, vel in notes(csv):
        d = LATE.get(csv, 0)
        moved.append(abs(grid(s0) - s0)); ev += [(tick(s0) + d, 1, key, vel), (tick(s1) + d, 0, key, 0)]
ev.sort(key=lambda e: (e[0], e[1]))
def vlq(v):
    b = [v & 0x7F]; v >>= 7
    while v: b.insert(0, (v & 0x7F) | 0x80); v >>= 7
    return bytes(b)
us = int(round(60e6 / BPM)); body = b"\x00\xff\x03" + vlq(len(b"Frost Strings - Canned Heat strings")) + b"Frost Strings - Canned Heat strings"
body += b"\x00\xff\x51\x03" + us.to_bytes(3, "big") + b"\x00\xff\x58\x04\x04\x02\x18\x08"
last = 0
for t, on, key, vel in ev: body += vlq(t - last) + bytes([0x90 if on else 0x80, key, vel if on else 64]); last = t
body += b"\x00\xff\x2f\x00"
mid = os.path.join(folder, f"{n} Canned Heat strings line (read off the strings, horns and keys stem) - hook, run, outro at their place, 128.1 BPM.mid")
open(mid, "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ) + b"MTrk" + struct.pack(">I", len(body)) + body)
late = LATE["outro-line-notes.csv"]
offgrid = sum(1 for t, on, _, _ in ev if on and t % (PPQ // 4) and (t - late) % (PPQ // 4))
outro = sum(1 for t, on, _, _ in ev if on and (t - late) % (PPQ // 4) == 0 and t % (PPQ // 4))
print(f"{os.path.basename(mid)}: {len(ev) // 2} notes; {1000 * max(moved):.1f} ms at most from a sixteenth in the lists; "
      f"{offgrid} note starts off both the .mid's sixteenth grid and the outro's ({outro} sit {late} ticks, "
      f"{1000 * late / PPQ * 60 / BPM:.1f} ms, after it: the outro)")
