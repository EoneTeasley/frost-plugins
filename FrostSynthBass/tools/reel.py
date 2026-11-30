# A listening reel, made offline and never played aloud: a spoken label, half a second, the clip, a second of quiet, the
# next. Each clip is brought to the first clip's loudness unless it says "keep" (a clip mixed on purpose keeps its level).
#   reel.py <out.wav> "label|file@from-to[+file@from-to ...][|keep]" ...
#   a file may carry a gain: file@from-to*-3.5 (dB). Files in one clip are summed (the record's drums + the synth).
# Labels are spoken into files by macOS `say`. Prints each clip's gain, and the reel's peak, true peak, samples at full
# scale and loudness. Turn the .wav into an .m4a with:  afconvert -f m4af -d aac -b 192000 reel.wav reel.m4a
import sys, subprocess, tempfile, numpy as np, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
out = sys.argv[1]; SR = 48000; T = tempfile.mkdtemp(); meter = pyln.Meter(SR)
# every loudness here is of the STEREO file this writes (the same signal on both sides), as FL's meter and any other reads
# it: BS.1770 adds the two channels, 3.01 dB over the mono sum (the first three reels were reported 3 dB low by that)
lufs = lambda x: meter.integrated_loudness(np.stack([x, x], 1))
REEL = -19.0   # his reels' loudness (FrostMilano docs: about -19 LUFS), true peak under -1 dB
def piece(spec):
    gain = 0.0
    if '*' in spec: spec, g = spec.rsplit('*', 1); gain = float(g)
    path, span = spec.rsplit('@', 1); a, b = [float(v) for v in span.split('-')]
    r = sf.info(path).samplerate; x, _ = sf.read(path, start=int(a * r), stop=int(b * r)); x = x.mean(axis=1) if x.ndim > 1 else x
    if r != SR: x = resample_poly(x, SR, r)
    return x * 10 ** (gain / 20)
parts = []; target = None; fade = int(0.012 * SR)
for i, arg in enumerate(sys.argv[2:]):
    bits = arg.split('|'); label, files, keep = bits[0], bits[1], len(bits) > 2 and bits[2] == 'keep'
    ps = [piece(f) for f in files.split('+')]; n = min(len(p) for p in ps); x = sum(p[:n] for p in ps)
    loud = lufs(x); target = loud if target is None else target; g = 1.0 if keep else 10 ** ((target - loud) / 20); x = x * g
    x[:fade] *= np.linspace(0, 1, fade); x[-fade:] *= np.linspace(1, 0, fade)
    subprocess.run(['say', '-o', f'{T}/label{i}.aiff', label], check=True); l, lr = sf.read(f'{T}/label{i}.aiff'); l = l.mean(axis=1) if l.ndim > 1 else l
    l = resample_poly(l, SR, lr) if lr != SR else l
    # a label is as LOUD as the clips (by loudness, not by peak: set by peak they read 4-10 dB under the clips, and he turned
    # up for a label and the clip jumped); held to a peak of -1 dB against the clips' own scale
    l = l * 10 ** ((target - lufs(np.concatenate([l, np.zeros(SR)]))) / 20); l = l * min(1.0, 10 ** (-1 / 20) / np.abs(l).max())
    parts += [l, np.zeros(SR // 2), x, np.zeros(SR)]
    print(f'{i + 1}. {label!r}: {len(x) / SR:.1f} s, gain {20 * np.log10(g):+.1f} dB, loudness {lufs(x):.1f} LUFS, peak {20 * np.log10(np.abs(x).max() + 1e-12):.1f} dBFS')
y = np.concatenate(parts); y *= 10 ** ((REEL - lufs(y)) / 20); top = np.abs(resample_poly(y, 4, 1)).max()
if top > 10 ** (-1.5 / 20): y *= 10 ** (-1.5 / 20) / top   # (-1.5 here, so the m4a made from it stays under -1 dB true peak; it wins over REEL)
sf.write(out, np.stack([y, y], 1), SR, subtype='PCM_24')
labels = [lufs(np.concatenate([p, np.zeros(SR)])) for p in parts[0::4]]; clips = [lufs(p) for p in parts[2::4]]
print(f'labels {min(labels):.1f} to {max(labels):.1f} LUFS, clips {min(clips):.1f} to {max(clips):.1f} LUFS (before the reel is set to its loudness as one)')
print(f'reel: {len(y) / SR:.1f} s, peak {20 * np.log10(np.abs(y).max()):.1f} dBFS, true peak {20 * np.log10(np.abs(resample_poly(y, 4, 1)).max()):.1f} dBTP, samples at full scale {int((np.abs(y) >= 0.9999).sum())}, loudness {lufs(y):.1f} LUFS')
