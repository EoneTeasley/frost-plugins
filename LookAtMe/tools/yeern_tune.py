# Tune YEERN 101 against the song by rendering the line (tools/yeern_line, id=value overrides) and measuring both the same way.
#   python tools/yeern_tune.py pitch  tmp.wav     DROP / DROP TIME (ids 3, 4): each cycle's pitch after the hits on beats 2 and 3,
#                                                 ours read off at the SAME times as the record's cycles (not in time bins)
#   python tools/yeern_tune.py click  tmp.wav     CLICK / TONE (ids 8, 11): the hit's bright burst against the held peak
#   python tools/yeern_tune.py fade   tmp.wav     DRIVE / LENGTH (ids 9, 5): the held harmonics AND how a long note fades
import sys, subprocess, numpy as np, itertools, scipy.signal as sg
sys.path.insert(0, __file__.rsplit('/', 1)[0]); from harmonics_load import load; from yeern_cycles import cycles
BAR = 240 / 138; FIRST = 3.5137                     # the bar repeats sample for sample from 3.51 s to 47 s
SONG_BARS = [FIRST + k * BAR for k in range(0, 16)]; OUR_BARS = [0.05, 0.05 + BAR]
fD, fE = 38.75, 41.02; oD, oE = 440 * 2 ** ((27 - 69) / 12), 440 * 2 ** ((28 - 69) / 12)
def render(out, *ov, cmd="line", args=("2",)): subprocess.run(["./tools/yeern_line", cmd, out, *args, *ov], capture_output=True, check=True)
def fall(path, bars, a, b):                         # (ms after the hit, st above the note) for every cycle
    x, sr = load(path); hits = [(q + BAR / 2, a) for q in bars] + [(q + BAR / 4, b) for q in bars]
    c = [(1000 * (t - h), 12 * np.log2(hz / f0)) for h, f0 in hits for t, hz, pk in cycles(x, sr, h, h + 0.40)]
    return np.array(sorted(c))
def burst(path, bars, lo, hi):                      # dB: the band's peak in the hit's first 30 ms against the held peak, median over hits
    x, sr = load(path); sos = sg.butter(4, [lo, hi], 'band', fs=sr, output='sos'); hb = np.abs(sg.sosfiltfilt(sos, x)); out = []
    for q in bars:
        for h in (q + BAR / 4, q + BAR / 2):
            held = np.abs(x[int((h + 0.15) * sr):int((h + 0.40) * sr)]).max(); out.append(20 * np.log10(hb[int((h - 0.005) * sr):int((h + 0.03) * sr)].max() / held))
    return float(np.median(out))
def harm(path, bars, f0):
    x, sr = load(path); H = []
    for q in bars:
        h = q + BAR / 2; seg = x[int((h + 0.15) * sr):int((h + 0.40) * sr)]; n = 1 << 19; S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n)); f = np.fft.rfftfreq(n, 1 / sr)
        m = (f > f0 - 2) & (f < f0 + 2); ff = f[m][np.argmax(S[m])]; pk = lambda hz: S[(f > hz - 1) & (f < hz + 1)].max(); H.append([20 * np.log10(pk(k * ff) / pk(ff)) for k in range(2, 9)])
    return np.median(np.array(H), 0)
FADE_T = (0.3, 0.4, 0.5, 0.6, 0.72, 0.82, 0.92, 1.02, 1.13)
def fade(path, hit):                                # dB: cycle peaks at those times against the 0.1-0.2 s peak
    x, sr = load(path); c = [(t - hit, pk) for t, hz, pk in cycles(x, sr, hit, hit + 1.25)]; ref = np.mean([p for t, p in c if 0.08 < t < 0.22])
    return np.array([20 * np.log10(np.mean([p for t, p in c if abs(t - q) < 0.06]) / ref) for q in FADE_T])
if __name__ == "__main__":
    what, tmp = sys.argv[1], sys.argv[2]; stem = "reference/yeern-stems/bass.wav"; mix = "reference/yeern-101-song.wav"
    if what == "pitch":
        s = fall(stem, SONG_BARS, fD, fE); s = s[(s[:, 0] > 14) & (s[:, 0] < 130)]; res = []
        for D, T in itertools.product((22, 24, 26, 28, 30, 32, 34, 36, 38, 40), (12, 14, 16, 18, 20, 22, 24)):
            render(tmp, f"3={D}", f"4={T}"); o = fall(tmp, OUR_BARS, oD, oE); o = o[o[:, 0] > 8]; d = np.interp(s[:, 0], o[:, 0], o[:, 1]) - s[:, 1]
            res.append((float(np.median(np.abs(d))), float(np.median(d[s[:, 0] < 60])), D, T))
        for e, early, D, T in sorted(res)[:8]: print(f"median error {e:.2f} st (ours minus the record before 60 ms: {early:+.2f})  DROP {D}  DROP TIME {T}")
    if what == "click":
        print(f"record (whole mix, intro bars 1-4, no drums yet): 600-3000 Hz {burst(mix, SONG_BARS[:4], 600, 3000):+.1f} dB   150-600 Hz {burst(mix, SONG_BARS[:4], 150, 600):+.1f} dB")
        for C, T in itertools.product((0.5, 0.7, 0.85, 1.0), (1000, 1600, 2500, 4000)):
            render(tmp, f"8={C}", f"11={T}", *sys.argv[3:]); h = harm(tmp, OUR_BARS, oD)
            print(f"CLICK {C} TONE {T}: 600-3000 Hz {burst(tmp, OUR_BARS, 600, 3000):+.1f}   150-600 Hz {burst(tmp, OUR_BARS, 150, 600):+.1f}   3rd {h[1]:+.1f} 7th {h[5]:+.1f}")
    if what == "fade":
        target = np.array([-32.6, -17.2, -35.6, -40.4, -44.3, -35.5, -39.5]); w = np.array([1, 1, 1, .5, .5, .5, .5])
        sf = (fade(stem, 52.33) + np.interp(FADE_T, FADE_T[:7], fade(stem, 50.15)[:7])) / 2; sf[7:] = fade(stem, 52.33)[7:]   # the two long notes (41.5 Hz, then 39 Hz)
        print("record's long notes, dB at", FADE_T, "s:", np.round(sf, 1)); res = []
        for dr, L in itertools.product((0.17, 0.19, 0.21, 0.23, 0.26, 0.30), (3, 4, 5, 6, 8, 10, 13, 18)):
            ov = (f"9={dr}", f"5={L}", *sys.argv[3:]); render(tmp, *ov); h = harm(tmp, OUR_BARS, oD); render(tmp, *ov, cmd="one", args=("27", "1.3")); f = fade(tmp, 0.05)
            eh = float(np.sqrt(np.sum(w * (h - target) ** 2) / w.sum())); ef = float(np.sqrt(np.mean((f - sf) ** 2))); res.append((eh + 2 * ef, eh, ef, dr, L, f, h))
        for tot, eh, ef, dr, L, f, h in sorted(res, key=lambda r: r[0])[:8]: print(f"DRIVE {dr} LENGTH {L}: harmonics off {eh:.1f} dB, fade off {ef:.1f} dB   fade {np.round(f, 1)}   3rd {h[1]:+.1f} 5th {h[3]:+.1f} 7th {h[5]:+.1f}")
