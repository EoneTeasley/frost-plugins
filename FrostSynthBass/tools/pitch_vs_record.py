# Does the synth, playing a note list, MOVE as the record's bass moves? The list is rendered (tools/render, nothing
# aloud), both the render and the record's bass are followed by the same pitch reader (tools/slide_notes.py track),
# and the two lines are compared every 6 ms:
#   sounding   how much of the time both sound or both are silent
#   on pitch   of the time both sound, how much the synth is within HALF a key of the record (a key off is a wrong note)
#   apart      the median distance in keys while both sound (and the 90th percentile: the slides)
# --control moves the list 0.33 s late (half a beat) and, separately, up one key: both must read clearly worse.
#   pitch_vs_record.py <record-bass.wav> <notes.csv> [--tune 30] [--sound id] [--row "a=b,..."] [--set knob=v ...]
#                      [--shift 12] [--png out.png [--xlim a:b]] [--window a:b ...] [--control] [--keep render.wav]
import sys, os, csv, subprocess, tempfile, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import slide_notes as sn
HERE = os.path.dirname(os.path.abspath(__file__)); rec, notes = sys.argv[1], sys.argv[2]
opt = lambda k, d: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
tune, shift = float(opt('--tune', 30)), int(opt('--shift', 12))
rows = [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi']), int(r['velocity'])) for r in csv.DictReader(open(notes))]
a, b = max(0, rows[0][0] - 0.2), max(r[1] for r in rows) + 0.3; T = tempfile.mkdtemp()
tr, kr, dr = sn.track(rec, a, b); kr = kr - tune / 100 + shift

def run(rows, tag):
    csvp = f'{T}/{tag}.csv'; wav = opt('--keep', f'{T}/{tag}.wav') if tag == 'list' else f'{T}/{tag}.wav'
    open(csvp, 'w').write('start_s,end_s,pitch_midi,velocity\n' + ''.join(f'{s:.4f},{e:.4f},{k},{v}\n' for s, e, k, v in rows))
    cmd = [os.environ.get('FIT_RENDER', f'{HERE}/render'), csvp, wav, '--tail', '0.5', '--set', f'tune={tune}']   # the synth tuned as the record is
    for flag in ('--sound', '--row'):
        if flag in sys.argv: cmd += [flag, opt(flag, '')]
    for i, v in enumerate(sys.argv):
        if v == '--set': cmd += ['--set', sys.argv[i + 1]]
    subprocess.run(cmd, check=True, capture_output=True)
    # (both lines in KEYS AS PLAYED: the record's low tone and the synth's lower oscillator are an octave under the key)
    ts, ks, ds = sn.track(wav, a, b); n = min(len(tr), len(ts)); R, S = kr[:n], ks[:n] - tune / 100 + shift
    r_on, s_on = ~np.isnan(R), ~np.isnan(S); both = r_on & s_on
    d = np.abs(S[both] - R[both]); d = np.minimum(d, np.abs(d - 12))   # an octave slip of the reader is not a wrong note
    return {'sounding': float(np.mean(r_on == s_on)), 'on': float(np.mean(d <= 0.5)), 'apart': float(np.median(d)), 'p90': float(np.percentile(d, 90)), 't': tr[:n], 'R': R, 'S': S}

m = run(rows, 'list')
say = lambda name, m: print(f'{name:<28} sounding together {m["sounding"] * 100:3.0f}%   on pitch {m["on"] * 100:3.0f}%   apart {m["apart"]:.2f} keys (90th percentile {m["p90"]:.2f})')
say('the list', m)
for i, v in enumerate(sys.argv):   # --window a:b  the same scores for that stretch alone (a swoop, a bar)
    if v == '--window':
        a0, b0 = (float(x) for x in sys.argv[i + 1].split(':')); w = (m['t'] >= a0) & (m['t'] < b0); R, S = m['R'][w], m['S'][w]
        both = ~np.isnan(R) & ~np.isnan(S); d = np.abs(S[both] - R[both]); d = np.minimum(d, np.abs(d - 12))
        print(f'  {a0:6.2f}-{b0:<6.2f} s  on pitch {np.mean(d <= 0.5) * 100:3.0f}%   within a key {np.mean(d <= 1) * 100:3.0f}%   apart {np.median(d) if len(d) else 0:.2f} keys   ({int(both.sum())} readings)')
if '--control' in sys.argv:
    late = run([(s + 0.33, e + 0.33, k, v) for s, e, k, v in rows], 'late'); up = run([(s, e, k + 1, v) for s, e, k, v in rows], 'up')
    say('control: 0.33 s late', late); say('control: one key up', up)
    ok = late['on'] < m['on'] - 0.1 and up['on'] < m['on'] - 0.1
    print('the controls read worse, as they must' if ok else 'FAIL: a control reads as well as the list'); 
if '--png' in sys.argv:
    import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
    names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
    fig, ax = plt.subplots(figsize=(20, 6), dpi=90); ax.plot(m['t'], m['R'], '.', ms=5, color='k', label='the record'); ax.plot(m['t'], m['S'], '.', ms=2.5, color='C1', label='the synth playing the list')
    ax.set_yticks(range(34, 72, 2)); ax.set_yticklabels([f'{names[k % 12]}{k // 12 - 1}' for k in range(34, 72, 2)]); ax.grid(True, alpha=0.4); ax.legend(); ax.set_xlabel('seconds')
    if '--xlim' in sys.argv: ax.set_xlim(*(float(x) for x in opt('--xlim', '').split(':')))   # zoom the picture on one stretch
    ax.set_title('the pitch the bass is on: the record (black) and the synth (orange)'); fig.tight_layout(); fig.savefig(opt('--png', ''))
