#!/usr/bin/env python3
"""FROST PIANO: set a piano row's case (its eight tone bands) against a recording, and say how close the row now is.

    uv run --with numpy --with scipy python tools/fit.py <recording.wav> <its notes.csv> [--piano id] [--rounds 8]
                                                       [--check] [--limit dB] [--row name=value ...]

The recording's notes (basic-pitch's CSV, see README "Adding a piano") are played through the engine by tools/render
with the pedal down, and the two long-term spectra are compared in third-octave steps, 80 Hz to 6.3 kHz, each set to
the same overall level. Each round moves the row's eight bands toward the recording. Nothing is played aloud.

--limit keeps every band within that many dB (default 18). A band that wants more than about 9 is not the case's tone:
it is the piano underneath being the wrong piano there (a weak bass note, a dull hammer), and a big band will boom or
hiss on every other note. Keep the limit and accept the miss.
--check fits nothing: it measures the row as it is in src/pianos.hpp and exits 1 if it is not close (the gate).
--row passes a number through to render for every run (trying a ring time or a width before it is typed in).

What it prints at the end is the row's `band` line to type into src/pianos.hpp, and the match:
    tone    the worst and the average third-octave difference, dB (after the fit)
    width   how alike left and right are (1 = mono), recording and piano
It cannot say the piano SOUNDS right: a spectrum is not a listen. Send him the side-by-side file.
"""
import subprocess, sys, os, tempfile, warnings
import numpy as np, scipy.signal as sg, scipy.io.wavfile as wf
warnings.simplefilter("ignore")

HERE = os.path.dirname(os.path.abspath(__file__))
BANDS = [100, 180, 320, 560, 1000, 1800, 3200, 5600]          # the row's band centres (src/pianos.hpp)
THIRDS = [80 * 2 ** (i / 3) for i in range(20)]                # 80 Hz .. 6.4 kHz

def load(path):
    sr, x = wf.read(path)
    x = x.astype(np.float64) / (32768.0 if x.dtype == np.int16 else 1.0)
    if x.ndim == 1: x = np.stack([x, x], 1)
    return sr, x

def thirds(sr, x):
    """long-term level in each third-octave step, dB, the whole set moved so its power sum is 0 dB"""
    f, p = sg.welch(x.mean(1), sr, nperseg=16384)
    out = np.array([10 * np.log10(p[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-30) for c in THIRDS])
    return out - 10 * np.log10((10 ** (out / 10)).sum())

def render(notes, out, piano, row):
    cmd = [os.path.join(HERE, "render"), notes, out, "--piano", piano, "--pedal", "--tail", "0"]
    for k, v in row.items(): cmd += ["--row", f"{k}={v}"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr or r.stdout)
    return r.stdout.strip()

def main():
    a = sys.argv[1:]
    if len(a) < 2: sys.exit(__doc__)
    rec, notes = a[0], a[1]; piano = "ghost-town"; rounds = 8; check = False; fixed = {}; limit = 18.0
    i = 2
    while i < len(a):
        if a[i] == "--piano": piano = a[i + 1]; i += 2
        elif a[i] == "--rounds": rounds = int(a[i + 1]); i += 2
        elif a[i] == "--check": check = True; i += 1
        elif a[i] == "--limit": limit = float(a[i + 1]); i += 2
        elif a[i] == "--row": k, v = a[i + 1].split("="); fixed[k] = float(v); i += 2
        else: sys.exit("unknown option " + a[i])
    sr, ref = load(rec)
    want = thirds(sr, ref)
    tmp = os.path.join(tempfile.mkdtemp(prefix="frostpiano-fit-"), "try.wav")
    db = None if check else [0.0] * 8
    for rnd in range(1 if check else rounds + 1):
        row = dict(fixed)
        if db is not None: row.update({f"band{j}": round(db[j], 2) for j in range(8)})
        said = render(notes, tmp, piano, row)
        s2, got = load(tmp)
        n = min(len(ref) * s2 // sr, len(got)); got = got[:n]
        have = thirds(s2, got); diff = want - have
        print(f"round {rnd}: worst {np.abs(diff).max():.1f} dB, average {np.abs(diff).mean():.1f} dB" + ("" if db is None else "   bands " + " ".join(f"{d:+.1f}" for d in db)))
        if db is None or rnd == rounds: break
        for j, c in enumerate(BANDS):   # each band takes the difference of the third-octave steps nearest it
            w = np.array([max(0.0, 1 - abs(np.log2(t / c)) / 0.9) for t in THIRDS])
            db[j] = float(np.clip(db[j] + 0.7 * (diff * w).sum() / w.sum(), -limit, limit))
    print("\n third-octave Hz : " + " ".join(f"{t:6.0f}" for t in THIRDS))
    print(" recording dB    : " + " ".join(f"{v:6.1f}" for v in want))
    print(" piano dB        : " + " ".join(f"{v:6.1f}" for v in have))
    print(" difference dB   : " + " ".join(f"{v:6.1f}" for v in diff))
    cr = np.corrcoef(ref[:, 0], ref[:, 1])[0, 1]; cg = np.corrcoef(got[:, 0], got[:, 1])[0, 1]
    print(f"\n width (left/right alike, 1 = mono): recording {cr:.2f}, piano {cg:.2f}")
    print(" " + said)
    if db is not None:
        print("\n the row's band line for src/pianos.hpp:\n     {" + ", ".join("{%d, %.1ff, 1.2f}" % (c, d) for c, d in zip(BANDS, db)) + "},")
    ok = np.abs(diff).max() <= 6 and np.abs(diff).mean() <= 2.5 and abs(cr - cg) <= 0.2
    print("\n" + ("CLOSE: tone within 6 dB in every third-octave step and 2.5 dB on average, width within 0.2" if ok else "NOT CLOSE (tone over 6 dB somewhere or 2.5 dB on average, or width over 0.2 apart)"))
    sys.exit(0 if ok else 1)

main()
