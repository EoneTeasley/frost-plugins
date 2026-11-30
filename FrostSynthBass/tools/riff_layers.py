# The record's MAIN RIFF is two instruments: a bass guitar, and the synth under its long D. This asks how close his
# two plugins get to it together, and what each does alone: Frost Funk Bass (the bass guitar) and Frost Synth Bass (the
# synth), playing the riff's own notes, against the bass split out of the record over the same two bars.
#   riff_layers.py <record-bass.wav|flac> <riff-notes.csv> [--under 20.640,22.950] [--out dir] [--tune cents]
# --under: the starts of the notes the synth plays under (the first D of each bar: on the record only those two carry
# the lower oscillator's odd harmonics).
# The score is tools/riff_score.py's: note by note, third-octave bands 63 Hz to 1.3 kHz, one level match for the whole
# riff (0 = the same). Printed beside it: how far each note's own level is off, which is what the first version missed.
# The synth's level is set against the bass guitar WHILE THE SYNTH SOUNDS (0 = as loud as the bass guitar's same notes).
# Controls, printed and not asserted: the record's second bar against its first (the floor); the record against itself
# (0); the synth playing a fifth too high (far worse); the record with its two long Ds turned up 7 dB. THAT LAST ONE
# SCORES 2.7, UNDER THE FLOOR OF 3.3: the single number still cannot see one note too loud. Only the per-note level line
# printed beside each score can, so read that line before believing a score. A best that sits on the edge of what was
# tried is flagged, not accepted.
# Nothing is played. Renders go to --out (default: a temp folder) so the best can go on a reel.
import sys, os, subprocess, tempfile, itertools, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import riff_score as rs
HERE = os.path.dirname(os.path.abspath(__file__)); FUNK = os.path.join(HERE, '..', '..', 'FrostBass', 'tools', 'render'); SYNTH = os.path.join(HERE, 'render')
stem, notes = sys.argv[1], sys.argv[2]
opt = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
OUT = opt('--out', tempfile.mkdtemp()); TUNE = opt('--tune', 31.0); os.makedirs(OUT, exist_ok=True)
rows = rs.notes(notes); UNDER = [float(v) for v in opt('--under', '20.640,22.950').split(',')]
under_rows = [r for r in rows if any(abs(r[0] - u) < 0.005 for u in UNDER)]; assert len(under_rows) == len(UNDER), 'an --under start is not a note of the list'
A, B = rows[0][0] - 0.05, rows[-1][1] + 0.25
record = rs.clip(stem, A, B); REC = rs.cells(record, rows, A)

def write_notes(path, some):
    open(path, 'w').write('start_s,end_s,pitch_midi,velocity\n' + ''.join(f'{s:.4f},{e:.4f},{k},100\n' for s, e, k in some))
every = os.path.join(OUT, 'every.csv'); write_notes(every, rows)
under = os.path.join(OUT, 'under.csv'); write_notes(under, under_rows)

def render(tool, which, name, *args):
    p = os.path.join(OUT, name + '.wav')
    if not os.path.exists(p): subprocess.run([tool, which, p, *args], check=True, capture_output=True)
    return rs.clip(p, A, B)
def funk(sound): return render(FUNK, every, f'funk-{sound}', '--sound', sound)
def synth(which, cutoff, weight): return render(SYNTH, which, f'synth-{os.path.basename(which)[:-4]}-c{cutoff}-w{weight}', '--set', f'tune={TUNE}', '--set', f'cutoff={cutoff}', '--set', f'weight={weight}')
def fit(x): return np.pad(x, (0, max(0, len(record) - len(x))))[:len(record)]
def score(x): return rs.distance(REC, rs.cells(fit(x), rows, A))
def while_under(x): return np.sqrt(np.mean(np.concatenate([fit(x)[int((s - A) * rs.SR):int((e - A) * rs.SR)] for s, e, _ in under_rows]) ** 2))
names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
def levels(d): return ' '.join(f'{names[k % 12]}{v:+.0f}' for (_, _, k), v in zip(rows, d))

