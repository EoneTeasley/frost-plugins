#!/usr/bin/env python3
"""Measure a vocal stem's effects: tuning, echoes, reverb tail, width, band, low-voice layer.
usage: tools/py.sh tools/measure_song.py <vocal stem wav> <full song wav> <out json> [--label name]
Every reading is per section (10 s windows) and whole-song. Controls live in measure_controls.py."""
import sys, json, numpy as np, soundfile as sf, librosa, scipy.signal as ss

def load(p):
    x, sr = sf.read(p, always_2d=True); return x.astype(np.float64), sr

def db(v): return 20*np.log10(np.maximum(v, 1e-12))

def tuning(mono, sr):
    """pitch track -> how far each voiced frame sits from the nearest semitone (cents), and how fast notes change."""
    y = librosa.resample(mono, orig_sr=sr, target_sr=22050)
    f0, vf, vp = librosa.pyin(y, fmin=70, fmax=700, sr=22050, frame_length=2048, hop_length=256)
    t = np.arange(len(f0))*256/22050
    ok = vf & np.isfinite(f0) & (vp > 0.5)
    midi = 69 + 12*np.log2(np.where(ok, f0, 440)/440)
    return t, midi, ok

def tuning_stats(t, midi, ok, a440_offset=0.0):
    m = midi[ok] - a440_offset
    cents = (m - np.round(m))*100
    out = {"voiced_frames": int(ok.sum()),
           "abs_cents_median": float(np.median(np.abs(cents))),
           "abs_cents_p75": float(np.percentile(np.abs(cents), 75)),
           "within_10c_share": float(np.mean(np.abs(cents) < 10)),
           "within_25c_share": float(np.mean(np.abs(cents) < 25))}
    # frame-to-frame movement inside held notes (vibrato / drift): std of cents over runs on the same semitone
    runs = []; start = None; note = None
    for i in range(len(midi)):
        if ok[i]:
            n = round(midi[i]-a440_offset)
            if start is None: start, note = i, n
            elif n != note:
                runs.append((start, i, note)); start, note = i, n
        else:
            if start is not None: runs.append((start, i, note)); start = None
    if start is not None: runs.append((start, len(midi), note))
    held = [(a, b, n) for a, b, n in runs if (b-a)*256/22050 > 0.18]
    wob = [float(np.std((midi[a:b]-a440_offset-n)*100)) for a, b, n in held]
    out["held_notes"] = len(held)
    out["wobble_cents_median"] = float(np.median(wob)) if wob else None
    # note-to-note jumps: frames between leaving one semitone plateau and sitting on the next
    steps = []
    for (a, b, n), (c, d, n2) in zip(runs, runs[1:]):
        if c == b and n2 != n and (b-a) > 6 and (d-c) > 6:
            # how many frames of the new run are more than 30 cents from its note
            seg = np.abs((midi[c:d]-a440_offset-n2)*100)
            k = 0
            while k < len(seg) and seg[k] > 30: k += 1
            steps.append(k*256/22050*1000)
    out["jumps"] = len(steps)
    out["jump_settle_ms_median"] = float(np.median(steps)) if steps else None
    hist, _ = np.histogram(np.mod(m, 12), bins=120, range=(0, 12))
    pc = np.zeros(12)
    for i in range(12): pc[i] = hist[(np.arange(-3, 4)+i*10) % 120].sum()
    out["pitch_class_share"] = [round(float(v), 3) for v in pc/pc.sum()]
    return out, cents

def tuning_offset(midi, ok):
    """the song's own tuning (cents off A440) = the offset that makes the most frames land on a semitone."""
    m = midi[ok]; best = (0, -1)
    for off in np.arange(-50, 50, 1):
        c = (m - off/100 - np.round(m - off/100))*100
        s = np.mean(np.abs(c) < 8)
        if s > best[1]: best = (off, s)
    return best

def envelope(mono, sr, hop=0.005, lo=None, hi=None):
    x = mono
    if lo: x = ss.sosfilt(ss.butter(4, [lo, hi], btype="band", fs=sr, output="sos"), x)
    n = int(sr*hop); k = len(x)//n
    return np.sqrt(np.mean(x[:k*n].reshape(k, n)**2, axis=1)), hop

def echoes(mono, sr, bpm):
    """echo times: autocorrelation of the onset-strength envelope of the vocal, read at 0.08..1.6 s."""
    env, hop = envelope(mono, sr, 0.005)
    e = np.diff(np.log(env+1e-5)); e = np.maximum(e, 0); e -= e.mean()
    ac = ss.correlate(e, e, mode="full", method="fft")[len(e)-1:]
    ac /= ac[0]
    lags = np.arange(len(ac))*hop
    sel = (lags > 0.08) & (lags < 1.6)
    pk, _ = ss.find_peaks(ac[sel], height=0.03, distance=8)
    beat = 60/bpm
    res = sorted(({"lag_s": round(float(lags[sel][i]), 3), "strength": round(float(ac[sel][i]), 3),
                   "beats": round(float(lags[sel][i]/beat), 3)} for i in pk), key=lambda d: -d["strength"])[:10]
    return res

def tails(mono, sr):
    """reverb/echo tails: after the dry voice stops, how many dB does the level fall per second?"""
    env, hop = envelope(mono, sr, 0.01)
    e = db(env); peak = np.percentile(e, 98)
    out = []
    i = 0; n = len(e)
    while i < n-150:
        # a fall of 12 dB within 60 ms from a loud frame = a phrase end
        if e[i] > peak-12 and e[i+6] < e[i]-12:
            j = i+6; seg = e[j:j+120]
            # stop when something loud returns
            stop = np.argmax(seg > e[j]+4) if np.any(seg > e[j]+4) else len(seg)
            seg = seg[:stop]
            if len(seg) >= 40 and seg[0] > peak-45:
                tt = np.arange(len(seg))*hop
                sl, ic = np.polyfit(tt, seg, 1)
                if sl < -3:
                    out.append({"at_s": round(i*hop, 2), "drop_db": round(float(e[i]-e[j]), 1),
                                "slope_db_s": round(float(sl), 1), "rt60_s": round(float(-60/sl), 2),
                                "len_s": round(len(seg)*hop, 2)})
            i += 60
        else: i += 1
    return out

