# The record's 808 beside YEERN 101, measured by the same code:  python tools/yeern_compare.py [ours-line.wav]
# Record = sixteen bars of the song's bass stem from 3.51 s (the bar repeats sample for sample); the hit's knock is read off
# the WHOLE MIX's first four bars, where no drums play yet. Ours = tools/yeern_line's two bars, and one 1.3 s note for the fade.
import sys, numpy as np, scipy.signal as sg, subprocess, tempfile, os
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load
import yeern_tune as T
def cut(path, bars):                 # ms from -3 dB to -30 dB under the held peak, after the beat-3 note ends
    x, sr = load(path); out = []
    for q in bars:
        h = q + T.BAR / 2; held = np.abs(x[int((h + 0.15) * sr):int((h + 0.40) * sr)]).max(); seg = np.abs(x[int((h + 0.35) * sr):int((h + 0.60) * sr)]); k = int(0.006 * sr)
        env = np.array([seg[i:i + k].max() for i in range(0, len(seg) - k, 16)]) / held; tt = np.arange(len(env)) * 16 / sr; lo = np.where(env < 10 ** (-30 / 20))[0]
        if len(lo) and len(np.where(env[:lo[0]] > 10 ** (-3 / 20))[0]): out.append(1000 * (tt[lo[0]] - tt[np.where(env[:lo[0]] > 10 ** (-3 / 20))[0][-1]]))
    return float(np.median(out))
def roll(path, bars):                # ms between the bar's first six hits (jumps in the 150-600 Hz band)
    x, sr = load(path); sos = sg.butter(4, [150, 600], 'band', fs=sr, output='sos'); hb = np.abs(sg.sosfiltfilt(sos, x)); k = int(0.004 * sr); e = np.convolve(hb, np.ones(k) / k, 'same'); g = []
    for q in bars:
        seg = e[int((q - 0.01) * sr):int((q + 0.23) * sr)]; pk, _ = sg.find_peaks(seg, height=0.25 * seg.max(), distance=int(0.025 * sr)); g.append(np.diff(pk)[:5] / sr * 1000)
    n = min(len(v) for v in g); return " ".join(f"{v:.0f}" for v in np.median(np.array([v[:n] for v in g]), 0))
def first_peak(path, bars):
    x, sr = load(path); return float(np.median([20 * np.log10(np.abs(x[int(h * sr):int((h + 0.03) * sr)]).max() / np.abs(x[int((h + 0.15) * sr):int((h + 0.40) * sr)]).max()) for q in bars for h in (q + T.BAR / 4, q + T.BAR / 2)]))
if __name__ == "__main__":
    ours = sys.argv[1] if len(sys.argv) > 1 else "renders/yeern/ours-line.wav"; stem = "reference/yeern-stems/bass.wav"; mix = "reference/yeern-101-song.wav"
    tmp = os.path.join(tempfile.mkdtemp(), "one.wav"); subprocess.run(["./tools/yeern_line", "one", tmp, "27", "1.3"], capture_output=True, check=True)
    rows = []
    hs, ho = T.harm(stem, T.SONG_BARS, T.fD), T.harm(ours, T.OUR_BARS, T.oD)
    for k in range(7): rows.append((f"harmonic {k + 2}, dB under the 1st", hs[k], ho[k]))
    s = T.fall(stem, T.SONG_BARS, T.fD, T.fE); o = T.fall(ours, T.OUR_BARS, T.oD, T.oE); o = o[o[:, 0] > 8]
    for a, b in ((14, 25), (25, 35), (35, 50), (50, 70), (70, 100), (100, 130), (130, 200)):
        m = (s[:, 0] >= a) & (s[:, 0] < b); rows.append((f"pitch above the note {a}-{b} ms after a hit, st *", np.median(s[m, 1]), np.median(np.interp(s[m, 0], o[:, 0], o[:, 1]))))
    for a, b in ((150, 600), (600, 1600), (1600, 3000)): rows.append((f"the hit's burst {a}-{b} Hz vs the held peak, dB **", T.burst(mix, T.SONG_BARS[:4], a, b), T.burst(ours, T.OUR_BARS, a, b)))
    rows.append(("the hit's first peak vs the held peak, dB **", first_peak(mix, T.SONG_BARS[:4]), first_peak(ours, T.OUR_BARS)))
    fs = (T.fade(stem, 52.33) + np.interp(T.FADE_T, T.FADE_T[:7], T.fade(stem, 50.15)[:7])) / 2; fs[7:] = T.fade(stem, 52.33)[7:]; fo = T.fade(tmp, 0.05)
    for i, t in enumerate(T.FADE_T): rows.append((f"a long note at {t} s, dB under its 0.1-0.2 s level ***", fs[i], fo[i]))
    rows.append(("the cut, -3 dB to -30 dB, ms", cut(stem, T.SONG_BARS), cut(ours, T.OUR_BARS)))
    print(f"{'':58s} {'the record':>12s} {'YEERN 101':>12s}")
    for n, a, b in rows: print(f"{n:58s} {a:12.1f} {b:12.1f}")
    print(f"{'the roll: ms between its six hits':58s} {roll(stem, T.SONG_BARS):>12s} | {roll(ours, T.OUR_BARS)}")
    print("*   ours is read off at the same instants as the record's cycles    **  record = the whole mix's first four bars (no drums yet)")
    print("*** the record's two long notes (41.5 Hz at 50.15 s, 39 Hz at 52.33 s); ours = a D#1 held 1.3 s")
