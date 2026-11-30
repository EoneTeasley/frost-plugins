# the pitch of the upper oscillator's own tone (65-110 Hz), from how fast its phase turns: panic_glide.py <wav> t0 t1
# control: run on a synth render with a known Glide and read the slide back
import sys, numpy as np, panic_lib as P
from scipy.signal import butter, sosfiltfilt, hilbert
x, sr = P.read_mono(sys.argv[1]); a, b = float(sys.argv[2]), float(sys.argv[3])
y = sosfiltfilt(butter(4, [62, 112], btype='band', fs=sr, output='sos'), x)
z = hilbert(y); ph = np.unwrap(np.angle(z)); f = np.diff(ph) * sr / (2*np.pi)
k = int(.012*sr); f = np.convolve(f, np.ones(k)/k, mode='same')
row = []
for c in np.arange(a, b, .01):
    i = int(c*sr); st = 12*np.log2(max(1e-3, f[i])/73.416); row.append(f'{c:6.2f}:{st:+5.2f}')
for i in range(0, len(row), 10): print('  '.join(row[i:i+10]))
