# PANIC!!! (Paris Texas), the intro synth: the riff's notes and the one measure every tool here uses.
# THE RIFF (read from the record's first 8 s, where the synth plays alone; panic_steps.py and peaks.py):
#   120 BPM exactly, eight eighth-notes a bar, the bar 2.000 s long, played joined-up (no gap, no dip between notes).
#   Low oscillator on D1 Eb1 F1 D1 Eb1 F1 G1 D1, a second one an octave over it (so the KEYS are D2 Eb2 F2 D2 Eb2 F2 G2 D2).
#   Three steps are off the grid, the same in every bar: step 2 is 30 ms late, step 5 is 30 ms early, step 7 is 53 ms early.
import numpy as np
BAR = 2.0; STEP = 0.25
OFF = [0.0, 0.030, 0.0, 0.0, -0.030, 0.0, -0.053, 0.0]          # seconds off the grid, by step
KEYS = [38, 39, 41, 38, 39, 41, 43, 38]                          # the keys played (the low oscillator sounds an octave under)
T0 = 0.152                                                       # where the record's first note starts, s
# (was 0.142 until the first review: the record is digital silence until 0.149 s and up by 0.153, and on panic_steps.py
#  a render whose notes start exactly on T0 read 6.7-14.6 ms, median 9.8, ahead of the record step for step)

def riff(t0, bars, first=0):
    """(start, end, key) of every note of bars first..first+bars-1; a note ends where the next starts"""
    st = [t0 + (b * 8 + i) * STEP + OFF[i] for b in range(first, first + bars + 1) for i in range(8)]
    return [(st[n], st[n + 1], KEYS[n % 8]) for n in range(bars * 8)]

def hz(key, cents=0.0): return 440.0 * 2 ** ((key - 69) / 12) * 2 ** (cents / 1200)

HARM = 24                                                        # the low oscillator's first 24 harmonics, one by one
EDGES = [25, 33, 41, 52, 65, 82, 103, 130, 164, 206, 259]        # above them, bands of harmonics (to about 9.5 kHz on D1)
FRAMES = 17; HOP = 0.010; FIRST = 0.005                          # 17 looks at a note, 10 ms apart, each one turn of the low oscillator long

def table(x, sr, notes, cents=0.0, steps=8):
    """the measure: for each of the riff's 8 steps, the power of each harmonic of the low oscillator (and of the bands
    above) in 17 looks through the note, each look exactly one turn of the low oscillator long, so every harmonic falls
    on its own bin and single pulses do not flicker. Power is averaged over every bar's play of that step.
    Returns dB, shape (steps, FRAMES, HARM + bands)."""
    nb = len(EDGES) - 1; P = np.zeros((steps, FRAMES, HARM + nb)); N = np.zeros(steps)
    for n, (s, e, key) in enumerate(notes):
        f0 = hz(key - 12, cents); L = int(round(sr / f0)); i = n % steps; ok = True; rows = []
        for j in range(FRAMES):
            a = int(round((s + FIRST + j * HOP) * sr))
            if a < 0 or a + L > len(x): ok = False; break
            X = np.abs(np.fft.rfft(x[a:a + L])) ** 2 / (L * L) * 4
            top = len(X) - 1
            row = [X[k] if k <= top else 0.0 for k in range(1, HARM + 1)] + [X[min(lo, top):min(hi, top + 1)].sum() for lo, hi in zip(EDGES[:-1], EDGES[1:])]
            rows.append(row)
        if ok: P[i] += np.array(rows); N[i] += 1
    return 10 * np.log10(P / np.maximum(1, N)[:, None, None] + 1e-16)

def distance(T, H, reach=45.0, detail=False):
    """how far table H is from the record's table T, in dB: one overall level change is allowed, then the root mean
    square difference cell by cell, the record's loud cells counting most (a cell 45 dB under its loudest counts nothing)"""
    w = np.clip((T - T.max() + reach) / 30.0, 0, 1); off = np.sum((T - H) * w) / np.sum(w); d = H + off - T
    total = float(np.sqrt(np.sum(w * d * d) / np.sum(w)))
    return (total, d, w) if detail else total

def read_mono(path):
    import soundfile as sf
    x, sr = sf.read(path); return (x.mean(axis=1) if x.ndim > 1 else x), sr

BANDS = ((160, 400), (400, 1000), (1000, 2500), (2500, 6000), (6000, 12000)); LOOKS = [0.005 + 0.02 * j for j in range(13)]
def bands(x, sr, notes, steps=8):
    """the second measure, for the top end the table cannot reach: how much of the tone is in each of five bands, in dB
    against the note's own low end (30-160 Hz), in 13 looks 20 ms apart (5..245 ms), each one turn of the low
    oscillator long; a look is only taken where the note is still sounding (most notes end before 245 ms).
    Power is averaged over every bar's play of a step. Returns (dB, valid) of shape (steps, 13, 5)."""
    P = np.zeros((steps, len(LOOKS), len(BANDS))); Lw = np.zeros((steps, len(LOOKS))); N = np.zeros((steps, len(LOOKS)))
    for n, (s, e, key) in enumerate(notes):
        f0 = hz(key - 12); L = int(round(sr / f0)); i = n % steps; f = np.arange(L // 2 + 1) * sr / L
        for j, t in enumerate(LOOKS):
            a = int(round((s + t) * sr))
            if s + t + L / sr > e + 0.004 or a + L > len(x): continue
            X = np.abs(np.fft.rfft(x[a:a + L])) ** 2
            P[i, j] += [X[(f >= lo) & (f < hi)].sum() for lo, hi in BANDS]; Lw[i, j] += X[(f > 30) & (f < 160)].sum(); N[i, j] += 1
    ok = N > 0
    return 10 * np.log10((P + 1e-30) / (Lw[:, :, None] + 1e-30)), ok
def band_distance(TB, HB, detail=False):
    (T, okT), (H, okH) = TB, HB; ok = okT & okH; d = (H - T)[ok]
    return (float(np.sqrt(np.mean(d * d))), np.where(ok[:, :, None], H - T, np.nan)) if detail else float(np.sqrt(np.mean(d * d)))