print(f'the riff, {A:.2f}-{B:.2f} s, {len(rows)} notes; note-by-note distance from the record\'s split-out bass, dB (0 = the same)')
# the floor: the second bar's notes against the first bar's notes of the same place in the bar (pickup, long D, A, C, D)
half = len(rows) // 2; first = [rows[i] for i in (0, 1, 3, 4, 5)]; second = rows[half + 1:] if len(rows) == 11 else rows[half:]
if len(first) == len(second) and [k for _, _, k in first] == [k for _, _, k in second]:
    print(f'  the record\'s second bar against its first, note for note: {rs.distance(rs.cells(record, first, A), rs.cells(record, second, A))[0]:.1f}')
s0, l0 = score(synth(every, 0, 0)); print(f'  Frost Synth Bass alone, Holy Ghost as it comes: {s0:.1f}   each note\'s level against the record\'s: {levels(l0)}')
# controls: what the measure says of the record itself, of the record with one kind of note too loud, and of wrong notes
loud = record.copy()
for s_, e_, _ in under_rows: loud[int((s_ - A) * rs.SR):int((e_ - A) * rs.SR)] *= 10 ** (7 / 20)
fifth = os.path.join(OUT, 'fifth-up.csv'); write_notes(fifth, [(s_, e_, k + 7) for s_, e_, k in rows])
print(f'  controls: the record against itself {score(record)[0]:.1f}; the record with its {len(under_rows)} long Ds turned up 7 dB {score(loud)[0]:.1f}; Frost Synth Bass playing the riff a fifth too high {score(synth(fifth, 0, 0))[0]:.1f}')
alone = []
for sound in ('changes', 'bare', 'played', 'playedclean', 'record', 'recordclean'):
    try: alone.append((score(funk(sound)), sound))
    except subprocess.CalledProcessError: pass
alone.sort(key=lambda t: t[0][0])
for (d, lv), sound in alone: print(f'  Frost Funk Bass alone, sound {sound}: {d:.1f}' + (f'   each note\'s level: {levels(lv)}' if sound == alone[0][1] else ''))
CUT, WEIGHT, LEVEL = (-2, -1.5, -1, -0.5, 0), (0, 0.5, 1), (-12, -9, -6, -3, 0, 3, 6)
results = []
for sound in [s for _, s in alone[:3]]:
    f = funk(sound)
    for c, w, rel in itertools.product(CUT, WEIGHT, LEVEL):
        s = synth(under, c, w); g = while_under(f) / (while_under(s) + 1e-12) * 10 ** (rel / 20)
        d, lv = score(fit(f) + g * fit(s)); results.append((d, sound, c, w, rel, g, lv))
results.sort(key=lambda t: t[0])
print(f'  the two together (the synth under the {len(under_rows)} long Ds only), the eight closest:')
for d, sound, c, w, rel, g, lv in results[:8]: print(f'    {d:4.1f}  Funk Bass {sound:11s} + Synth Bass Cutoff {c:+} octaves, Weight {w * 100:3.0f}%, the synth {rel:+d} dB against the bass guitar while it sounds')
d, sound, c, w, rel, g, lv = results[0]
edge = [n for n, v, grid in (('Cutoff', c, CUT), ('the synth\'s level', rel, LEVEL)) if v in (grid[0], grid[-1])]
print(f'  the closest pair: {d:.1f}   each note\'s level against the record\'s: {levels(lv)}' + (f'   ON THE EDGE of what was tried: {", ".join(edge)}' if edge else '   (inside what was tried, not on its edge)'))
f = funk(sound); s = synth(under, c, w)
sf.write(os.path.join(OUT, 'best-layers.wav'), fit(f) + g * fit(s), rs.SR, subtype='FLOAT'); sf.write(os.path.join(OUT, 'synth-alone.wav'), fit(synth(every, 0, 0)), rs.SR, subtype='FLOAT')
print(f'wrote {OUT}/best-layers.wav and synth-alone.wav (both start at {A:.3f} s of the record); in the pair the synth\'s own render is turned {20 * np.log10(g):+.1f} dB against Funk Bass at 0')
