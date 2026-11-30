# Picture of a stretch: waveform, spectrogram 0-600 Hz (log colour), and instantaneous pitch of the 25-110 Hz band.
import sys, numpy as np, scipy.signal as sg
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
x, sr = load(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3]); out = sys.argv[4]; fmax = float(sys.argv[5]) if len(sys.argv) > 5 else 600
seg = x[int(t0 * sr):int(t1 * sr)]; t = t0 + np.arange(len(seg)) / sr
fig, ax = plt.subplots(3, 1, figsize=(18, 11), sharex=True)
ax[0].plot(t, seg, lw=0.5, color='k'); ax[0].set_ylabel("wave"); ax[0].grid(alpha=0.3)
f, tt, S = sg.spectrogram(seg, sr, nperseg=4096, noverlap=4096 - 256, nfft=16384)
m = f <= fmax; ax[1].pcolormesh(t0 + tt, f[m], 20 * np.log10(S[m] + 1e-12), vmin=-110, vmax=-30, cmap='gray_r', shading='auto'); ax[1].set_ylabel("Hz")
sos = sg.butter(4, [25, 110], 'band', fs=sr, output='sos'); bp = sg.sosfiltfilt(sos, seg); an = sg.hilbert(bp)
inst = np.diff(np.unwrap(np.angle(an))) * sr / (2 * np.pi); env = np.abs(an)
k = int(sr * 0.012); inst = np.convolve(inst, np.ones(k) / k, 'same'); inst[env[1:] < 0.02] = np.nan
ax[2].plot(t[1:], inst, lw=1, color='k'); ax[2].set_ylim(25, 110); ax[2].set_ylabel("pitch Hz (25-110 band)"); ax[2].grid(alpha=0.4)
a2 = ax[2].twinx(); a2.plot(t, 20 * np.log10(env + 1e-6), lw=0.8, color='gray', ls='--'); a2.set_ylim(-40, 3); a2.set_ylabel("level dB (dashed)")
for a in ax: a.set_xticks(np.arange(np.ceil(t0 * 10) / 10, t1, 0.1), minor=True)
plt.tight_layout(); plt.savefig(out, dpi=90)
