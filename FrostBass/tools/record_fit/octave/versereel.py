# Verse 1 with the SINGING TAKEN OUT, our WHOLE MIDI (all three parts) in place of the record's bass. Every song clip,
# the record's too, is drums + "other" high-passed at 110 Hz (it carries some of the record's bass) + a bass, so the
# only thing that changes from clip to clip is the bass (a review found reel 13's first clip had "other" full range).
# Our bass matched to the record's bass stem by loudness; a limiter to the record clip's own ceiling; then the same
# basses on their own; spoken labels; offline, nothing played.
#   versereel.py <dir with stems/> <out.wav> "<label>|<dir with proj-{roots,secondary,main}.wav>|<octave dB>|<chords dB>" ...
#   WITH_OTHER=1 adds the record's "other" stem on its own after its bass (where the split put the chords' top notes)
#   (reel 13 was made with the first version of this file, which took the octave line and chords both down by 15 and 22)
import soundfile as sf, numpy as np, pyloudnorm as pyln, subprocess, tempfile, sys, os
from scipy.signal import resample_poly, butter, sosfiltfilt
T, out = sys.argv[1:3]; specs = [s.split('|') for s in sys.argv[3:]]; t0, t1 = 29.2, 52.7
sr = 48000; a, b = int(t0 * sr), int(t1 * sr); W = tempfile.mkdtemp(); M = pyln.Meter(sr)
def st(p):
    x, r = sf.read(p); x = x if x.ndim > 1 else np.stack([x, x], 1)
    x = resample_poly(x, 480, 441, axis=0) if r == 44100 else x
    return x[a:b]
stem = {k: st(f'{T}/stems/{k}.wav') for k in ('drums', 'other', 'bass')}
other = sosfiltfilt(butter(2, 110, 'high', fs=sr, output='sos'), stem['other'], axis=0)
record = stem['drums'] + other + stem['bass']; ceil = np.abs(record).max()
def limit(x):
    env = np.abs(x).max(1); gain = np.ones(len(x)); gc = 1.0; at = np.exp(-1 / (0.001 * sr)); rl = np.exp(-1 / (0.08 * sr))
    for i, e in enumerate(env):
        t = min(1.0, ceil / e) if e > 0 else 1.0
        gc = at * gc + (1 - at) * t if t < gc else rl * gc + (1 - rl) * t; gain[i] = gc
    return np.clip(x * gain[:, None], -ceil, ceil), 20 * np.log10(gain.min())
basses = []
for lab, d, o, m in specs:
    x = st(f'{d}/proj-roots.wav') + 10 ** (float(o) / 20) * st(f'{d}/proj-secondary.wav') + 10 ** (float(m) / 20) * st(f'{d}/proj-main.wav')
    basses.append((lab, x * 10 ** ((M.integrated_loudness(stem['bass']) - M.integrated_loudness(x)) / 20)))
clips = [('the record, singing taken out', record)]
for lab, x in basses:
    y, worst = limit(stem['drums'] + other + x); print(f'{lab}: limiter at most {worst:.1f} dB'); clips.append((f'the same, with {lab}', y))
nsong = len(clips)
clips += [("the record's bass on its own", stem['bass'])] + ([("everything else on the record but the drums, the singing and the bass, on its own", stem['other'])] if os.environ.get('WITH_OTHER') else []) + [(f'{lab}, on its own', x) for lab, x in basses]
target = M.integrated_loudness(record); f = int(0.4 * sr); seq = []
room = min(M.integrated_loudness(x) + (-1 - 20 * np.log10(np.abs(x).max())) for _, x in clips[nsong:]); solo = min(target, room)
print(f'song clips at {target:.1f} LUFS, bass-only clips at {solo:.1f} LUFS')
for i, (lab, x) in enumerate(clips):
    x = x * 10 ** (((target if i < nsong else solo) - M.integrated_loudness(x)) / 20)
    x[:int(0.08 * sr)] *= np.linspace(0, 1, int(0.08 * sr))[:, None]; x[-f:] *= np.linspace(1, 0, f)[:, None]
    subprocess.run(['say', '-o', f'{W}/l{i}.aiff', f'{i + 1}. {lab}'], check=True); l, lr = sf.read(f'{W}/l{i}.aiff'); l = l if l.ndim == 1 else l.mean(1)
    l = resample_poly(l, sr, lr); l = l / np.abs(l).max() * 10 ** (-12 / 20)
    seq += [np.stack([l, l], 1), np.zeros((int(0.5 * sr), 2)), x, np.zeros((sr, 2))]
    print(f'{i + 1} {lab}: peak {20 * np.log10(np.abs(x).max()):.1f} dBFS, {M.integrated_loudness(x):.1f} LUFS, starts {sum(len(s) for s in seq[:-2]) / sr:.1f} s')
y = np.concatenate(seq); pk = np.abs(y).max()
if pk > 10 ** (-1 / 20): y *= 10 ** (-1 / 20) / pk
sf.write(out, y, sr, subtype='FLOAT'); print(f'reel {len(y) / sr:.1f} s stereo, peak {20 * np.log10(np.abs(y).max()):.1f} dBFS, full scale {(np.abs(y) >= 1).sum()}')
