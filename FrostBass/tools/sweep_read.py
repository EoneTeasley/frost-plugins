#!/usr/bin/env python3
"""FROST FUNK BASS: the envelope filter's sweep, read the SAME way on the record and on the synth. After each strike that
has 0.3 s clear before the next one, where the brightest region between 250 Hz and 4 kHz sits, at 10..300 ms.
    uv run --python 3.11 --with numpy --with soundfile --with librosa python tools/sweep_read.py <audio> <from_s> <to_s> <strikes.csv[+more.csv]> [<clear-of.csv[+more.csv]>]
The strikes read are those of the first list; a strike in the second list (default: the first) ends the wait.
The record: reference/record-bass-plus-other.flac (the bass and "everything else" stems together: the keys are in it).
The synth: tools/render of the same parts, mixed. Read BOTH before saying one matches the other, and say which list of
strikes and which statistic was used: on the record, the 18 strikes I had first picked by onset detection read 610-680
Hz at 60-100 ms in the middle and 830-870 Hz in their upper quarter (what an early README called "700-900 Hz"), and the
tab's 58 strikes of the same 34 seconds read 470-490 Hz in the middle. A coarse reading, not a filter measurement."""
import sys, warnings, numpy as np, soundfile as sf, librosa
warnings.simplefilter("ignore")
def rd(p): return sorted(float(l.split(",")[0]) for l in open(p) if l[:1].isdigit())
audio, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]); read = sys.argv[4].split("+"); clear = sys.argv[5].split("+") if len(sys.argv) > 5 else read
y, sr = sf.read(audio); y = y.mean(1) if y.ndim > 1 else y
on = sorted(set(round(t, 3) for p in read for t in rd(p))); allp = np.array(sorted(t for p in clear for t in rd(p)))
hop = 128; S = np.abs(librosa.stft(y, n_fft=2048, hop_length=hop)); fr = librosa.fft_frequencies(sr=sr, n_fft=2048)
band = (fr >= 250) & (fr <= 4000); logf = np.log2(fr[band]); W = np.exp(-0.5 * ((logf[:, None] - logf[None, :]) / 0.15) ** 2); W /= W.sum(1, keepdims=True)
steps = (10, 30, 60, 100, 150, 220, 300); rows = []
for t in on:
    if not (t0 <= t < t1): continue
    if ((allp > t + 0.02) & (allp < t + 0.3)).any(): continue
    r = []
    for ms in steps:
        k = int((t + ms * 0.001) * sr / hop); sp = W @ (S[band, k] ** 2) * fr[band] ** 1.5; r.append(fr[band][np.argmax(sp)])
    rows.append(r)
R = np.array(rows)
print("%s, %g to %g s: %d strikes with 0.3 s clear after them" % (audio.split("/")[-1], t0, t1, len(R)))
print("  ms after the strike:      " + " ".join("%5d" % s for s in steps))
print("  brightest region, median: " + " ".join("%5.0f" % v for v in np.nanmedian(R, 0)))
print("  upper quarter starts at:  " + " ".join("%5.0f" % v for v in np.nanpercentile(R, 75, 0)))
