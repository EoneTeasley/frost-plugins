"""rx.py -- a record's drums + 808 as a Frost Trap rhythm, v2 (2026-11-23).

v1 (tools/from_song.py) clustered every drum onset by sound and dropped clusters it could not name, took the loop from
wherever the drum stem repeated most (YuNg BrAtZ's intro, Crank That's snaps-only verse, A Milli's no-808 half), and split
the 808 wherever its pitch moved (31 notes in 4 bars of Ice Cream Paint Job). Its 808 also played in C: the rhythm never
carried its key. v2:
  * the loop is named by hand from a bar map (every part of the beat playing) and its length is the beat's own cycle
  * each drum is read from its own band of the drum stem (kick 30-150 Hz, snare/clap 1-5 kHz, hats 7-16 kHz), so a layered
    hit counts as each of its drums and nothing is "unnamed"
  * a hat onset that lands on a snare is the snare's own top end, not a hat
  * hits snap to the 16th; a hat may sit on a 32nd or a 16th triplet when that is nearer (trap rolls)
  * a hit is kept where it plays in at least half the repeats of the loop
  * the 808: a note only where the bass stem's low end really re-attacks (+6 dB in 45 ms), its pitch the pYIN median of
    its body (25-110 Hz fundamental only: no melody leak), its end where it falls 15 dB or the next note starts
  * the root (MIDI note) is written out, so the plugin can play the 808 at the record's pitch

python rx.py KEY --bpm B --t0 S --bars L --repeats 9,17,25 [--name N] [--out DIR]
"""
import argparse, json, os, numpy as np, librosa
from collections import Counter, defaultdict

ap = argparse.ArgumentParser()
ap.add_argument("key"); ap.add_argument("--bpm", type=float, required=True); ap.add_argument("--t0", type=float, required=True)
ap.add_argument("--bars", type=int, default=4); ap.add_argument("--repeats", required=True)
ap.add_argument("--stems", default=None); ap.add_argument("--out", default="rx"); ap.add_argument("--name", default=None)
ap.add_argument("--keep", type=float, default=0.5, help="share of repeats a hit must play in")
ap.add_argument("--no-808", action="store_true"); ap.add_argument("--808-from", type=int, default=None, help="take the 808 from this repeat only")
ap.add_argument("--clap", action="store_true", help="the backbeat is a clap, not a snare")
ap.add_argument("--snap", action="store_true", help="the backbeat is a finger snap")
ap.add_argument("--rim", action="store_true", help="also read a low-mid tick (150-600 Hz) as the rim lane")
ap.add_argument("--tilt", type=float, default=None, help="force the snare/hat tilt cut (dB)")
a = ap.parse_args()
PPQ = 96; beat = 60 / a.bpm; barlen = 4 * beat; L = a.bars; LT = L * 4 * PPQ
reps = [int(x) for x in a.repeats.split(",")]
stems = a.stems or f"rec/songs/out/{a.key}/stems"
os.makedirs(a.out, exist_ok=True)
SR = 44100; H = 128; fps = SR / H

def tick_of(t, r):  # seconds -> ticks into the loop, for repeat r (1-based bar)
    return (t - (a.t0 + (r - 1) * barlen)) / beat * PPQ

# ---------------- drums
y, _ = librosa.load(os.path.join(stems, "drums.wav"), sr=SR, mono=True)
S = np.abs(librosa.stft(y, n_fft=2048, hop_length=H)); f = librosa.fft_frequencies(sr=SR, n_fft=2048)
def band(lo, hi): return S[(f >= lo) & (f < hi)].sum(0)
BANDS = {"kick": (30, 150), "snare": (1000, 5000), "hat": (7000, 16000)}
env = {k: band(*v) for k, v in BANDS.items()}
lowmid = band(150, 600)

