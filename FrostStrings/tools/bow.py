# HOW FAST DOES A NOTE COME ON, AND HOW FAST DOES THE SOUND DIE WHEN IT STOPS? Read from the level of a file between
# 700 Hz and 6 kHz (where the strings are and the bass and kick are not), every 2 ms.
#   bow.py <file> on <around_s> [<around_s> ...]    for each: the time the level takes from 10% to 90% of the way up
#                                                   to the most it reaches in the 0.35 s after the start it finds
#   bow.py <file> off <cut_s> [<cut_s> ...]         for each: how fast the level falls after the sound is cut, dB a
#                                                   second, read over the first 20 dB of the fall (and the seconds 60 dB
#                                                   would take at that rate)
#   bow.py <file> wide <from_s> <to_s>              how far apart the two sides are: the level of their difference
#                                                   against their sum, dB (a sound in one spot reads very low)
import sys, numpy as np, soundfile as sf, scipy.signal as sg
path, what, at = sys.argv[1], sys.argv[2], [float(a) for a in sys.argv[3:]]
sr = sf.info(path).samplerate; sos = sg.butter(4, [700, 6000], btype="band", fs=sr, output="sos")
def level(a, b):   # the band's level every 2 ms between two moments, and those moments
    y, _ = sf.read(path, start=max(0, int((a - 0.1) * sr)), stop=int(b * sr)); y = y.mean(axis=1) if y.ndim > 1 else y
    x = sg.sosfiltfilt(sos, y); step = int(sr * 0.002); n = len(x) // step
    e = np.sqrt(np.array([np.mean(x[i * step:(i + 1) * step] ** 2) for i in range(n)]) + 1e-20)
    e = np.convolve(e, np.ones(3) / 3, "same"); t = max(0, a - 0.1) + (np.arange(n) + 0.5) * 0.002
    keep = t >= a; return t[keep], e[keep]
if what == "on":
    for around in at:
        t, e = level(around - 0.08, around + 0.45)
        rise = np.diff(e, prepend=e[0]); start = int(np.argmax(np.convolve(rise, np.ones(8), "same")))   # where it climbs fastest
        lo = e[max(0, start - 30):max(1, start - 5)].min() if start > 5 else e[:1].min(); seg = e[start:start + 175]; hi = seg.max()
        span = hi - lo; up = e[max(0, start - 30):start + 175]; tt = t[max(0, start - 30):start + 175]
        peak = int(np.argmax(up)); t10 = tt[np.argmax(up[:peak + 1] >= lo + 0.1 * span)]; t90 = tt[np.argmax(up[:peak + 1] >= lo + 0.9 * span)]
        print(f"on  near {around:8.3f} s: from 10% to 90% in {1000 * (t90 - t10):5.0f} ms (10% at {t10:.3f} s, the most at {tt[peak]:.3f} s, {20 * np.log10(hi / (lo + 1e-12)):.0f} dB over what was there before)")
elif what == "off":
    for cut in at:
        t, e = level(cut - 0.15, cut + 0.9); db = 20 * np.log10(e + 1e-12)
        before = np.median(db[t < cut - 0.02]); after = t >= cut
        first = np.argmax(after & (db < before - 3)); last = np.argmax(after & (db < before - 23))
        if last <= first: print(f"off at {cut:8.3f} s: the level does not fall 23 dB within 0.9 s"); continue
        rate = 20 / (t[last] - t[first])
        print(f"off at {cut:8.3f} s: {rate:5.0f} dB a second over its first 20 dB ({60 / rate:.2f} s for 60 dB), from {before:.0f} dB; 0.5 s later it is {before - np.median(db[(t > cut + 0.45) & (t < cut + 0.55)]):.0f} dB down")
elif what == "wide":
    y, _ = sf.read(path, start=int(at[0] * sr), stop=int(at[1] * sr))
    if y.ndim < 2: print("one channel: no width"); sys.exit()
    x = sg.sosfiltfilt(sos, y, axis=0); mid, side = x[:, 0] + x[:, 1], x[:, 0] - x[:, 1]
    corr = np.sum(x[:, 0] * x[:, 1]) / np.sqrt(np.sum(x[:, 0] ** 2) * np.sum(x[:, 1] ** 2) + 1e-20)
    print(f"wide {at[0]}-{at[1]} s: the sides' difference is {10 * np.log10(np.sum(side ** 2) / (np.sum(mid ** 2) + 1e-20)):+.1f} dB against their sum; the two sides agree {corr:.2f} (1 = the same, 0 = unrelated)")