def width(x, sr, win=10.0):
    L, R = x[:, 0], x[:, 1]; M = (L+R)/2; S = (L-R)/2
    n = int(sr*win); out = []
    for a in range(0, len(L)-n+1, n):
        l, r, m, s = L[a:a+n], R[a:a+n], M[a:a+n], S[a:a+n]
        if np.sqrt(np.mean(m**2)) < 1e-3: out.append(None); continue
        out.append({"t": a/sr, "side_minus_mid_db": round(float(db(np.sqrt(np.mean(s**2)))-db(np.sqrt(np.mean(m**2)))), 1),
                    "lr_corr": round(float(np.corrcoef(l, r)[0, 1]), 3),
                    "level_db": round(float(db(np.sqrt(np.mean(m**2)))), 1)})
    return out

def bands(mono, sr, win=10.0):
    """third-octave-ish band levels per window (dB re the window's total), plus 95% rolloff and 5% roll-on."""
    n = int(sr*win); edges = [60, 120, 250, 500, 1000, 2000, 4000, 8000, 16000]; out = []
    for a in range(0, len(mono)-n+1, n):
        seg = mono[a:a+n]
        f, p = ss.welch(seg, sr, nperseg=8192)
        tot = p.sum()
        if tot < 1e-9: out.append(None); continue
        c = np.cumsum(p)/tot
        row = {"t": a/sr, "lo5_hz": float(f[np.searchsorted(c, 0.05)]), "hi95_hz": float(f[np.searchsorted(c, 0.95)]),
               "centroid_hz": float((f*p).sum()/tot)}
        for lo, hi in zip(edges, edges[1:]):
            row[f"{lo}-{hi}"] = round(float(10*np.log10(p[(f >= lo) & (f < hi)].sum()/tot+1e-12)), 1)
        out.append(row)
    return out

def low_voice(mono, sr, t, midi, ok):
    """octave-down layer: at each voiced frame, level at f0/2 (and f0*2) against f0, from an STFT."""
    y = librosa.resample(mono, orig_sr=sr, target_sr=22050)
    S = np.abs(librosa.stft(y, n_fft=4096, hop_length=256)); fr = librosa.fft_frequencies(sr=22050, n_fft=4096)
    f0 = 440*2**((midi-69)/12); rows = []
    n = min(S.shape[1], len(f0))
    def at(col, f):
        k = int(round(f/(fr[1]-fr[0]))); return col[max(k-1, 0):k+2].max()
    for i in range(n):
        if ok[i] and f0[i] > 140:
            col = S[:, i]; a = at(col, f0[i])
            if a > 1e-3: rows.append((t[i], db(at(col, f0[i]/2)/a), db(at(col, f0[i]*1.5)/a)))
    return np.array(rows)

def main():
    stem, song, outp = sys.argv[1:4]
    x, sr = load(stem); mono = x.mean(axis=1)
    full, sr2 = load(song)
    tempo, beats = librosa.beat.beat_track(y=librosa.resample(full.mean(axis=1), orig_sr=sr2, target_sr=22050), sr=22050)
    bpm = float(np.atleast_1d(tempo)[0])
    R = {"stem": stem, "seconds": len(mono)/sr, "bpm_librosa": bpm}
    t, midi, ok = tuning(mono, sr)
    off, share = tuning_offset(midi, ok)
    R["song_tuning_cents"] = float(off); R["share_on_grid_at_that_tuning"] = float(share)
    R["tuning_whole"], cents = tuning_stats(t, midi, ok, off/100)
    R["tuning_sections"] = []
    for a in range(0, int(len(mono)/sr), 20):
        sel = ok & (t >= a) & (t < a+20)
        if sel.sum() > 150:
            s, _ = tuning_stats(t, midi, sel, off/100); s["t"] = a; s.pop("pitch_class_share"); R["tuning_sections"].append(s)
    R["echoes"] = echoes(mono, sr, bpm)
    R["echoes_side"] = echoes((x[:, 0]-x[:, 1])/2, sr, bpm)
    tl = tails(mono, sr); R["tails"] = tl
    if tl:
        R["tail_rt60_median_s"] = float(np.median([r["rt60_s"] for r in tl])); R["tails_found"] = len(tl)
    R["width"] = width(x, sr); R["bands"] = bands(mono, sr)
    lv = low_voice(mono, sr, t, midi, ok)
    if len(lv):
        R["low_voice"] = {"frames": len(lv), "octave_down_vs_f0_db_median": float(np.median(lv[:, 1])),
                          "fifth_up_vs_f0_db_median": float(np.median(lv[:, 2])),
                          "sections": [{"t": a, "oct_down_db": round(float(np.median(lv[(lv[:, 0] >= a) & (lv[:, 0] < a+20), 1])), 1)}
                                       for a in range(0, int(len(mono)/sr), 20) if ((lv[:, 0] >= a) & (lv[:, 0] < a+20)).sum() > 80]}
    np.save(outp.replace(".json", "-pitch.npy"), np.vstack([t, np.where(ok, midi, np.nan)]))
    json.dump(R, open(outp, "w"), indent=1)
    print(json.dumps({k: v for k, v in R.items() if k not in ("tails", "width", "bands", "tuning_sections")}, indent=1))

if __name__ == "__main__": main()
