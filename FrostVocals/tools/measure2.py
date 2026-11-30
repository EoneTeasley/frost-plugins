#!/usr/bin/env python3
"""Second, sharper readings with controls.
 tune  : continuous pitch (yin, parabolic) on frames pyin calls voiced -> cents off the semitone, wobble, settle time
 echo  : envelope of the WAVEFORM autocorrelation (a delay line repeats the waveform; a sung rhythm does not)
 tail  : level fall after the loudest phrase ends
usage: tools/py.sh tools/measure2.py <wav> [start_s dur_s] [--echo-control]"""
import sys, json, numpy as np, soundfile as sf, librosa, scipy.signal as ss

def load(p, a=None, d=None):
    info = sf.info(p); sr = info.samplerate
    x, sr = sf.read(p, start=int((a or 0)*sr), frames=int(d*sr) if d else -1, always_2d=True)
    return x.astype(np.float64), sr

def pitch(mono, sr):
    y = librosa.resample(mono, orig_sr=sr, target_sr=22050); hop = 128
    f0p, vf, vp = librosa.pyin(y, fmin=70, fmax=700, sr=22050, frame_length=2048, hop_length=hop)
    f0y = librosa.yin(y, fmin=70, fmax=700, sr=22050, frame_length=2048, hop_length=hop)
    ok = vf & (vp > 0.6) & np.isfinite(f0p)
    # keep yin only where it agrees with pyin's note (no octave slips)
    ok &= np.abs(12*np.log2(np.where(ok, f0y/np.where(np.isfinite(f0p), f0p, 1), 1))) < 0.6
    midi = 69+12*np.log2(f0y/440); t = np.arange(len(midi))*hop/22050
    return t, midi, ok, hop/22050

def tune_stats(t, midi, ok, dt):
    m = midi[ok]
    best = max(((np.mean(np.abs((m-o/100)-np.round(m-o/100)) < 0.06), o) for o in range(-50, 50)))
    off = best[1]/100; c = ((m-off)-np.round(m-off))*100
    R = {"voiced_s": float(ok.sum()*dt), "song_tuning_cents": best[1],
         "abs_cents_median": float(np.median(np.abs(c))), "abs_cents_p75": float(np.percentile(np.abs(c), 75)),
         "abs_cents_p90": float(np.percentile(np.abs(c), 90)), "within_10c": float(np.mean(np.abs(c) < 10))}
    # plateaus: contiguous voiced runs on one semitone
    runs = []; s = None
    for i in range(len(midi)+1):
        n = round(midi[i]-off) if i < len(midi) and ok[i] else None
        if s is not None and (n != note):
            runs.append((s, i, note)); s = None
        if s is None and n is not None: s, note = i, n
    held = [(a, b, n) for a, b, n in runs if (b-a)*dt > 0.15]
    R["held_notes"] = len(held)
    R["wobble_cents_median"] = float(np.median([np.std((midi[a:b]-off-n)*100) for a, b, n in held])) if held else None
    # vibrato: strongest 4-8 Hz swing inside notes held > 0.4 s
    vib = []
    for a, b, n in held:
        if (b-a)*dt > 0.4:
            seg = (midi[a:b]-off-n)*100; seg = seg-seg.mean()
            sp = np.abs(np.fft.rfft(seg*np.hanning(len(seg))))*4/len(seg); fr = np.fft.rfftfreq(len(seg), dt)
            band = (fr >= 4) & (fr <= 8)
            if band.any(): vib.append(float(sp[band].max()))
    R["vibrato_cents_median"] = float(np.median(vib)) if vib else None
    # settle: adjacent plateaus on different notes with no gap -> frames before the new one is within 20 cents
    st = []; glide = []
    for (a, b, n), (c2, d, n2) in zip(runs, runs[1:]):
        if c2 == b and n2 != n and (b-a)*dt > 0.06 and (d-c2)*dt > 0.06:
            seg = np.abs((midi[c2:d]-off-n2)*100); k = 0
            while k < len(seg) and seg[k] > 20: k += 1
            # and frames of the OLD run's end that had already left by 20 cents
            pre = np.abs((midi[a:b]-off-n)*100); j = 0
            while j < len(pre) and pre[-1-j] > 20: j += 1
            st.append((k+j)*dt*1000)
    R["note_changes"] = len(st); R["settle_ms_median"] = float(np.median(st)) if st else None
    R["settle_ms_p75"] = float(np.percentile(st, 75)) if st else None
    return R

