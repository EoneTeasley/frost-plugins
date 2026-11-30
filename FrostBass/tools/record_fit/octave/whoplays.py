# WHICH INSTRUMENT ON THE RECORD PLAYS EACH OF OUR PARTS (his ask, 2026-11-25: "i was talking about the whole song the
# other parts of the bass and the chords ... that low bass is playing the other part you separated out in mid form and
# then i think maybe it is even playing the high part or that may be a guitar").
# For every note of each of our three parts, in each of the song's four split-out stems and in the whole song: how much
# its OWN pitch stands above the pitches a semitone either side, 30-170 ms after the strike ("salience", dB). A pitch an
# instrument really plays stands well above its neighbours. CONTROL: the same note moved one semitone up (the right time,
# the wrong pitch) must read near zero; a stem that reads the same for the true and the wrong pitch does not play it.
# And our own render of the part (proj-*.wav) as a positive control: it certainly plays every note.
#   whoplays.py <dir with proj-*.wav> <dir with song.wav and stems/>
import soundfile as sf, numpy as np, csv, sys
from scipy.signal import resample_poly
S, T = sys.argv[1:3]; sr = 48000; N = '~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x, r = sf.read(p); x = x.mean(1) if x.ndim > 1 else x
    return resample_poly(x, 480, 441) if r == 44100 else x
src = {'bass stem': mono(f'{T}/stems/bass.wav'), 'other stem': mono(f'{T}/stems/other.wav'),
       'vocals stem': mono(f'{T}/stems/vocals.wav'), 'drums stem': mono(f'{T}/stems/drums.wav'), 'whole song': mono(f'{T}/song.wav')}
parts = {'roots': 'roots', 'secondary': 'octave line', 'main': 'main part (chords)'}
hz = lambda k: 440 * 2 ** ((k - 69) / 12)
def tone(x, f, a, b):
    seg = x[int(a * sr):int(b * sr)]; n = len(seg)
    if n < 64: return 1e-12
    w = np.hanning(n); t = np.arange(n) / sr
    return np.abs((seg * w * np.exp(-2j * np.pi * f * t)).sum()) / w.sum() + 1e-12
def sal(x, k, a, b):   # the note (its harmonics 2-6, where a semitone is wide enough to resolve) against the semitones beside it
    # (2026-11-25: read on the fundamental alone, in 140 ms, a low note could not be told from its neighbour: 40 Hz and
    # its semitone are 2.4 Hz apart, so our own render, which plays every note, read the same as the control)
    w0, w1 = a + 0.03, a + 0.03 + max(0.1, min(b - a - 0.03, 0.3))
    e = lambda kk: sum(tone(x, h * hz(kk), w0, w1) ** 2 for h in range(2, 7))
    return 10 * np.log10(e(k) / np.sqrt(e(k - 1) * e(k + 1)))
notes = {p: [(float(r['start_time_s']), float(r['end_time_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(f'{N}/whole-song-{p}.csv'))] for p in parts}
allnotes = [(a, b, k, p) for p, ns in notes.items() for a, b, k in ns]
print('salience of each part\'s own pitch (dB over the semitones beside it; median over its notes) | control: the same notes a semitone up')
print('%-20s %6s' % ('part', 'notes') + ''.join('%22s' % s for s in ['ours (must be high)'] + list(src)))
for p, name in parts.items():
    ours = mono(f'{S}/proj-{p}.wav')
    # only notes where no note of ANY part (ours) sits a semitone either side or on the control pitch, so the control is clean
    use = [(a, b, k) for a, b, k in notes[p] if b - a >= 0.12 and not any(oa < min(b, a + 0.17) and ob > a + 0.03 and ok - k in (-1, 1, 2) for oa, ob, ok, _ in allnotes)]
    row = [np.median([sal(ours, k, a, b) for a, b, k in use])] + [np.median([sal(x, k, a, b) for a, b, k in use]) for x in src.values()]
    ctl = [np.median([sal(ours, k + 1, a, b) for a, b, k in use])] + [np.median([sal(x, k + 1, a, b) for a, b, k in use]) for x in src.values()]
    print('%-20s %6d' % (name, len(use)) + ''.join('%14.1f (%+5.1f)' % (v, c) for v, c in zip(row, ctl)))
# the same, the main part by register: a guitar (standard tuning) cannot play below E2 (key 40); a six-string bass can
print('\nmain part (chords) by register: own pitch (control a semitone up)')
for lo, hi, lab in ((0, 40, 'below E2: no guitar can'), (40, 52, 'E2-B2'), (52, 64, 'C3-B3'), (64, 90, 'C4 and up')):
    use = [(a, b, k) for a, b, k in notes['main'] if lo <= k < hi and b - a >= 0.12 and not any(oa < min(b, a + 0.17) and ob > a + 0.03 and ok - k in (-1, 1, 2) for oa, ob, ok, _ in allnotes)]
    if len(use) < 5: print(f'  keys {lo}-{hi-1} ({lab}): {len(use)} notes, too few'); continue
    print(f'  keys {lo}-{hi-1} ({lab}), {len(use)} notes: ' + ', '.join(f'{s} {np.median([sal(x,k,a,b) for a,b,k in use]):+.1f} ({np.median([sal(x,k+1,a,b) for a,b,k in use]):+.1f})' for s, x in src.items() if s in ('bass stem', 'other stem', 'whole song')))
# WHERE IN THE STEREO each part's pitches sit, per stem: left against right on the same harmonics (dB, + = left), the
# median over notes, and how widely notes spread. The record's bass sits in the middle; a part that sits off-centre, or
# moves notes from side to side, is another instrument (a guitar or keys), whatever stem the split put it in.
def stereo(p):
    x, r = sf.read(p); return resample_poly(x, 480, 441, axis=0) if r == 44100 else x
def lr(x, k, a, b):
    w0, w1 = a + 0.03, a + 0.03 + max(0.1, min(b - a - 0.03, 0.3))
    e = lambda ch: sum(tone(ch, h * hz(k), w0, w1) ** 2 for h in range(1, 7))
    return 10 * np.log10(e(x[:, 0]) / e(x[:, 1]))
sx = {s: stereo(f'{T}/stems/{s}.wav') for s in ('bass', 'other')} | {'whole song': stereo(f'{T}/song.wav')}
print('\nleft against right at each part\'s pitches (dB, + = left; median, and the middle half of notes)')
groups = [('roots', notes['roots']), ('octave line', notes['secondary'])] + [(f'chords {lab}', [n for n in notes['main'] if lo <= n[2] < hi]) for lo, hi, lab in ((0, 40, 'below E2'), (40, 52, 'E2-B2'), (52, 64, 'C3-B3'))]
for lab, ns in groups:
    ns = [n for n in ns if n[1] - n[0] >= 0.12]
    out = []
    for s, x in sx.items():
        v = np.array([lr(x, k, a, b) for a, b, k in ns]); out.append(f'{s} {np.median(v):+.1f} ({np.percentile(v,25):+.1f}..{np.percentile(v,75):+.1f})')
    print(f'  {lab:18s} {len(ns):4d} notes: ' + ', '.join(out))
