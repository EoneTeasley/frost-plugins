#!/usr/bin/env python3
"""A render read with the SAME meters as the record (measure2.py tune + echo, measure_song.py width + bands), plus
the fall of the tail after the voice stops (the render has silence appended, so this one is a clean reading).
usage: tools/py.sh tools/compare_render.py <render.wav> <voice_seconds> [--no-tune]"""
import sys, json, numpy as np, soundfile as sf
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import measure2 as m2, measure_song as ms
p = sys.argv[1]; voice_s = float(sys.argv[2])
x, sr = sf.read(p, always_2d=True); x = x.astype(np.float64)
if x.shape[1] == 1: x = np.repeat(x, 2, axis=1)
body = x[:int(voice_s*sr)]; mono = body.mean(axis=1)
R = {"file": p.split("/")[-1]}
if "--no-tune" not in sys.argv:
    t, midi, ok, dt = m2.pitch(mono, sr); R["tune"] = m2.tune_stats(t, midi, ok, dt)
R["echo"] = {k: v["peaks"][:5] for k, v in m2.echo(body, sr).items() if k in ("mid", "L>R", "R>L")}
w = [r for r in ms.width(body, sr) if r]; R["lr_corr"] = [r["lr_corr"] for r in w]; R["side_minus_mid_db"] = [r["side_minus_mid_db"] for r in w]
b = [r for r in ms.bands(mono, sr) if r]; R["lo5_hz"] = [round(r["lo5_hz"]) for r in b]; R["hi95_hz"] = [round(r["hi95_hz"]) for r in b]
R["band_2k_4k_db"] = [r["2000-4000"] for r in b]; R["band_4k_8k_db"] = [r["4000-8000"] for r in b]
if len(x) - int(voice_s*sr) > sr:
    # tail: level every 50 ms after the voice stops; RT60 from the straight part between -5 and -35 dB of its start
    tail = x[int(voice_s*sr):].mean(axis=1); side = (x[int(voice_s*sr):, 0]-x[int(voice_s*sr):, 1])/2
    k = int(0.05*sr); n = len(tail)//k
    e = 10*np.log10(np.mean(tail[:n*k].reshape(n, k)**2, axis=1)+1e-14); es = 10*np.log10(np.mean(side[:n*k].reshape(n, k)**2, axis=1)+1e-14)
    sm = np.convolve(e, np.ones(5)/5, mode="same"); ref = sm[2]; sel = (sm < ref-5) & (sm > ref-35); idx = np.where(sel)[0]
    if len(idx) > 6:
        sl = np.polyfit(idx*0.05, sm[idx], 1)[0]; R["tail_rt60_s"] = round(float(-60/sl), 2)
    R["tail_level_db_every_half_s"] = [round(float(v-ref), 1) for v in sm[2::10][:12]]
    R["tail_side_minus_mid_db"] = round(float(np.median(es[4:40]-e[4:40])), 1)
    import scipy.signal as ss
    f, pw = ss.welch(tail[:int(2*sr)], sr, nperseg=8192); R["tail_above_2500_db"] = round(float(10*np.log10(pw[f > 2500].sum()/pw.sum())), 1)

print(json.dumps(R))
