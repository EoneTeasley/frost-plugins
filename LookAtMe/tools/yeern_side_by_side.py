# The song's bass (two bars of the stem) beside YEERN 101 playing the same line: one picture and one WAV (song, a gap, ours).
#   python tools/yeern_side_by_side.py renders/yeern/ours-line.wav renders/yeern/song-vs-ours.png renders/match/yeern-song-then-ours.wav
import sys, wave, numpy as np, scipy.signal as sg
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
BAR = 240 / 138; N = 2 * BAR
# both halves start 3.4 ms before their first hit (the record's crosses 10% of its peak at 20.9005 s, ours at 0.0504 s),
# are exactly two bars long and fade 5 ms at each end, so the record's half never runs into the next bar's roll
REC0, OURS0 = 20.9005 - 0.0034, 0.0504 - 0.0034
s, sr = load("reference/yeern-stems/bass.wav"); o, sr2 = load(sys.argv[1]); assert sr == sr2
n = int(round(N * sr)); s = s[int(round(REC0 * sr)):][:n].copy(); o = o[int(round(OURS0 * sr)):][:n].copy(); assert len(o) == n
fd = np.linspace(0, 1, int(0.005 * sr))
for x in (s, o): x[:len(fd)] *= fd; x[-len(fd):] *= fd[::-1]
o = o * np.sqrt(np.mean(s ** 2) / np.mean(o ** 2))           # same loudness
t = np.arange(len(s)) / sr
def pitch(x):
    sos = sg.butter(4, [25, 180], 'band', fs=sr, output='sos'); an = sg.hilbert(sg.sosfiltfilt(sos, x)); f = np.diff(np.unwrap(np.angle(an))) * sr / (2 * np.pi)
    k = int(sr * 0.010); f = np.convolve(f, np.ones(k) / k, 'same'); f[np.abs(an[1:]) < 0.05] = np.nan; return f
fig, ax = plt.subplots(5, 1, figsize=(18, 17), sharex=True)
ax[0].plot(t, s, lw=0.5, color='k'); ax[0].set_title("THE SONG: Yeern 101's bass, two bars (bass stem)", loc='left', fontsize=13)
ax[1].plot(t, o, lw=0.5, color='k'); ax[1].set_title("OURS: the YEERN 101 sound in LOOK AT ME playing the same notes", loc='left', fontsize=13)
for a in ax[:2]: a.set_ylim(-1.05, 1.05); a.grid(alpha=0.3)
ax[2].plot(t[1:], pitch(s), lw=2.6, color='0.6', label="the song"); ax[2].plot(t[1:], pitch(o), lw=1.0, color='k', ls='--', label="ours (dashed)")
ax[2].set_yscale("log"); ax[2].set_ylim(30, 180); ax[2].set_yticks([40, 60, 80, 120, 160]); ax[2].set_yticklabels(["D#1 / E1", "60", "80", "120", "160 Hz"]); ax[2].minorticks_off(); ax[2].grid(alpha=0.4); ax[2].legend(loc='upper right', fontsize=12)
ax[2].set_title("PITCH: every hit starts high and falls onto the note", loc='left', fontsize=13)
for a, x, name in ((ax[3], s, "THE SONG, 0-700 Hz"), (ax[4], o, "OURS, 0-700 Hz")):
    f, tt, S = sg.spectrogram(x, sr, nperseg=4096, noverlap=4096 - 256, nfft=16384); m = f <= 700
    a.pcolormesh(tt, f[m], 20 * np.log10(S[m] + 1e-12), vmin=-110, vmax=-30, cmap='gray_r', shading='auto'); a.set_title(name, loc='left', fontsize=13)
ax[4].set_xlabel("seconds"); plt.tight_layout(); plt.savefig(sys.argv[2], dpi=80)
gap = np.zeros(int(0.6 * sr)); y = np.concatenate([s, gap, o]); y = y * 0.89 / np.abs(y).max()
with wave.open(sys.argv[3], "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes((y * 32767).astype(np.int16).tobytes())
print(sys.argv[3], f"{len(y)/sr:.2f} s, peak {20*np.log10(np.abs(y).max()):.2f} dBFS; song 0-{N:.2f} s, ours from {N+0.6:.2f} s")
