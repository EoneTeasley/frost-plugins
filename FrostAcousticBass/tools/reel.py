# The listening reel: the record's bass solo, then each sound playing the same notes (tools/render, late=0), then the record
# again, each with a spoken label (macOS `say`). Every take is set to the record's loudness (BS.1770 LUFS, tools/loud.py),
# so the comparison is of sound, not level; the labels sit 6 LU under. Nothing here plays anything.
#   reel.py <out.wav> <record.wav> <record label> [<take label> <take.wav>]... <record-again label>
import os, sys, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from loud import lufs
out, rec, *rest = sys.argv[1:]
def mono(p):
    x, sr = sf.read(p, always_2d=True); assert sr == 48000, (p, sr); return x.mean(axis=1).astype(np.float64)
def rms(x): return float(np.sqrt(np.mean(x ** 2)))
r = mono(rec); target = lufs(r, 48000)
def at(x, lu): return x * 10 ** ((lu - lufs(x, 48000)) / 20)
def fade(x, ms=8):
    n = int(48 * ms); w = np.ones(len(x)); w[:n] = np.linspace(0, 1, n); w[-n:] = np.linspace(1, 0, n); return x * w
gap = np.zeros(int(0.7 * 48000)); parts = []
def label(p): return at(mono(p), target - 6)
first, last, mid = rest[0], rest[-1], rest[1:-1]
assert len(mid) % 2 == 0, 'takes come as <label> <take> pairs'
parts += [label(first), gap, fade(r), gap]
for lab, take in zip(mid[0::2], mid[1::2]):
    t = mono(take); t = t[:len(r) + 48000]; parts += [label(lab), gap, fade(at(t, target)), gap]
parts += [label(last), gap, fade(r)]
names = iter(rest); t0 = 0.0
for part in parts:
    if len(part) > 2 * len(gap) or np.any(part):
        if np.any(part): print(f'  {t0:6.1f} s  {len(part) / 48000:5.1f} s long  {lufs(part, 48000):6.1f} LUFS  peak {20 * np.log10(np.max(np.abs(part))):6.2f} dBFS (before the ceiling)')
    t0 += len(part) / 48000
y = np.concatenate(parts); peak = float(np.max(np.abs(y)))
if peak > 0.89: y *= 0.89 / peak   # -1 dBFS ceiling, by gain only
sf.write(out, np.stack([y, y], 1).astype(np.float32), 48000, subtype='FLOAT')
print(f'{out}: {len(y) / 48000:.1f} s, record {target:.1f} LUFS before the ceiling, peak {20 * np.log10(np.max(np.abs(y))):.2f} dBFS')