def onsets(e, thr_db):
    """Attack times in one band: frames where the log level jumps >= thr_db within 3 frames, above a floor."""
    d = 20 * np.log10(e + 1e-9); floor = np.percentile(d, 99) - 30
    rise = d - np.minimum.reduce([np.roll(d, k) for k in (1, 2, 3, 4)])
    pk = librosa.util.peak_pick(rise, pre_max=3, post_max=3, pre_avg=6, post_avg=3, delta=0.5, wait=int(0.045 * fps))
    pk = [p for p in pk if rise[p] >= thr_db and d[min(len(d) - 1, p + 2)] > floor]
    out = []
    for p in pk:  # the attack: where the level is closest to its local peak's -6 dB on the way up (not backtracked)
        top = p + np.argmax(d[p:p + 6]); q = top
        while q > p - 4 and d[q - 1] > d[top] - 6: q -= 1
        out.append((q * H / SR, d[top], top))
    return out, d

# every attack in the drum stem (any band), then what it is by the shape of its sound at the attack
dl = {k: 20 * np.log10(e + 1e-9) for k, e in env.items()}
if a.rim: dl["lowmid"] = 20 * np.log10(lowmid + 1e-9)
cand = set()
for k, thr in (("kick", 6), ("snare", 4), ("hat", 2.5)):
    o, _ = onsets(env[k], thr); cand.update(p for _, _, p in o)
if a.rim: o, _ = onsets(lowmid, 6); cand.update(p for _, _, p in o)
cand = sorted(cand); merged = []
for p in cand:
    if merged and p - merged[-1] <= int(0.02 * fps): continue
    merged.append(p)
p99 = {k: np.percentile(v, 99.5) for k, v in dl.items()}
feat = []
for p in merged:
    if p < 6 or p + 6 >= len(dl["kick"]): continue
    rise = {k: dl[k][p:p + 5].max() - dl[k][p - 5:p - 1].mean() for k in dl}
    post = {k: dl[k][p:p + 5].max() - p99[k] for k in dl}
    feat.append((p, rise, post))
# tilt: the middle against the top at the attack, both relative to their own loudest hits in the song
tilts = np.array([f[2]["snare"] - f[2]["hat"] for f in feat if max(f[1]["snare"], f[1]["hat"]) >= 2.5])
# split the tilt in two where it best separates (Otsu); hats are the top-heavy side
ts = np.sort(tilts); best, cut = -1, 0
for c in np.linspace(ts[5], ts[-5], 200):
    lo_, hi_ = ts[ts < c], ts[ts >= c]
    if len(lo_) < 3 or len(hi_) < 3: continue
    v = len(lo_) * len(hi_) * (lo_.mean() - hi_.mean()) ** 2
    if v > best: best, cut = v, c
if a.tilt is not None: cut = a.tilt
h_, e_ = np.histogram(tilts, bins=24)
print("tilt (mid - top, dB) histogram:", " ".join(f"{e_[i]:+.0f}:{h_[i]}" for i in range(24)), f" -> cut {cut:+.1f}")
lane_hits = {"kick": [], "snare": [], "hat": [], "ohat": [], "rim": []}
dh = dl["hat"]
def is_open(p): q = p + int(0.12 * fps); return q < len(dh) and dh[q] > dh[p:p + 5].max() - 10
for p, rise, post in feat:
    t = p * H / SR
    if rise["kick"] >= 6 and post["kick"] >= -20: lane_hits["kick"].append((t, post["kick"], p))
    if a.rim and rise["lowmid"] >= 6 and post["lowmid"] >= -24 and rise["kick"] < 6 and max(rise["snare"], rise["hat"]) < 4: lane_hits["rim"].append((t, post["lowmid"], p)); continue
    if max(rise["snare"], rise["hat"]) < 2.5: continue
    tilt = post["snare"] - post["hat"]
    if tilt >= cut and post["snare"] >= -24: lane_hits["snare"].append((t, post["snare"], p))
    elif tilt < cut and post["hat"] >= -30: lane_hits["ohat" if is_open(p) else "hat"].append((t, post["hat"], p))

