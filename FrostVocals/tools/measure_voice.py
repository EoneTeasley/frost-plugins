#!/usr/bin/env python3
"""Measure a SPOKEN voice from a set of short clips (one line each): pitch, chest/formants, tone balance, level,
room tail and any low-octave layer. Written 2026-11-26 for the Gauntlet narrator starting point.

usage: tools/py.sh tools/measure_voice.py <out.json> <clip.wav> [<clip.wav> ...]
       tools/py.sh tools/measure_voice.py --compare a.json b.json

Every reading is over the whole set (each clip on its own, then pooled), so one odd line cannot carry it.
The band is read only up to 5.6 kHz: the narrator's lines on the disc are 12 and 18 kHz files (nothing above 6 kHz).
"""
import sys, json, numpy as np, soundfile as sf, librosa, scipy.signal as ss

BANDS = [63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000]
SR = 16000  # everything is read at 16 kHz (the lowest set's band is 6 kHz)

def db(v): return 10 * np.log10(np.maximum(v, 1e-20))

def load(p):
    x, sr = sf.read(p, always_2d=True); x = x.mean(axis=1).astype(np.float64)
    if sr != SR: x = librosa.resample(x, orig_sr=sr, target_sr=SR)
    return x

def frames(x, n, hop):
    k = max(0, 1 + (len(x) - n) // hop)
    idx = np.arange(n)[None, :] + hop * np.arange(k)[:, None]
    return x[idx]

def clip_stats(x):
    out = {}
    # active speech: 20 ms frames within 30 dB of the clip's loudest
    fr = frames(x, 320, 160); e = db(np.mean(fr ** 2, axis=1)); top = np.percentile(e, 99)
    act = e > top - 30
    out["active_s"] = float(act.sum() * 0.01)
    # pitch
    f0, vf, vp = librosa.pyin(x, fmin=50, fmax=400, sr=SR, frame_length=1024, hop_length=160)
    ok = vf & np.isfinite(f0) & (vp > 0.4)
    out["f0"] = f0[ok].tolist()
    # long-term spectrum of the active frames (1024-pt, Hann), summed into third-octave bands
    fr2 = frames(x, 1024, 256); e2 = db(np.mean(fr2 ** 2, axis=1)); a2 = e2 > np.percentile(e2, 99) - 30
    P = np.abs(np.fft.rfft(fr2[a2] * np.hanning(1024), axis=1)) ** 2
    out["psd"] = P.sum(axis=0).tolist(); out["psd_n"] = int(a2.sum())
    # formants: LPC (order 14 at 16 kHz) on voiced, loud frames
    F = []
    hopf = 160
    for i in np.where(ok)[0]:
        a = i * hopf; seg = x[a:a + 480]
        if len(seg) < 480 or np.sqrt(np.mean(seg ** 2)) < 10 ** ((top - 20) / 20): continue
        seg = ss.lfilter([1, -0.63], 1, seg) * np.hamming(480)
        try: A = librosa.lpc(seg, order=14)
        except Exception: continue
        r = np.roots(A); r = r[np.imag(r) > 0]
        fq = np.angle(r) * SR / (2 * np.pi); bw = -SR / np.pi * np.log(np.abs(r))
        fq = np.sort(fq[(fq > 200) & (bw < 400)])
        if len(fq) >= 3: F.append(fq[:3].tolist())
    out["formants"] = F
    # level: 400 ms windows of the active speech (spread), and peak over RMS (crest) per 400 ms
    w = frames(x, int(0.4 * SR), int(0.1 * SR))
    if len(w):
        r = db(np.mean(w ** 2, axis=1)); pk = 20 * np.log10(np.max(np.abs(w), axis=1) + 1e-12)
        keep = r > top - 30
        out["win_rms"] = r[keep].tolist(); out["win_crest"] = (pk - r)[keep].tolist()
    # the tail after the last word: 10 ms envelope, from where it falls 6 dB under the last word's level
    env = db(np.mean(frames(x, 160, 160) ** 2, axis=1))
    loud = np.where(env > np.percentile(env, 99) - 20)[0]
    if len(loud):
        j = loud[-1]; base = env[max(0, j - 5):j + 1].max()
        seg = env[j:]; floor = np.percentile(env, 5)
        # fit the fall from -6 to -26 dB under the last word (or to 6 dB over the floor)
        lo = max(base - 26, floor + 6)
        sel = np.where((seg < base - 6) & (seg > lo))[0]
        if len(sel) >= 4 and sel[-1] - sel[0] >= 3:
            t = sel * 0.01; sl = np.polyfit(t, seg[sel], 1)[0]
            out["tail"] = {"slope_db_s": float(sl), "rt60_s": float(-60 / sl) if sl < 0 else None,
                           "span_db": float(base - lo), "len_s": float((sel[-1] - sel[0]) * 0.01)}
    # echoes / a doubled voice: autocorrelation of the envelope's rises (onset strength) at 30..600 ms
    env5 = np.sqrt(np.mean(frames(x, 80, 80) ** 2, axis=1))
    o = np.maximum(np.diff(np.log(env5 + 1e-6)), 0); o -= o.mean()
    if len(o) > 200:
        ac = ss.correlate(o, o, mode="full", method="fft")[len(o) - 1:]; ac /= ac[0] + 1e-12
        out["onset_ac"] = ac[:121].tolist()   # 5 ms steps, 0..600 ms
    return out

def pool(clips):
    res = {"clips": len(clips)}
    f0 = np.concatenate([np.array(c["f0"]) for c in clips if c["f0"]])
    st = 12 * np.log2(f0 / 100.0)
    res["f0_hz"] = {"median": float(np.median(f0)), "p10": float(np.percentile(f0, 10)), "p90": float(np.percentile(f0, 90)),
                    "range_semitones_p10_p90": float(np.percentile(st, 90) - np.percentile(st, 10))}
    # per-clip pitch movement (how much the voice moves inside one line): std in semitones
    mv = [float(np.std(12 * np.log2(np.array(c["f0"]) / 100.0))) for c in clips if len(c["f0"]) > 20]
    res["f0_move_st_median"] = float(np.median(mv)) if mv else None
    F = np.array([f for c in clips for f in c["formants"]])
    if len(F): res["formants_hz_median"] = [float(v) for v in np.median(F, axis=0)]
    psd = np.sum([np.array(c["psd"]) for c in clips], axis=0); fq = np.fft.rfftfreq(1024, 1 / SR)
    bands = {}
    for b in BANDS:
        lo, hi = b / 2 ** (1 / 6), b * 2 ** (1 / 6); m = (fq >= lo) & (fq < hi)
        bands[b] = float(db(psd[m].sum()))
    ref = np.mean([bands[b] for b in BANDS if 200 <= b <= 5000])   # level re the mean of 200 Hz..5 kHz
    res["third_octave_db"] = {str(b): round(bands[b] - ref, 2) for b in BANDS}
    cent = float(np.sum(fq[(fq > 60) & (fq < 5600)] * psd[(fq > 60) & (fq < 5600)]) / np.sum(psd[(fq > 60) & (fq < 5600)]))
    res["centroid_hz"] = cent
    # tilt: dB per octave, least squares over 250 Hz..5 kHz
    xs = np.log2([b for b in BANDS if 250 <= b <= 5000]); ys = [bands[b] for b in BANDS if 250 <= b <= 5000]
    res["tilt_db_per_oct"] = float(np.polyfit(xs, ys, 1)[0])
    res["low_vs_mid_db"] = float(np.mean([bands[b] for b in (80, 100, 125, 160)]) - np.mean([bands[b] for b in (800, 1000, 1250)]))
    res["mud_vs_mid_db"] = float(np.mean([bands[b] for b in (250, 315, 400)]) - np.mean([bands[b] for b in (800, 1000, 1250)]))
    res["presence_vs_mid_db"] = float(np.mean([bands[b] for b in (2500, 3150, 4000)]) - np.mean([bands[b] for b in (800, 1000, 1250)]))
    # subharmonic: energy at f0/2 against f0 on voiced frames is in clip_stats' psd only as a whole; read it per clip
    r = np.concatenate([c["win_rms"] for c in clips if c.get("win_rms")]); cr = np.concatenate([c["win_crest"] for c in clips if c.get("win_crest")])
    # spread inside lines: per clip 90th-10th of its 400 ms windows, median over clips
    sp = [float(np.percentile(c["win_rms"], 90) - np.percentile(c["win_rms"], 10)) for c in clips if c.get("win_rms") and len(c["win_rms"]) >= 5]
    res["level_spread_in_line_db_median"] = float(np.median(sp)) if sp else None
    res["crest_db_median"] = float(np.median(cr))
    tails = [c["tail"] for c in clips if c.get("tail") and c["tail"]["rt60_s"]]
    if tails:
        rt = np.array([t["rt60_s"] for t in tails])
        res["tail"] = {"clips_with_tail": len(tails), "rt60_s_median": float(np.median(rt)), "rt60_s_p25": float(np.percentile(rt, 25)),
                       "rt60_s_p75": float(np.percentile(rt, 75)), "len_s_median": float(np.median([t["len_s"] for t in tails]))}
    acs = [np.array(c["onset_ac"]) for c in clips if c.get("onset_ac")]
    if acs:
        ac = np.mean(acs, axis=0); lag = np.arange(len(ac)) * 5
        pk, pr = ss.find_peaks(ac[6:], prominence=0.02)
        res["echo_peaks"] = [{"lag_ms": int(lag[6 + i]), "strength": round(float(ac[6 + i]), 3)} for i in pk[np.argsort(-ac[6 + pk])][:4]]
    res["active_s_total"] = float(sum(c["active_s"] for c in clips))
    return res

def main():
    if sys.argv[1] == "--compare":
        a, b = (json.load(open(p)) for p in sys.argv[2:4])
        for k in a:
            if k == "third_octave_db":
                print("third-octave (dB re 200 Hz-5 kHz mean):"); print("  Hz   " + " ".join(f"{x:>6}" for x in a[k]))
                print("  A    " + " ".join(f"{a[k][x]:6.1f}" for x in a[k])); print("  B    " + " ".join(f"{b[k][x]:6.1f}" for x in a[k]))
                print("  A-B  " + " ".join(f"{a[k][x]-b[k][x]:6.1f}" for x in a[k]))
            else: print(f"{k}:\n  A {a[k]}\n  B {b.get(k)}")
        return
    out, paths = sys.argv[1], sys.argv[2:]
    clips = [clip_stats(load(p)) for p in paths]
    res = pool(clips); res["files"] = len(paths)
    json.dump(res, open(out, "w"), indent=1)
    print(json.dumps({k: v for k, v in res.items() if k != "third_octave_db"}, indent=1))
    print("third-octave:", res["third_octave_db"])

if __name__ == "__main__":
    main()
