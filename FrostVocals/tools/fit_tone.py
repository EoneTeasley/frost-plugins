#!/usr/bin/env python3
"""Fit FILTER's three bells (BOOM, BOX, HONK) to close a measured gap: target third-octave curve (the narrator) minus
the curve of a render with the bells flat. RBJ peaking bells (Frost EQ's kBell design), each band's power response
averaged across the band, levels re the mean of 200 Hz-5 kHz like measure_voice.py.
usage: tools/py.sh tools/fit_tone.py <target.json> <flat-render.json>"""
import sys, json, numpy as np
from scipy.optimize import least_squares
BANDS = [63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000]
QS = {"boom": 0.9, "box": 1.6, "honk": 1.2}; SR = 48000
def bell(f, f0, q, g):
    A = 10 ** (g / 40); w0 = 2 * np.pi * f0 / SR; al = np.sin(w0) / (2 * q)
    b = np.array([1 + al * A, -2 * np.cos(w0), 1 - al * A]); a = np.array([1 + al / A, -2 * np.cos(w0), 1 - al / A])
    z = np.exp(-1j * 2 * np.pi * f / SR)
    return np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)) ** 2
def curve(p):
    out = []
    for c in BANDS:
        f = np.geomspace(c / 2 ** (1 / 6), c * 2 ** (1 / 6), 24)
        h = bell(f, p[1], QS["boom"], p[0]) * bell(f, p[3], QS["box"], p[2]) * bell(f, p[5], QS["honk"], p[4])
        out.append(10 * np.log10(np.mean(h)))
    out = np.array(out); ref = np.mean([out[i] for i, b in enumerate(BANDS) if 200 <= b <= 5000]); return out - ref
t, b = (json.load(open(p))["third_octave_db"] for p in sys.argv[1:3])
raw = np.array([t[str(x)] - b[str(x)] for x in BANDS]); gap = np.convolve(np.r_[raw[0], raw, raw[-1]], [1/3, 1/3, 1/3], "valid"); w = np.array([1.0 if 100 <= x <= 5000 else 0.3 for x in BANDS])
def res(p): return np.r_[(curve(p) - gap) * w, 0.12 * np.array([p[0], p[2], p[4]])]
best = None
for f1 in (150, 200, 250):
    for f3 in (1100, 1400, 1800):
        r = least_squares(res, [3, f1, -2, 400, -3, f3], bounds=([-9, 80, -9, 250, -9, 700], [9, 300, 9, 700, 9, 3000]))
        if best is None or r.cost < best.cost: best = r
p = best.x; left = curve(p) - gap
print("gap, smoothed over 2/3 octave (narrator - flat render):", " ".join(f"{x}:{g:+.1f}" for x, g in zip(BANDS, gap)))
print(f"BOOM {p[0]:+.1f} dB at {p[1]:.0f} Hz | BOX {p[2]:+.1f} dB at {p[3]:.0f} Hz | HONK {p[4]:+.1f} dB at {p[5]:.0f} Hz")
print(f"predicted left over, 100 Hz-5 kHz: rms {np.sqrt(np.mean(left[2:]**2)):.2f} dB (before {np.sqrt(np.mean(gap[2:]**2)):.2f}), worst {np.max(np.abs(left[2:])):.1f}")
print("left:", " ".join(f"{x}:{g:+.1f}" for x, g in zip(BANDS, left)))
