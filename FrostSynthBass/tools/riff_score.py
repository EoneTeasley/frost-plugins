# How far a rendering of the main riff is from the record's, NOTE BY NOTE. Used by riff_layers.py and riff_fit.py.
# For every note of the list, the level in each third-octave band from 63 Hz to 1.3 kHz while that note sounds. The
# rendering is brought to the record's level ONCE, for the whole riff, and the score is the distance in dB over every
# (note, band) cell the record has within 30 dB of its loudest. So a note that is too loud or too quiet against its
# neighbours counts, and so does a note with the wrong tone. (The first measure here was one spectrum of the whole
# clip: it could not see a single note 7 dB too loud, and gave its best score to exactly that. A review measured it.)
import csv, numpy as np, soundfile as sf
from scipy.signal import resample_poly

SR = 48000
CENTRES = [63 * 2 ** (i / 3) for i in range(14)]    # 63 Hz .. 1.27 kHz


def notes(path):
    return [(float(r['start_s']), float(r['end_s']), int(r['pitch_midi'])) for r in csv.DictReader(open(path))]


def clip(path, a, b):
    r = sf.info(path).samplerate
    x, _ = sf.read(path, start=int(a * r), stop=int(b * r))
    x = x.mean(axis=1) if x.ndim > 1 else x
    return resample_poly(x, SR, r) if r != SR else x


def cells(x, rows, origin):
    """band levels (dB) of x while each note sounds; x starts at `origin` seconds of the record"""
    out = []
    for s, e, _ in rows:
        a = int((s + 0.02 - origin) * SR); b = max(a + int(0.11 * SR), int((e - origin) * SR))   # at least 110 ms, so the low bands can be told apart
        seg = x[a:b]
        if len(seg) < int(0.1 * SR): seg = np.pad(seg, (0, int(0.1 * SR) - len(seg)))
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 16384)) ** 2 / len(seg); f = np.fft.rfftfreq(16384, 1 / SR)
        out.append([10 * np.log10(X[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-30) for c in CENTRES])
    return np.array(out)


def distance(record, other):
    """(the score, each note's level against the record's in dB once the whole riff is level-matched)"""
    keep = record > record.max() - 30
    off = np.mean((record - other)[keep]); d = other + off - record
    level = lambda m: 10 * np.log10(np.sum(10 ** (m / 10), axis=1))
    return float(np.sqrt(np.mean(d[keep] ** 2))), level(other + off) - level(record)
