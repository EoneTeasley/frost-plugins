"""kitab.py KEY -- cut the record's own kit (one hit per drum + one 808/bass note), play the rx rhythm with it, and score
the playback against the record, band by band, over every repeat of the loop.

Writes rx/<KEY>.kit/{kick,snare|clap|snap,hat,ohat,bass}.wav + kit.json (bass root pitch), rx/<KEY>.ab.wav (record loop,
then ours), rx/<KEY>.ours.wav, and prints the score. The renderer is the plugin's playback rules: drums one-shot at their
velocity, an open hat cut by a closed one, the bass one voice repitched from its root, let go at its length (30 ms)."""
import json, sys, os, numpy as np, librosa, soundfile as sf

key = sys.argv[1]; d = json.load(open(f"rx/{key}.json"))
stems = f"rec/songs/out/{key}/stems"; SR = 44100
bpm, t0, L, reps = d["bpm"], d["t0"], d["bars"], d["repeats"]; beat = 60 / bpm; barlen = 4 * beat; PPQ = 96
dr, _ = librosa.load(f"{stems}/drums.wav", sr=SR, mono=False); ba, _ = librosa.load(f"{stems}/bass.wav", sr=SR, mono=False)
drm = dr.mean(0); bam = ba.mean(0)
out = f"rx/{key}.kit"; os.makedirs(out, exist_ok=True)
MAXLEN = {"kick": 0.9, "snare": 0.45, "hat": 0.12, "ohat": 0.6, "rim": 0.3}
back = d["back"]

def all_onsets():
    t = []
    for k, hs in d["hits"].items(): t += [x for x, _ in hs]
    return np.array(sorted(t))
ON = all_onsets()

def butter(y, lo=None, hi=None):
    from scipy.signal import butter as bt, sosfiltfilt
    if lo: y = sosfiltfilt(bt(4, lo, "hp", fs=SR, output="sos"), y)
    if hi: y = sosfiltfilt(bt(4, hi, "lp", fs=SR, output="sos"), y)
    return y

