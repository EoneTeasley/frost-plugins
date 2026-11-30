# HOW MANY PLAYERS DOES IT SOUND LIKE? Three readings of one held tone in a file, each a thing a section does that one
# player (or one oscillator) does not:
#   wide     how far the tone's energy is smeared either side of its middle, cents (the standard deviation of the power
#            between 90 cents under and 90 over, in a long spectrum): players out of tune with each other, and their
#            vibratos, smear it; one steady oscillator reads about 4 (the window's own width)
#   churn    how much the tone's loudness moves by itself, dB (the standard deviation of its level read every 10 ms):
#            players drifting against each other beat
#   churn rate  how many times a second the level crosses its own middle going up
#   sway     how far the tone's middle moves in step, cents, and how fast (Hz): a vibrato the whole section does
#            together shows here; players each on their own clock mostly cancel
#   section.py <file> <key> <from_s> <to_s> [--harmonic 1] [--tune cents]
# The key's own tone is read, or with --harmonic 2 its second (a clearer view when something else sits on the tone).
import sys, numpy as np, soundfile as sf, scipy.signal as sg
args = sys.argv[1:]; opt = lambda k, d: float(args[args.index(k) + 1]) if k in args else d
path, key, t0, t1 = args[0], float(args[1]), float(args[2]), float(args[3]); harm, tune = opt("--harmonic", 1), opt("--tune", 0)
sr = sf.info(path).samplerate; y, _ = sf.read(path, start=int(t0 * sr), stop=int(t1 * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
hz = 440 * 2 ** ((key - 69 + tune / 100) / 12) * harm
def measure(y):
    # ---- wide: a long spectrum (Welch, 0.37 s windows), the power's spread around its own middle
    N = 16384 if len(y) >= 32768 else 8192
    f, P = sg.welch(y, sr, window="hann", nperseg=N, noverlap=N * 3 // 4, nfft=N * 4)
    c = 1200 * np.log2(np.maximum(f, 1) / hz); sel = np.abs(c) <= 90
    mid = np.sum(c[sel] * P[sel]) / np.sum(P[sel]); sel = np.abs(c - mid) <= 90
    mid = np.sum(c[sel] * P[sel]) / np.sum(P[sel]); wide = np.sqrt(np.sum((c[sel] - mid) ** 2 * P[sel]) / np.sum(P[sel]))
    # ---- churn and sway: the tone alone (a band 1.2 keys wide), its level and its pitch every 10 ms
    band = sg.sosfiltfilt(sg.butter(4, [hz * 2 ** (-0.6 / 12), hz * 2 ** (0.6 / 12)], btype="band", fs=sr, output="sos"), y)
    an = sg.hilbert(band); env = np.abs(an); inst = np.diff(np.unwrap(np.angle(an))) * sr / (2 * np.pi)
    step = int(sr * 0.010); n = len(inst) // step
    lev = np.array([np.sqrt(np.mean(env[i * step:(i + 1) * step] ** 2)) for i in range(n)])
    # (the pitch is weighted by the level, so the moments the players cancel do not count)
    pit = np.array([np.sum(inst[i * step:(i + 1) * step] * env[i * step:(i + 1) * step] ** 2) / (np.sum(env[i * step:(i + 1) * step] ** 2) + 1e-20) for i in range(n)])
    lev, pit = lev[5:-5], pit[5:-5]; db = 20 * np.log10(lev + 1e-9); db = db - np.median(db)
    churn = np.std(np.clip(db, -20, 20)); ups = np.sum((db[:-1] < 0) & (db[1:] >= 0)) / (len(db) * 0.010)
    cents = 1200 * np.log2(np.clip(pit, hz / 2, hz * 2) / hz); cents = cents - np.median(cents)
    smooth = sg.sosfiltfilt(sg.butter(2, [3, 9], btype="band", fs=100, output="sos"), cents)       # a vibrato's range
    spec = np.abs(np.fft.rfft(smooth * np.hanning(len(smooth)), 4096)); fr = np.fft.rfftfreq(4096, 0.010)
    return mid, wide, churn, ups, np.std(smooth) * np.sqrt(2), fr[np.argmax(spec)]
mid, wide, churn, ups, sway, rate = measure(y)
print(f"{path.split('/')[-1]} key {key:g} x{harm:g} ({hz:.0f} Hz) {t0}-{t1} s: middle {mid:+.0f} cents, wide {wide:.1f} cents, churn {churn:.1f} dB at {ups:.1f} a second, sway {sway:.1f} cents at {rate:.1f} Hz")
