# each of the riff's 8 steps: when it really starts, against an even grid, bar by bar.
# The top end (2-9 kHz) is smoothed over one turn of the low oscillator (27 ms) so single pulses do not read as notes;
# a start is where that level crosses halfway up its jump, less half the smoothing.   panic_steps.py <wav> [t0 step bars]
import sys, numpy as np, soundfile as sf
from scipy.signal import butter, sosfiltfilt
x, sr = sf.read(sys.argv[1]); m = x.mean(axis=1) if x.ndim > 1 else x
t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 0.147; step = float(sys.argv[3]) if len(sys.argv) > 3 else 0.2507
bars = int(sys.argv[4]) if len(sys.argv) > 4 else 4
hp = sosfiltfilt(butter(4, [2500, 9000], btype='band', fs=sr, output='sos'), m) ** 2
k = int(.0273*sr); sm = np.convolve(hp, np.ones(k)/k, mode='same'); db = 10*np.log10(sm+1e-12)
out = np.full((bars, 8), np.nan)
for n in range(bars*8):
    c = t0 + n*step; i0, i1 = int((c-.085)*sr), int((c+.085)*sr); seg = db[i0:i1]
    # the biggest rise over 27 ms inside the window
    d = seg[k:] - seg[:-k]; j = int(np.argmax(d)); lo, hi = seg[j], seg[j+k]
    if hi - lo < 8: continue
    half = (lo+hi)/2; q = j + int(np.argmax(seg[j:j+k+1] >= half)); out[n//8, n%8] = (i0+q)/sr - c
np.set_printoptions(precision=1, suppress=True, linewidth=200)
print('ms off an even grid (t0 %.4f, step %.4f), bars down, steps across:' % (t0, step)); print(out*1000)
med = np.nanmedian(out, axis=0); print('median by step:', med*1000); print('spread by step (max-min):', (np.nanmax(out,axis=0)-np.nanmin(out,axis=0))*1000)