def echo(x, sr, lo=0.06, hi=1.5):
    """returns peaks of the autocorrelation ENVELOPE (L, R, and L->R / R->L for ping-pong), 700-3500 Hz band."""
    sos = ss.butter(4, [700, 3500], btype="band", fs=sr, output="sos")
    L = ss.sosfilt(sos, x[:, 0]); Rr = ss.sosfilt(sos, x[:, -1]); M = (L+Rr)/2
    out = {}
    for name, a, b in (("mid", M, M), ("L>R", L, Rr), ("R>L", Rr, L), ("L", L, L), ("R", Rr, Rr)):
        n = len(a); nf = 1 << int(np.ceil(np.log2(2*n)))
        A = np.fft.rfft(a, nf); B = np.fft.rfft(b, nf)
        cc = np.fft.irfft(np.conj(A)*B, nf)[:int(hi*sr)]          # b delayed against a
        cc /= np.sqrt(np.sum(a*a)*np.sum(b*b))+1e-12
        env = np.abs(ss.hilbert(cc))
        k = int(0.004*sr); env = np.convolve(env, np.ones(k)/k, mode="same")
        lag = np.arange(len(env))/sr; sel = lag >= lo
        base = np.median(env[sel])
        pk, pr = ss.find_peaks(env[sel], distance=int(0.02*sr), prominence=base*1.5)
        rows = sorted(((float(lag[sel][i]), float(env[sel][i]), float(p)) for i, p in zip(pk, pr["prominences"])), key=lambda r: -r[2])[:8]
        out[name] = {"floor": float(base), "peaks": [{"lag_s": round(l, 4), "level": round(v, 4), "over_floor_x": round(v/base, 1)} for l, v, p in rows]}
    return out

def tails(mono, sr):
    hop = 0.01; n = int(sr*hop); k = len(mono)//n
    e = 20*np.log10(np.sqrt(np.mean(mono[:k*n].reshape(k, n)**2, axis=1))+1e-9)
    sm = np.convolve(e, np.ones(5)/5, mode="same"); top = np.percentile(sm, 95); rows = []
    i = 10
    while i < len(sm)-200:
        # local maximum that is loud, followed by >= 0.5 s with nothing coming back above (peak - 6)
        if sm[i] > top-8 and sm[i] == sm[i-10:i+60].max():
            seg = sm[i:i+300]; back = np.where(seg[30:] > seg[30:60].max()+3)[0]
            end = 30+back[0] if len(back) else len(seg)
            if end > 80:
                s2 = seg[20:end]; tt = np.arange(len(s2))*hop
                # fit only down to 35 dB under the start (above the stem's floor)
                keep = s2 > s2[0]-35
                if keep.sum() > 50:
                    sl, ic = np.polyfit(tt[keep], s2[keep], 1)
                    if sl < -4: rows.append({"at_s": round(i*hop, 2), "fit_s": round(float(keep.sum()*hop), 2), "db_per_s": round(float(sl), 1), "rt60_s": round(float(-60/sl), 2)})
            i += 60
        else: i += 1
    return rows

if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    p = args[0]; a = float(args[1]) if len(args) > 1 else None; d = float(args[2]) if len(args) > 2 else None
    x, sr = load(p, a, d)
    if "--echo-control" in sys.argv:           # plant a 0.31 s echo, 10 dB down, ping-ponged
        k = int(0.31*sr); y = np.repeat(x.mean(axis=1)[:, None], 2, axis=1).copy(); dry = y[:, 0].copy()
        y[k:, 1] += 0.316*dry[:-k]; y[2*k:, 0] += 0.1*dry[:-2*k]; x = y
    mono = x.mean(axis=1); R = {"file": p.split("/")[-1], "from_s": a, "seconds": len(mono)/sr}
    if "--no-tune" not in sys.argv:
        t, midi, ok, dt = pitch(mono, sr); R["tune"] = tune_stats(t, midi, ok, dt)
    R["echo"] = echo(x, sr)
    tl = tails(mono, sr); R["tails_n"] = len(tl)
    if tl: R["tail_rt60_median_s"] = float(np.median([r["rt60_s"] for r in tl])); R["tails"] = tl[:40]
    print(json.dumps(R, indent=None))
