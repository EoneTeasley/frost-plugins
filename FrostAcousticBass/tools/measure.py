# How an acoustic bass recording sounds, in numbers, and how far a render is from the record.
#   measure.py <ref.wav> <notes.csv> [<render.wav> ...]       prints each file's numbers, and each render's distance to ref
#   (import) features(path, notes) / distance(a, b)            used by tools/fit.py
# The numbers, all read per note against the note list (so a render of the same notes is read the same way):
#   shape     the long-term spectrum in third-octaves, 40 Hz-6.4 kHz, dB against its own total (level does not count)
#   (each note is read from its own attack: where it first comes within 6 dB of its loudest, see features())
#   fall      each note's level 0-10 / 10-30 / 30-60 / 60-100 / 100-160 ms after its start, dB under its loudest
#             (notes with less than 160 ms before the next are read only as far as they last)
#   bright    each note's spectral centre (40 Hz-5 kHz) in semitones above its own fundamental, 0-25 / 25-75 / 75-150 ms
#   partials  each note's overtones 1..10 at 20-120 ms after its start, dB against the strongest of them
#   scrape    2-6 kHz in the first 15 ms against the next 45 ms, dB (the finger and the frets)
# Everything is a median over notes, so one bad note does not move it. And 'spread': how much one strike's loudness
# differs from the one before it (the std of the steps over root 2), which a machine's copies read near 0.
import sys, csv, numpy as np, soundfile as sf

BANDS = [40 * 2 ** (i / 3) for i in range(22)]   # 40 Hz .. 5.1 kHz centres
FALL = [(0, .010), (.010, .030), (.030, .060), (.060, .100), (.100, .160)]
BRIGHT = [(0, .025), (.025, .075), (.075, .150)]

def load(path):
    x, sr = sf.read(path, always_2d=True); return x.mean(1), sr

def notes_of(path):
    out = []
    with open(path) as f:
        for r in csv.reader(f):
            try: out.append((float(r[0]), float(r[1]), int(r[2]), int(r[3])))
            except ValueError: pass
    return out

def band_db(P, f, lo, hi): return 10 * np.log10(P[(f >= lo) & (f < hi)].sum() + 1e-15)