def snap(tk, lane):
    g16 = round(tk / 24) * 24
    if lane in ("hat", "ohat"):
        cands = [g16, round(tk / 12) * 12, round(tk / 32) * 32]
        best = min(cands, key=lambda c: (abs(c - tk), c != g16))
        return best if abs(best - tk) < abs(g16 - tk) - 3 else g16
    return g16

# bar 1 is refitted on this loop's own kicks and snares: the median offset from the 16th grid moves t0
offs = []
for lane in ("kick", "snare"):
    for t, v, _ in lane_hits[lane]:
        for r in reps:
            tk = tick_of(t, r)
            if -12 <= tk < LT - 12: offs.append((tk - round(tk / 24) * 24) / PPQ * beat)
if len(offs) >= 6 and abs(np.median(offs)) > 0.002:
    print(f"  bar 1 moved {np.median(offs) * 1000:+.1f} ms (the loop's kicks and snares sat off the grid by that much)")
    a.t0 += float(np.median(offs))
count = defaultdict(list); offsets = defaultdict(list)
for lane, hs in lane_hits.items():
    for t, v, _ in hs:
        for r in reps:
            tk = tick_of(t, r)
            if -12 <= tk < LT - 12:
                g = snap(tk, lane) % LT; count[(lane, g)].append(v); offsets[lane].append((tk - snap(tk, lane)) / PPQ * beat * 1000)
need = max(1, int(np.ceil(a.keep * len(reps) - 1e-9)))
ev = []; optional = []
for (lane, g), vs in sorted(count.items(), key=lambda kv: kv[0][1]):
    n = len(set(range(len(vs))))  # each repeat contributes at most one hit per slot in practice
    n = min(len(vs), len(reps))
    row = (lane, g, n, float(np.median(vs)))
    (ev if n >= need else optional).append(row)
# velocities: each lane's median level against that lane's loudest kept slot, 12 dB of range
out_ev = []
back = "clap" if a.clap else "snap" if a.snap else "snare"
for lane in ("kick", "snare", "hat", "ohat", "rim"):
    rows = [r for r in ev if r[0] == lane]
    if not rows: continue
    top = max(r[3] for r in rows)
    for _, g, n, v in rows:
        vel = int(np.clip(127 + (v - top) / 12 * 60, 45, 127))
        out_ev.append({"lane": back if lane == "snare" else lane, "tick": int(g), "vel": vel, "pitch": 0, "len": 0, "n": n})
# a hat and an open hat on the same slot: keep the open one
oh = {e["tick"] for e in out_ev if e["lane"] == "ohat"}
out_ev = [e for e in out_ev if not (e["lane"] == "hat" and e["tick"] in oh)]

