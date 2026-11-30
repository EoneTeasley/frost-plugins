"""Put the Frost Vocals test renders into his FL sample library, ready to drop in.

Every file: WAV 44.1 kHz 24-bit stereo, all at ONE loudness (ITU BS.1770 K-weighting, gated): -16 LUFS, or lower
when a file cannot reach -16 without its peak going over -1 dBFS (DEEP -5 cannot), so that an A/B between any two is
never a loudness difference (2026-11-25 review: the DEEP file sat 1.3 LU under the hook it is compared with); 5 ms fades, no silence at the front.
The comparison reel: the record's hook vocal (Demucs stem, 10-60 s cut to 20 s), one
second of silence, then the same singer-free length of the plugin's "Drugs hook" render.

Run: tools/py.sh tools/library_set.py
Nothing is played. It prints each file's loudness and peak.
"""
import os, json
import numpy as np, soundfile as sf
from scipy.signal import lfilter, resample_poly

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SONG = os.path.expanduser("~/Music/FL Samples/7 Songs/Travis Scott - Drugs You Should Try It")
OUT = os.path.join(SONG, "Frost Vocals tests")
SR = 44100
TARGET = -16.0


def kweight(sr):
    # BS.1770-4 pre-filter + RLB high-pass, coefficients derived for any rate
    import math
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = math.tan(math.pi * f0 / sr); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = math.tan(math.pi * f0 / sr)
    b2 = [1, -2, 1]
    a2 = [1, 2 * (K * K - 1) / (1 + K / Q + K * K), (1 - K / Q + K * K) / (1 + K / Q + K * K)]
    return b1, a1, b2, a2


def lufs(x, sr):
    b1, a1, b2, a2 = kweight(sr)
    y = lfilter(b2, a2, lfilter(b1, a1, x, axis=0), axis=0)
    blk, hop = int(0.4 * sr), int(0.1 * sr)
    ms = np.array([np.mean(y[i:i + blk] ** 2, axis=0).sum() for i in range(0, len(y) - blk, hop)])
    L = -0.691 + 10 * np.log10(ms + 1e-12)
    g = ms[L > -70]
    rel = -0.691 + 10 * np.log10(g.mean()) - 10
    g2 = g[(-0.691 + 10 * np.log10(g)) > rel]
    return -0.691 + 10 * np.log10(g2.mean())


def load(p):
    x, sr = sf.read(p, always_2d=True)
    if x.shape[1] == 1: x = np.repeat(x, 2, axis=1)
    if sr != SR: x = resample_poly(x, SR, sr, axis=0)
    return x


def trim_front(x, db=-50):
    a = np.max(np.abs(x), axis=1); th = 10 ** (db / 20)
    i = int(np.argmax(a > th)); return x[max(0, i - int(0.005 * SR)):]


def reachable(x):
    # the loudest this file can be with its peak at -1 dBFS
    x = trim_front(x); return lufs(x, SR) + (-1 - 20 * np.log10(np.max(np.abs(x))))


def finish(x):
    x = trim_front(x)
    x = x * 10 ** ((TARGET - lufs(x, SR)) / 20)
    pk = np.max(np.abs(x)); lim = 10 ** (-1 / 20)
    assert pk <= lim * 1.0001, "TARGET is above what this file can reach under the ceiling"
    f = int(0.005 * SR); r = np.linspace(0, 1, f)[:, None]
    x[:f] *= r; x[-f:] *= r[::-1]
    return x


def write(name, x, report):
    p = os.path.join(OUT, name)
    sf.write(p, x, SR, subtype="PCM_24")
    report.append({"file": name, "seconds": round(len(x) / SR, 2), "lufs": round(lufs(x, SR), 1),
                   "peak_dbfs": round(20 * np.log10(np.max(np.abs(x))), 2)})


def main():
    global TARGET
    os.makedirs(OUT, exist_ok=True)
    R = os.path.join(HERE, "renders")
    rep = []
    SOURCES = [f"{R}/in/live-vocal-dry-40s.wav"] + [f"{R}/out/live-vocal - {n}.wav" for n in ["Clean tune", "Drugs hook", "Drugs verse", "Drugs intro", "Drugs hook + deep -5"]]
    REC = load(os.path.join(SONG, "Stems", "1 Vocals (Demucs stem).wav"))[int(10 * SR):int(30 * SR)]
    TARGET = round(min([-16.0, reachable(REC)] + [reachable(load(p)) for p in SOURCES]) - 0.05, 1)
    print("one loudness for the set:", TARGET, "LUFS")
    write("0 Live vocal, dry (before the plugin).wav", finish(load(f"{R}/in/live-vocal-dry-40s.wav")), rep)
    for i, n in enumerate(["Clean tune", "Drugs hook", "Drugs verse", "Drugs intro"], 1):
        write(f"{i} Frost Vocals - {n}.wav", finish(load(f"{R}/out/live-vocal - {n}.wav")), rep)

    # the reel: record hook vocal, 1 s silence, plugin hook (each matched on its own)
    rec = REC
    plug = load(f"{R}/out/live-vocal - Drugs hook.wav")[:int(20 * SR)]
    reel = np.concatenate([finish(rec), np.zeros((SR, 2)), finish(plug)])
    write("5 Reel - the record's hook vocal, then Frost Vocals' Drugs hook.wav", reel, rep)
    # DEEP added 2026-11-25: the hook with the voice a fourth down (DEEP on, PITCH -5)
    write("6 Frost Vocals - Drugs hook, DEEP -5.wav", finish(load(f"{R}/out/live-vocal - Drugs hook + deep -5.wav")), rep)
    json.dump(rep, open(os.path.join(HERE, "reference", "measure", "library-set.json"), "w"), indent=1)
    for r in rep: print(r)


if __name__ == "__main__":   # (2026-11-26: importable, so tools/narrator_set.py uses this loudness, not a copy)
    main()
