# The Maybe Your Baby listening reel, made offline and NEVER played: a spoken label, half a second, the clip, a second
# of quiet, the next. The record, the record's keys as the machine split them out, the plugin alone on the same notes,
# the plugin in the record's place (under its drums, bass and voice as the machine split them), the record again; then
# the same for the first verse. The plugin's clip is made as loud as the split-out keys of the same seconds, so the mix
# has it where the record has its own; every clip heard alone is brought to the first clip's loudness; a label is as
# loud as the clips (by loudness, not by peak). Prints each part's loudness and the reel's peak.
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python tools/clav_reel.py <out.wav>
#   afconvert -f m4af -d aac -b 256000 <out.wav> "<name>.m4a"
import sys, os, subprocess, tempfile, numpy as np, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); import clav_match as cm
R = f'{HERE}/../reference/maybe-your-baby'; SR = 44100; meter = pyln.Meter(SR); T = tempfile.mkdtemp()
def cut(name, a, b): x, sr = sf.read(f'{R}/{name}', start=int(a * SR), stop=int(b * SR), always_2d=True); assert sr == SR; return x
def lufs(x): return meter.integrated_loudness(x)
def to(x, target): return x * 10 ** ((target - lufs(x)) / 20)
def fade(x): n = int(0.02 * SR); r = np.linspace(0, 1, n)[:, None]; x = x.copy(); x[:n] *= r; x[-n:] *= r[::-1]; return x
def plugin(notes, a, b):
    y, sr2 = cm.render(f'{R}/{notes}', 0.0); y = resample_poly(y, 147, 160, axis=0) if sr2 == 48000 else y
    y = y[int(a * SR):int(b * SR)]; return np.vstack([y, np.zeros((max(0, int((b - a) * SR) - len(y)), 2))])
parts = []; target = None; rows = []
def say(text):
    subprocess.run(['say', '-o', f'{T}/l.aiff', text], check=True); l, lr = sf.read(f'{T}/l.aiff'); l = l.mean(axis=1) if l.ndim > 1 else l
    l = resample_poly(l, SR, lr); l = np.stack([l, l], axis=1)
    l = l * 10 ** ((target - lufs(np.vstack([l, np.zeros((SR, 2))]))) / 20); return l * min(1.0, 10 ** (-1 / 20) / np.abs(l).max())
def add(label, x, keep=False):
    global target
    if target is None: target = lufs(x)
    x = fade(x if keep else to(x, target)); l = say(label)
    parts.extend([l, np.zeros((SR // 2, 2)), x, np.zeros((SR, 2))])
    rows.append((label, lufs(np.vstack([l, np.zeros((SR, 2))])), lufs(x), 20 * np.log10(np.abs(x).max())))
for name, notes, a, b in (('the opening', 'keys-intro-0-21s.notes.csv', 0.0, 11.2), ('the first verse', 'keys-verse-21-43s.notes.csv', 21.6, 33.0)):
    rec = cut('record-0-66s.flac', a, b); keys = cut('record-keys-stem-0-66s.flac', a, b); rest = cut('record-drums-bass-voice-stems-0-66s.flac', a, b)
    ours = to(plugin(notes, a, b), lufs(keys))                       # as loud as the record's own keys in these seconds
    add(f'The record, {name}.', rec)
    add('The record\'s keys, split out by machine.', keys)
    add('Frost Piano, the Maybe Your Baby clavinet, playing the same notes, alone.', ours)
    add('Frost Piano in the record\'s place, under the record\'s drums, bass and voice.', (rest + ours) * 10 ** ((target - lufs(rec)) / 20), keep=True)
    add('The record again.', rec)
y = np.vstack(parts); sf.write(sys.argv[1], y, SR, subtype='PCM_24')
for label, ll, cl, pk in rows: print(f'{label!r}: label {ll:.1f} LUFS, clip {cl:.1f} LUFS, clip peak {pk:.1f} dBFS')
print(f'reel: {len(y) / SR:.1f} s, peak {20 * np.log10(np.abs(y).max()):.1f} dBFS, true peak {20 * np.log10(np.abs(resample_poly(y, 4, 1, axis=0)).max()):.1f} dBTP, samples at full scale {int((np.abs(y) >= 0.9999).sum())}, loudness {lufs(y):.1f} LUFS')