# ---------------- 808
root = None; notes = []; bass_abs = []
if not a.no_808:
    SRb = 22050; Hb = 256; fb = SRb / Hb
    yb, _ = librosa.load(os.path.join(stems, "bass.wav"), sr=SRb, mono=True)
    B = np.abs(librosa.stft(yb, n_fft=4096, hop_length=Hb)); fq = librosa.fft_frequencies(sr=SRb, n_fft=4096)
    lo = 20 * np.log10(B[(fq >= 25) & (fq < 150)].sum(0) + 1e-9); floor = np.percentile(lo, 97) - 22
    rise = lo - np.minimum.reduce([np.roll(lo, k) for k in (1, 2, 3, 4)])
    cand8 = [p for p in librosa.util.peak_pick(rise, pre_max=2, post_max=2, pre_avg=4, post_avg=2, delta=0.5, wait=int(beat / 4 * fb * 0.8))
             if rise[p] >= 2.5 and lo[min(len(lo) - 1, p + 2)] > floor]
    # the 4096-point frames above smear an attack ~90 ms early (Crank That read 0.91 for a note on beat 1): each attack is
    # placed again on a short (46 ms) window, at its steepest rise
    B2 = np.abs(librosa.stft(yb, n_fft=1024, hop_length=64)); fq2 = librosa.fft_frequencies(sr=SRb, n_fft=1024)
    e2 = 20 * np.log10(B2[(fq2 >= 20) & (fq2 < 160)].sum(0) + 1e-9); f2 = SRb / 64
    def refine(t_):
        i0 = max(2, int((t_ - 0.04) * f2)); i1 = min(len(e2), int((t_ + 0.2) * f2))
        if i1 - i0 < 4: return t_
        dd = e2[i0 + 2:i1] - e2[i0:i1 - 2]; return (i0 + 1 + int(np.argmax(dd))) / f2
    per_rep = []
    use = [getattr(a, "808_from")] if getattr(a, "808_from") else reps
    for r in use:
        w0 = a.t0 + (r - 1) * barlen; w1 = w0 + L * barlen
        s0, s1 = int(max(0, w0 - 0.5) * SRb), int(min(len(yb), (w1 + 0.5) * SRb))
        f0, vf, _ = librosa.pyin(yb[s0:s1], fmin=25, fmax=110, sr=SRb, frame_length=4096, hop_length=Hb)
        tp = s0 / SRb + np.arange(len(f0)) * Hb / SRb
        mids = librosa.hz_to_midi(np.where(np.isnan(f0), 1.0, f0)); mids[np.isnan(f0)] = np.nan
        # an attack: a jump of 6 dB, or a smaller one (2.5 dB) where the pitch also steps a semitone (a legato 808 line)
        def pitch_at(t_, a_, b_):
            m_ = (tp >= t_ + a_) & (tp < t_ + b_); v_ = mids[m_]; v_ = v_[~np.isnan(v_)]; return np.median(v_) if len(v_) >= 2 else np.nan
        ats = []
        for p in cand8:
            t_ = p * Hb / SRb
            if not (w0 - 0.4 <= t_ < w1 - 0.02): continue
            if rise[p] >= 6: ats.append(t_); continue
            pb, pa = pitch_at(t_, -0.12, -0.02), pitch_at(t_, 0.03, 0.12)
            if not np.isnan(pb) and not np.isnan(pa) and abs(pa - pb) >= 0.8: ats.append(t_)
        ats = sorted(set(refine(t) for t in ats))
        # a note sounding across the loop start (held from before) begins the loop at tick 0
        lvl0 = lo[int(w0 * fb)]
        if lvl0 > floor + 6 and not any(abs(t - w0) < 0.05 for t in ats): ats = [w0] + ats
        held = {w0} if ats and ats[0] == w0 else set()   # no attack of its own: never the note the kit is cut from
        rn = []
        for i, t in enumerate(ats):
            nxt = ats[i + 1] if i + 1 < len(ats) else w1 + 2
            p0 = int(t * fb); pk = lo[p0:p0 + 6].max(); q = p0 + 3
            while q < len(lo) and q * Hb / SRb < nxt and lo[q] > pk - 15: q += 1
            end = min(q * Hb / SRb, nxt)
            m = (tp >= t + 0.05) & (tp < min(end, t + 0.35)); body = mids[m]; body = body[~np.isnan(body)]; bodyf = body.copy()
            if len(body) < 3: continue
            pitch = int(round(np.median(body))); bass_abs.append([float(t), float(end), float(np.median(body)), int(t not in held)])
            st = tick_of(t, r); en = tick_of(end, r)
            if st < -24: st = 0  # held over from before the loop
            raw = max(0.0, st); st = max(0, round(st / 24) * 24); ln = max(24, round((en - raw) / 12) * 12)
            if st >= LT: continue
            rn.append([st, pitch, min(ln, LT - st), raw])
        per_rep.append(rn)
        if os.environ.get("RXDEBUG808"): print("   rep", r, [(round(x[3]/96,2), x[1], round(x[2]/96,2)) for x in rn], "attacks", [round(tick_of(t, r)/96, 2) for t in ats])
    # a note is kept where at least half the repeats start one there; its pitch and length are their medians
    # its start is the median of the repeats' own starts (an 808 that lands 40 ms ahead of the beat keeps doing so)
    slot = defaultdict(list)
    for rn in per_rep:
        for st, p, ln, raw in rn: slot[st].append((p, ln, raw))
    need8 = max(1, int(np.ceil(a.keep * len(per_rep) - 1e-9)))
    for st in sorted(slot):
        v = slot[st]
        if len(v) < need8: continue
        pc = Counter(p for p, _, _ in v).most_common(1)[0][0]
        lns = [ln for p, ln, _ in v if p == pc]; at = int(round(np.median([raw for p, _, raw in v if p == pc])))
        notes.append([at if abs(at - st) <= 10 else st, pc, int(np.median(lns))])
    for i in range(len(notes) - 1):  # end each note at the next one (no stacked tails unless it is a slide)
        notes[i][2] = min(notes[i][2], notes[i + 1][0] - notes[i][0])
    if notes:
        w = Counter(); [w.update({p % 12: ln}) for _, p, ln in notes]
        pc = w.most_common(1)[0][0]; med = np.median([p for _, p, _ in notes]); root = int(pc + 12 * round((med - pc) / 12))
        for st, p, ln in notes: out_ev.append({"lane": "b808", "tick": int(st), "vel": 110, "pitch": int(p - root), "len": int(ln)})
