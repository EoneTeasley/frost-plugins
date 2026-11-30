# What each of the Clavinet's tabs does, to hear without FL: made offline and NEVER played. A spoken label, the opening's
# first two bars (0-5.4 s of the record's keys, the held note list) on the Maybe Your Baby Clavinet as it comes, then
# with each tab flipped in turn, then the mute slider halfway, then as it comes again. Each clip keeps its own loudness
# against the first (the tabs' point is a change of tone AND level, so nothing is evened out); the labels sit at the
# first clip's loudness. Prints each clip's loudness against the first, and the reel's peak and loudness.
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python tools/clav_tabs_reel.py <out.wav>
#   afconvert -f m4af -d aac -b 256000 <out.wav> "<name>.m4a"
import sys, os, subprocess, tempfile, numpy as np, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); T = tempfile.mkdtemp(); SR = 48000
NOTES = f'{ROOT}/reference/maybe-your-baby/keys-intro-0-21s.notes.csv'
rows = [l for l in open(NOTES).read().splitlines()[1:] if float(l.split(',')[0]) < 5.4]
open(f'{T}/n.csv', 'w').write('start_s,end_s,key,velocity\n' + '\n'.join(rows) + '\n')
meter = pyln.Meter(SR)
def render(*knobs):
    args = [f'{HERE}/render', f'{T}/n.csv', f'{T}/c.wav', '--piano', 'maybe-your-baby-clav', '--sr', str(SR), '--tail', '0.8']
    for k in knobs: args += ['--knob', k]
    subprocess.run(args, check=True, capture_output=True); x, sr = sf.read(f'{T}/c.wav', always_2d=True); assert sr == SR; return x
def fade(x): n = int(0.02 * SR); r = np.linspace(0, 1, n)[:, None]; x = x.copy(); x[:n] *= r; x[-n:] *= r[::-1]; return x
def say(text):
    subprocess.run(['say', '-o', f'{T}/l.aiff', text], check=True); l, lr = sf.read(f'{T}/l.aiff'); l = l.mean(axis=1) if l.ndim > 1 else l
    return np.repeat(resample_poly(l, SR, lr)[:, None], 2, axis=1)
clips = [('The Clavinet as it comes: Brilliant and Medium down, both pickups.', []),
         ('Brilliant tab flipped up: less top.', ['clavBrilliant=1']),
         ('Treble tab flipped down: more upper middle.', ['clavTreble=1']),
         ('Medium tab flipped up: the middle taken away.', ['clavMedium=1']),
         ('Soft tab flipped down: more bottom.', ['clavSoft=1']),
         ('A B tab flipped: the pickups out of phase.', ['clavAB=1']),
         ('C D tab flipped: one pickup alone.', ['clavCD=1']),
         ('The mute slider halfway.', ['clavMute=0.5']),
         ('As it comes, again.', [])]
gain = None; first = None; parts = []; gap = np.zeros((int(0.5 * SR), 2))
for label, knobs in clips:
    x = render(*knobs)
    if gain is None: first = meter.integrated_loudness(x); gain = 10 ** ((-20 - first) / 20)   # the first clip at -20 LUFS
    y = fade(x * gain); l = say(label); l = l * 10 ** ((-20 - meter.integrated_loudness(l)) / 20)
    print(f'{label:62s} {meter.integrated_loudness(x) - first:+5.1f} dB against as it comes')
    parts += [l, gap, y, np.zeros((SR, 2))]
reel = np.concatenate(parts); peak = 20 * np.log10(np.abs(reel).max())
if peak > -1: reel *= 10 ** ((-1 - peak) / 20); peak = -1.0
sf.write(sys.argv[1], reel, SR, subtype='PCM_24')
print(f'reel: {len(reel) / SR:.1f} s, peak {peak:.1f} dBFS, samples at full scale {int((np.abs(reel) >= 0.999).sum())}, loudness {meter.integrated_loudness(reel):.1f} LUFS')