kit = {}
for lane, src in (("kick", "kick"), (back, "snare"), ("hat", "hat"), ("ohat", "ohat"), ("rim", "rim")):
    hs = d["hits"].get(src, [])
    if not hs: continue
    vs = np.array([v for _, v in hs]); typical = np.median(vs[vs >= np.percentile(vs, 50)]) if len(vs) > 3 else vs.max()
    best, bs = None, -1e9
    for t, v in hs:
        later = ON[ON > t + 0.01]; gap = (later[0] - t) if len(later) else 2.0
        earlier = ON[ON < t - 0.005]; pre = (t - earlier[-1]) if len(earlier) else 2.0
        # a clean, typical hit: a long gap after, a quiet run-up before, close to the lane's usual loudness
        score = min(gap, MAXLEN[src]) * 4 + min(pre, 0.2) - abs(v - typical) / 6
        if score > bs: bs, best = score, (t, gap)
    t, gap = best; n0 = int((t - 0.004) * SR); n = int(min(gap - 0.004, MAXLEN[src]) * SR)
    seg = dr[:, n0:n0 + n].copy()
    if src in ("hat", "ohat"): seg = np.stack([butter(c, lo=2500) for c in seg])
    if src == "snare": seg = np.stack([butter(c, lo=90) for c in seg])
    if lane in ("snap", "clap"): seg = np.stack([butter(c, lo=400) for c in seg])   # a snap cut over an 808 carries its low end
    fade = min(len(seg[0]) // 3, int(0.012 * SR)); seg[:, -fade:] *= np.linspace(1, 0, fade)
    seg[:, :int(0.002 * SR)] *= np.linspace(0, 1, int(0.002 * SR))
    kit[lane] = seg; sf.write(f"{out}/{lane}.wav", seg.T, SR, subtype="FLOAT")
    print(f"  {lane:6s} cut at {t:7.3f}s, {seg.shape[1] / SR * 1000:4.0f} ms (gap to the next hit {gap * 1000:.0f} ms)")

bass_root = None
if d.get("bass_abs"):
    # the longest note that starts on an attack of its own (a note held over a loop start has none), cut 25 ms before the next
    # each note ends 25 ms before the next jump of 5 dB inside it (an attack the note reader merged in, Crank That), and the
    # pick prefers a note that opens with the record's own hit (a peak 3 dB over its body) and is long
    lv = 20 * np.log10(librosa.feature.rms(y=bam, frame_length=1024, hop_length=220)[0] + 1e-9); fr = SR / 220
    def shaped(n_):
        t_, e_ = n_[0], min(n_[1], n_[0] + 8.0); i0 = int(t_ * fr); i1 = int(e_ * fr)
        for i in range(i0 + int(0.15 * fr), i1 - 3):
            if lv[i + 3] - lv[i] >= 5: e_ = i / fr - 0.025; break
        body = np.median(lv[i0 + int(0.15 * fr):max(i0 + int(0.16 * fr), int(e_ * fr))]) if e_ - t_ > 0.2 else lv[i0]
        spike = lv[i0:i0 + int(0.1 * fr)].max() - body
        # and a note the rhythm actually plays (Right Thurr's longest clean note was a B1 its loop never uses)
        played = [d["root"] + e["pitch"] for e in d["ev"] if e["lane"] == "b808"] if d.get("root") is not None else []
        off = min([abs(n_[2] - p) for p in played], default=0)
        # long enough for the longest note the rhythm holds (Look At Me!'s 808 is one note for 4 bars: a 2.2 s cut died at beat 5)
        need = max([e["len"] for e in d["ev"] if e["lane"] == "b808"], default=0) / PPQ * beat
        return (min(e_ - t_, max(2.5, min(need, 8.0))) * (1 if need <= 2.5 else 2) + (1.0 if spike >= 3 else 0) - (2.0 if off > 0.7 else 0), t_, e_, n_[2])
    notes = sorted([shaped(n_) for n_ in d["bass_abs"] if len(n_) < 4 or n_[3]], key=lambda x: -x[0])
    _, t, e, pf = notes[0]
    need = max([ev["len"] for ev in d["ev"] if ev["lane"] == "b808"], default=0) / PPQ * beat
    if need > e - t + 0.3:
        # a note held longer than any clean cut (Look At Me!: 16 beats, the drone carries jumps the note reader merged):
        # the longest unbroken run of the bass stem that starts on a rise and stays within 20 dB of its level, at the root
        top = np.percentile(lv, 99); on = lv > top - 20; best = (0, 0)
        i = 0
        while i < len(on):
            if on[i]:
                j = i
                while j < len(on) and on[j]: j += 1
                if (j - i) / fr > best[1] - best[0] and i > 0 and lv[i] - lv[max(0, i - 3)] >= 6: best = (i / fr, j / fr)
                i = j
            else: i += 1
        if best[1] - best[0] > e - t:
            t, e = best[0], min(best[1] - 0.01, best[0] + min(8.0, need + 0.2))
            yb = bam[int((t + 0.1) * SR):int(min(e, t + 1.0) * SR)]
            f0, _, _ = librosa.pyin(yb, fmin=25, fmax=110, sr=SR, frame_length=4096); pf = float(np.nanmedian(librosa.hz_to_midi(f0)))
            print(f"  (held note: the longest unbroken 808 run, {e - t:.1f} s)")
    seg = ba[:, int((t - 0.004) * SR):int(e * SR)].copy(); fade = int(0.03 * SR); seg[:, -fade:] *= np.linspace(1, 0, fade)
    seg[:, :int(0.002 * SR)] *= np.linspace(0, 1, int(0.002 * SR))
    kit["bass"] = seg; bass_root = pf; sf.write(f"{out}/bass.wav", seg.T, SR, subtype="FLOAT")
    print(f"  bass   cut at {t:7.3f}s, {seg.shape[1] / SR * 1000:4.0f} ms, pitch {librosa.midi_to_note(pf, unicode=False, cents=True)}")
json.dump({"bass_root": bass_root, "lanes": sorted(kit)}, open(f"{out}/kit.json", "w"))

def render(ev, nbars, root):
    n = int(nbars * barlen * SR) + SR; y = np.zeros((2, n)); voice = None
    loopT = L * barlen; reps_ = int(round(nbars / L))
    evs = sorted([(r * loopT + e["tick"] / PPQ * beat, e) for r in range(reps_) for e in ev], key=lambda x: x[0])
    ohat_end = [None]
    bass = [(t, e) for t, e in evs if e["lane"] == "b808"]
    for t, e in evs:
        if e["lane"] == "b808" or e["lane"] not in kit: continue
        s = kit[e["lane"]] * (e["vel"] / 127) ** 1.5; i = int(t * SR)
        if e["lane"] == "hat" and ohat_end[0] is not None and ohat_end[0][0] > i:  # a closed hat cuts the open one
            a_, b_ = ohat_end[0]; c = i; f = min(int(0.005 * SR), b_ - c)
            if f > 0: y[:, c:c + f] -= ohat_end[0][2][:, c - a_:c - a_ + f] * np.linspace(0, 1, f); y[:, c + f:b_] -= ohat_end[0][2][:, c + f - a_:b_ - a_]
        m = min(s.shape[1], n - i); y[:, i:i + m] += s[:, :m]
        if e["lane"] == "ohat": ohat_end[0] = (i, i + m, s[:, :m])
    if "bass" in kit and root is not None and bass_root is not None:
        src = kit["bass"]
        for k, (t, e) in enumerate(bass):
            ratio = 2 ** ((root + e["pitch"] - bass_root) / 12)
            ln = e["len"] / PPQ * beat; nxt = bass[k + 1][0] if k + 1 < len(bass) else 1e9
            ln = min(ln, nxt - t); m = int(min(ln + 0.03, src.shape[1] / SR / ratio) * SR)
            pos = np.arange(m) * ratio; v = np.stack([np.interp(pos, np.arange(src.shape[1]), c) for c in src])
            rel = int(0.03 * SR); v[:, -rel:] *= np.linspace(1, 0, rel)[None, : v.shape[1]] if v.shape[1] >= rel else 1
            i = int(t * SR); mm = min(m, n - i); y[:, i:i + mm] += v[:, :mm] * (e["vel"] / 110)
    return y

nb = L * 2
ours = render(d["ev"], nb, d.get("root"))[:, :int(nb * barlen * SR)]
sf.write(f"rx/{key}.ours.wav", ours.T, SR)
r0 = reps[0]; a0 = int((t0 + (r0 - 1) * barlen) * SR); rec = (dr + ba)[:, a0:a0 + int(nb * barlen * SR)]
gap = np.zeros((2, int(0.6 * SR)))
peak = max(abs(rec).max(), abs(ours).max()) + 1e-9
sf.write(f"rx/{key}.ab.wav", np.concatenate([rec, gap, ours], 1).T / peak * 0.9, SR)

# ---- score: band onsets of ours (one loop) against each repeat of the record
def band_onsets(y, lo, hi):
    S = np.abs(librosa.stft(y, n_fft=2048, hop_length=128)); f = librosa.fft_frequencies(sr=SR, n_fft=2048)
    e = 20 * np.log10(S[(f >= lo) & (f < hi)].sum(0) + 1e-9); fl = np.percentile(e, 99) - 30
    rise = e - np.minimum.reduce([np.roll(e, k) for k in (1, 2, 3, 4)])
    pk = librosa.util.peak_pick(rise, pre_max=3, post_max=3, pre_avg=6, post_avg=3, delta=0.5, wait=int(0.05 * SR / 128))
    return np.array([p * 128 / SR for p in pk if rise[p] >= 5 and e[min(len(e) - 1, p + 2)] > fl])
loopn = int(L * barlen * SR)
bands = {"low (kick/808)": (30, 150), "mid (snare/clap)": (1000, 5000), "top (hats)": (7000, 16000)}
print(f"  score: ours (one loop) against the record's repeats {reps} -- hits within 30 ms, both ways")
o1 = ours.mean(0)[:loopn]
for bn, (lo, hi) in bands.items():
    mine = band_onsets(o1, lo, hi); F = []
    for r in reps:
        a0 = int((t0 + (r - 1) * barlen) * SR); rr = band_onsets((drm + bam)[a0:a0 + loopn], lo, hi)
        if len(rr) == 0 and len(mine) == 0: F.append(1.0); continue
        if len(rr) == 0 or len(mine) == 0: F.append(0.0); continue
        p = np.mean([np.min(abs(rr - x)) < 0.03 for x in mine]); q = np.mean([np.min(abs(mine - x)) < 0.03 for x in rr])
        F.append(2 * p * q / (p + q + 1e-9))
    print(f"    {bn:18s} F {np.mean(F):.2f}  (per repeat {' '.join(f'{x:.2f}' for x in F)}; ours {len(mine)} hits)")
# ceiling: the record's first repeat scored against its other repeats the same way (how alike the record is to itself)
r0 = reps[0]; a0 = int((t0 + (r0 - 1) * barlen) * SR); first = (drm + bam)[a0:a0 + loopn]
print("  ceiling (the record's first repeat against the others):")
for bn, (lo, hi) in bands.items():
    mine = band_onsets(first, lo, hi); F = []
    for r in reps[1:]:
        a1 = int((t0 + (r - 1) * barlen) * SR); rr = band_onsets((drm + bam)[a1:a1 + loopn], lo, hi)
        if len(rr) == 0 or len(mine) == 0: F.append(float(len(rr) == len(mine))); continue
        p = np.mean([np.min(abs(rr - x)) < 0.03 for x in mine]); q = np.mean([np.min(abs(mine - x)) < 0.03 for x in rr]); F.append(2 * p * q / (p + q + 1e-9))
    print(f"    {bn:18s} F {np.mean(F):.2f}")