out_ev.sort(key=lambda e: (e["tick"], e["lane"]))

# ---------------- report
lanes = ["kick", back, "hat", "ohat"] + (["rim"] if a.rim else [])
lines = [f"{a.name or a.key}: {a.bpm} BPM, bar 1 at {a.t0:.3f} s, loop {L} bars, repeats {reps} (a hit kept if in >= {need})"]
for ln in lanes:
    for b_ in range(L):
        row = ["-"] * 32
        for e in out_ev:
            if e["lane"] == ln and b_ * 384 <= e["tick"] < (b_ + 1) * 384:
                row[int((e["tick"] - b_ * 384) / 12)] = "X" if e["vel"] > 110 else "x" if e["vel"] > 80 else "."
        lines.append(f"  {ln:6s}{b_ + 1}: " + "|".join("".join(row[i:i + 8]) for i in range(0, 32, 8)))
if notes: lines.append(f"  808 root {librosa.midi_to_note(root, unicode=False)} (MIDI {root}): " + "  ".join(f"{st / 96:.2f}b {librosa.midi_to_note(p, unicode=False)} x{ln / 96:.2f}" for st, p, ln in notes))
opt = [r for r in optional if r[2] >= 2]
if opt: lines.append("  left out (fewer repeats): " + " ".join(f"{('snare' if r[0]=='snare' else r[0])}@{r[1]/96:.2f}b({r[2]}/{len(reps)})" for r in opt))
for ln in ("kick", "snare", "hat"):
    if offsets[ln]: lines.append(f"  {ln} timing vs grid: median {np.median(offsets[ln]):+.1f} ms")
print("\n".join(lines))
json.dump({"name": a.name or a.key, "bpm": a.bpm, "t0": a.t0, "bars": L, "repeats": reps, "root": root, "ev": out_ev,
           "back": back, "hits": {k: [[float(t), float(v)] for t, v, _ in hs] for k, hs in lane_hits.items()},
           "bass_abs": bass_abs}, open(os.path.join(a.out, f"{a.key}.json"), "w"), indent=0)
if os.environ.get("RXDEBUG"):
    r = reps[0]; w0 = a.t0 + (r - 1) * barlen
    for p, rise, post in feat:
        t = p * H / SR
        if w0 <= t < w0 + barlen:
            print(f"  {tick_of(t, r)/24:5.2f}/16  rise k{rise['kick']:+5.1f} s{rise['snare']:+5.1f} h{rise['hat']:+5.1f}  post k{post['kick']:+6.1f} s{post['snare']:+6.1f} h{post['hat']:+6.1f}  tilt {post['snare']-post['hat']:+6.1f}")
