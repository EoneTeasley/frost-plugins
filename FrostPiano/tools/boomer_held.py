"""Held-out check: the other infected's game clips (the same game piano, notes the row was never fitted on), each
transcribed by transkun, rendered through a row, compared by long-term third-octave tone (50 Hz - 8 kHz, level-matched)
and by how far the sound falls over the clip's last second. Nothing is played aloud.
   uv run --with numpy --with scipy --with soundfile --with mido python tools/boomer_held.py piano:boomer [k=v ...]
   (clips: reference/boomer/held/, the game's music cut by infected, transcribed by transkun)"""
import sys, os, json, subprocess, tempfile, numpy as np, soundfile as sf, mido
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import boomer_match as bmatch
REF = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'reference', 'boomer', 'held')
R = os.path.expanduser('~/RiderProjects/FrostPiano/tools/render')
CLIPS = ['spitter', 'smoker', 'jockey', 'charger', 'hunter']
def notes_of(mid):
    m = mido.MidiFile(mid); t = 0; on = {}; out = []; tempo = 500000
    for msg in mido.merge_tracks(m.tracks):
        t += mido.tick2second(msg.time, m.ticks_per_beat, tempo)
        if msg.type == 'set_tempo': tempo = msg.tempo
        if msg.type == 'note_on' and msg.velocity > 0: on[msg.note] = (t, msg.velocity)
        elif msg.type in ('note_off', 'note_on') and msg.note in on:
            s, v = on.pop(msg.note); out.append((s, t, msg.note, v))
    return sorted(out)
def thirds(m):
    P = abs(np.fft.rfft(m * np.hanning(len(m)))) ** 2; f = np.fft.rfftfreq(len(m), 1 / 48000)
    T = np.array(bmatch.THIRDS); o = np.array([10 * np.log10(P[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-30) for c in T])
    return o - 10 * np.log10((10 ** (o / 10)).sum())
def mono(p, n=None):
    x, sr = sf.read(p); m = x.mean(1) if x.ndim > 1 else x; return m[:n] if n else m
def run(spec, extra):
    if spec.startswith('piano:'): base, row = spec[6:], {}
    else: j = json.load(open(spec)); base, row = j['base'], {**j['fixed'], **j['row']}
    row.update(extra)
    tmp = tempfile.mkdtemp(prefix='boomer-held-'); res = []
    T = np.array(bmatch.THIRDS); w = (T >= 50) & (T <= 8000)
    for c in CLIPS:
        g = mono(os.path.join(REF, f'{c}.wav')); n = len(g)
        ns = notes_of(os.path.join(REF, f'{c}.mid')); csv = f'{tmp}/{c}.csv'
        open(csv, 'w').write(''.join(f'{a:.4f},{b:.4f},{k},{v}\n' for a, b, k, v in ns))
        cmd = [R, csv, f'{tmp}/{c}.wav', '--piano', base, '--tail', '1']
        for k, v in row.items(): cmd += ['--row', f'{k}={v:.4g}']
        subprocess.run(cmd, capture_output=True, check=True)
        r = mono(f'{tmp}/{c}.wav', n)
        d = thirds(r) - thirds(g)
        # the fall over the clip's last second (10 ms rms, dB)
        def fall(m):
            k = 480; e = 10 * np.log10(np.array([(m[i:i + k] ** 2).mean() for i in range(0, len(m) - k, k)]) + 1e-20)
            return e[-150:-100].mean() - e[-50:].mean()
        res.append((c, np.abs(d[w]).mean(), np.abs(d[w]).max(), fall(g), fall(r), len(ns)))
    for c, a, mx, fg, fr, nn in res: print(f'  {c:8s} {nn:3d} notes  tone avg {a:4.1f} dB worst {mx:4.1f}   falls over its last second: game {fg:5.1f} dB, render {fr:5.1f} dB')
    print(f'  HELD-OUT TONE average over the five clips: {np.mean([r[1] for r in res]):.2f} dB')
    return res
if __name__ == '__main__':
    run(sys.argv[1], {k: float(v) for k, v in (a.split('=') for a in sys.argv[2:])})