def features(path, notes):
    x, sr = load(path)
    nf = 1 << 14; win = np.hanning(nf); hop = nf // 4
    frames = [x[i:i + nf] * win for i in range(0, len(x) - nf, hop)]
    P = np.mean([np.abs(np.fft.rfft(fr)) ** 2 for fr in frames], axis=0); f = np.fft.rfftfreq(nf, 1 / sr)
    shape = np.array([band_db(P, f, c / 2 ** (1 / 6), c * 2 ** (1 / 6)) for c in BANDS]); shape -= 10 * np.log10(np.sum(10 ** (shape / 10)))
    falls, brights, parts, scrapes, peaks = [], [], [], [], []
    starts = [n[0] for n in notes]
    for i, (a, b, key, vel) in enumerate(notes):
        nxt = starts[i + 1] if i + 1 < len(starts) else a + 0.5
        room = nxt - a; f0 = 440 * 2 ** ((key - 69) / 12); i0 = int(a * sr)
        if i0 + int(0.06 * sr) >= len(x): continue
        # line the note up on its OWN attack: the first 1 ms step, from 10 ms before the listed start, that comes within
        # 6 dB of the loudest of its first 40 ms (the record's onsets are read a few ms early, a render's are exact)
        st = int(0.001 * sr); j0 = max(0, i0 - int(0.010 * sr))
        lv1 = np.array([np.sqrt(np.mean(x[j:j + st] ** 2)) + 1e-9 for j in range(j0, i0 + int(0.04 * sr), st)])
        hit = int(np.argmax(lv1 >= lv1.max() / 2)); i0 = j0 + hit * st; room = nxt - i0 / sr
        if room < 0.03: continue
        seg = x[i0:i0 + int(min(room, 0.16) * sr)]
        # level in 2 ms steps, the loudest, then each window's level under it
        st = int(0.002 * sr); lv = np.array([np.sqrt(np.mean(seg[j:j + st] ** 2)) + 1e-9 for j in range(0, len(seg) - st, st)])
        if len(lv) < 5: continue
        top = lv.max(); peaks.append(20 * np.log10(top)); row = []
        for lo, hi in FALL:
            if hi > room: row.append(np.nan); continue
            sel = lv[int(lo / 0.002):max(int(lo / 0.002) + 1, int(hi / 0.002))]; row.append(20 * np.log10(np.mean(sel) / top))
        falls.append(row)
        brow = []
        for lo, hi in BRIGHT:
            if hi > room: brow.append(np.nan); continue
            s2 = x[i0 + int(lo * sr):i0 + int(hi * sr)]; n2 = 1 << int(np.ceil(np.log2(max(len(s2), 2048))))
            S = np.abs(np.fft.rfft(s2 * np.hanning(len(s2)), n2)) ** 2; ff = np.fft.rfftfreq(n2, 1 / sr); m = (ff >= 40) & (ff <= 5000)
            c = np.sum(ff[m] * S[m]) / (np.sum(S[m]) + 1e-15); brow.append(12 * np.log2(c / f0))
        brights.append(brow)
        if room >= 0.12:
            s3 = x[i0 + int(0.02 * sr):i0 + int(0.12 * sr)]; n3 = 1 << 15
            S = np.abs(np.fft.rfft(s3 * np.hanning(len(s3)), n3)); ff = np.fft.rfftfreq(n3, 1 / sr)
            amps = []
            for k in range(1, 11):
                m = (ff > k * f0 * 0.97) & (ff < k * f0 * 1.03); amps.append(20 * np.log10(S[m].max() + 1e-12) if m.any() else np.nan)
            amps = np.array(amps); parts.append(amps - np.nanmax(amps))
        if room >= 0.06:
            def hf(s):
                n4 = 4096; S = np.abs(np.fft.rfft(s * np.hanning(len(s)), n4)) ** 2; ff = np.fft.rfftfreq(n4, 1 / sr); return np.mean(S[(ff >= 2000) & (ff <= 6000)]) + 1e-18
            scrapes.append(10 * np.log10(hf(x[i0:i0 + int(0.015 * sr)]) / hf(x[i0 + int(0.015 * sr):i0 + int(0.06 * sr)])))
    med = lambda a: np.nanmedian(np.array(a, dtype=float), axis=0)
    return {'shape': shape, 'fall': med(falls), 'bright': med(brights), 'partials': med(parts), 'scrape': float(np.median(scrapes)),
            'spread_db': float(np.std(np.diff(peaks)) / np.sqrt(2))}   # strike to strike, the slow swells of a phrase taken out

def distance(a, b):
    d = {'shape': np.nanmean(np.abs(a['shape'] - b['shape'])), 'fall': np.nanmean(np.abs(a['fall'] - b['fall'])),
         'bright': np.nanmean(np.abs(a['bright'] - b['bright'])), 'partials': np.nanmean(np.abs(a['partials'][:8] - b['partials'][:8])),
         'scrape': abs(a['scrape'] - b['scrape'])}
    d['spread'] = abs(a['spread_db'] - b['spread_db'])
    d['score'] = d['shape'] + 0.6 * d['fall'] + 0.6 * d['bright'] + 0.4 * d['partials'] + 0.15 * d['scrape'] + 0.3 * d['spread']
    return d

def show(name, F):
    print(f'== {name}')
    print('  shape  ', ' '.join(f'{int(c)}:{v:.0f}' for c, v in zip(BANDS, F['shape'])))
    print('  fall   ', ' '.join(f'{v:.1f}' for v in F['fall']), ' dB at 0-10/10-30/30-60/60-100/100-160 ms')
    print('  bright ', ' '.join(f'{v:.1f}' for v in F['bright']), ' semitones over the note, 0-25/25-75/75-150 ms')
    print('  partials', ' '.join(f'{v:.0f}' for v in F['partials']))
    print(f"  scrape {F['scrape']:.1f} dB   strike-to-strike level spread {F['spread_db']:.1f} dB")

if __name__ == '__main__':
    ref, notes = sys.argv[1], notes_of(sys.argv[2])
    R = features(ref, notes); show(ref.split('/')[-1], R)
    for p in sys.argv[3:]:
        F = features(p, notes); show(p.split('/')[-1], F); d = distance(R, F)
        print('  DISTANCE ' + '  '.join(f'{k} {v:.2f}' for k, v in d.items()))
