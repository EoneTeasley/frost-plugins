# How a note STOPS on a bass whose held notes sag (tools/letgo.py needs a level-held note): the level (30-900 Hz,
# a 24 ms window) every 5 ms around given moments, and the time constant of the fall between -6 and -26 dB under the
# level 60 ms before the fall begins. Run on the record at its note ends, and on a render (the control: a synth row
# with offMs 25 must read near 25).
#   note_end.py <file> <end_s> [<end_s> ...]
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
x, sr = sf.read(sys.argv[1]); x = x.mean(axis=1) if x.ndim > 1 else x
y = sosfiltfilt(butter(4, [30, 900], btype='band', fs=sr, output='sos'), x); w = int(0.024 * sr); taus = []
for e in [float(v) for v in sys.argv[2:]]:
    ts = np.arange(e - 0.25, e + 0.25, 0.001); db = np.array([10 * np.log10(np.mean(y[int(t * sr) - w // 2:int(t * sr) + w // 2] ** 2) + 1e-20) for t in ts])
    # the fall: the steepest 40 ms stretch
    slope = np.array([(db[i + 40] - db[i]) / 0.04 for i in range(len(db) - 40)]); i = int(np.argmin(slope)); ref = db[max(0, i - 40)]
    m = (db[i - 20:i + 120] < ref - 6) & (db[i - 20:i + 120] > ref - 26); tt = ts[i - 20:i + 120][m]; dd = db[i - 20:i + 120][m]
    if len(tt) > 5: s = np.polyfit(tt, dd, 1)[0]; taus.append(8.686 / -s * 1000)
    print(f'{e:7.2f}: level every 10 ms from 100 ms before the steepest fall: ' + ' '.join(f'{v - ref:5.1f}' for v in db[max(0, i - 100):i + 140:10]) + (f'   tau {taus[-1]:.0f} ms' if len(tt) > 5 else ''))
if taus: print(f'time constant of the fall: median {np.median(taus):.0f} ms over {len(taus)} ends (the 24 ms window adds a little: a square stop reads about 7)')
