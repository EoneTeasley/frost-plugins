"""Transcribe a real song's drums + 808 into Frost Trap's pattern format (2026-11-22).

Why this exists: the 24 "trap-family" beats Frost Trap shipped on 2026-11-20 were typed by hand from a guess
at each style, and he heard it: "many of the trap drum beats are off". Every beat now comes from a record.

    python from_song.py OUT_DIR --name "Look at Me" --style XXX --song "XXXTENTACION - Look At Me!"
                        [--bars-loop 4] [--from-bar N] [--clap] [--snap] [--no-808]

OUT_DIR holds stems/{drums,bass}.wav (Demucs) and align.json (tools/grid_song.py: exact tempo + a 16th phase).

How (v2, after v1 read every 16th of Crank That as a kick: bass and vocals leak into a Demucs drum stem, and
per-hit thresholds cannot tell leak from a soft kick):
 1. Attack strength per drum = the jump in log energy of its band on the drum stem
      kick 30-110 Hz · snare/clap 1-4.5 kHz (+ half its 150-400 Hz body) · hats 7-16 kHz,
    sampled at every 1/24 beat (4 ticks) of every bar.
 2. Beat 1: of the 16 sixteenth phases, the one where the snare sits on 2 & 4 (or on 3, half-time) and the kick
    on 1. Bar 1 = the first bar with drums.
 3. These songs are loops. The loop = the --bars-loop window whose bars recur most (correlation > 0.8) across the
    song; every recurrence is AVERAGED into one profile, so leak (different every bar) sinks and hits (the same
    every repeat) stand. Hits = local peaks of that profile on the 32nd / triplet grid above an Otsu cut on the
    log peak heights, per drum.
 4. A hat at a snare hit is kept only if the hats run through there (hits one hat-step either side): the snare's
    own highs fire the hat band. Open hat = hat band within 12 dB of its attack 90 ms later, no hat in 120 ms.
 5. The 808 = bass stem notes in the loop's first window: note starts, pYIN pitch 45-150 ms in, length to -12 dB
    or the next note; semitones from the most-held pitch class (the key).
Gate (independent of 1-4): the loop's hit times against plain onsets of the drum stem over every averaged window,
both ways, 30 ms; and the same for a control (the old invented beat, FT_CONTROL=path.json) which must score lower.
Writes OUT_DIR/pattern.json and OUT_DIR/report.txt.
"""
import argparse, json, os, sys
from collections import Counter
import numpy as np, librosa

ap = argparse.ArgumentParser()
ap.add_argument("dir"); ap.add_argument("--name", required=True); ap.add_argument("--style", required=True)
ap.add_argument("--song", required=True); ap.add_argument("--bars-loop", type=int, default=4)
ap.add_argument("--from-bar", type=int, default=None, help="1-based bar where the loop starts (default: most repeated)")
ap.add_argument("--clap", action="store_true"); ap.add_argument("--snap", action="store_true")
ap.add_argument("--no-808", action="store_true"); ap.add_argument("--shift16", type=int, default=None, help="force beat 1's 16th phase")
ap.add_argument("--sim", type=float, default=0.8)
a = ap.parse_args()

al = json.load(open(os.path.join(a.dir, "align.json"))); t00, bpm = al["t0"], al["bpm"]
beat = 60 / bpm; PPQ = 96; BAR = 4 * PPQ; U = 4; NPOS = BAR // U          # 96 positions a bar, 4 ticks each
SR, HOP = 44100, 128
y, _ = librosa.load(os.path.join(a.dir, "stems/drums.wav"), sr=SR, mono=True)
S = np.abs(librosa.stft(y, n_fft=2048, hop_length=HOP)); f = librosa.fft_frequencies(sr=SR, n_fft=2048)
tf = librosa.frames_to_time(np.arange(S.shape[1]), sr=SR, hop_length=HOP)
def band(lo, hi): return S[(f >= lo) & (f < hi)].sum(0) + 1e-6
E = {"kick": band(30, 110), "body": band(150, 400), "crack": band(1000, 4500), "hi": band(7000, 16000)}
def jump(e):                                  # rise of log energy over ~12 ms: an attack, not a level
    l = np.log(e); k = 4; d = np.zeros_like(l); d[k:] = l[k:] - l[:-k]; return np.maximum(0, d)
J = {"kick": jump(E["kick"]), "snare": jump(E["crack"]) + 0.5 * jump(E["body"]), "hat": jump(E["hi"])}
LANES = ("kick", "snare", "hat")
dur = len(y) / SR

def sample(lane, t):                           # strongest attack within -6..+12 ms of each grid time
    x = J[lane]; i0 = np.searchsorted(tf, t - 0.006); i1 = np.searchsorted(tf, t + 0.012)
    return np.array([x[a0:max(a0 + 1, a1)].max() if a0 < len(x) else 0 for a0, a1 in zip(i0, i1)])

# ---- every hit of the drum stem, sorted into its drum by its SOUND (v3, 2026-11-22)
# v2 averaged each band's attack over the loop's repeats and still could not tell a distorted 808 kick (its click
# fires the snare band) from a snare. A programmed song replays the same samples, so every hit of one sample
# looks alike: cluster the hits by their spectrum, then name each cluster by its bands relative to the song's
# other clusters (low = kick, crack = snare/clap, highs over the snare's own = hat, highs still ringing = open).
from scipy.cluster.hierarchy import linkage, fcluster
gen_on, gen_st = None, None
oenv = librosa.onset.onset_strength(y=y, sr=SR, hop_length=64)
pk = librosa.onset.onset_detect(onset_envelope=oenv, sr=SR, hop_length=64, units="frames", backtrack=False, delta=0.03)
ot = librosa.frames_to_time(pk, sr=SR, hop_length=64); ost = oenv[pk]
keep = ost >= 0.08 * np.percentile(ost, 95); ot, ost = ot[keep], ost[keep]
M = librosa.power_to_db(librosa.feature.melspectrogram(y=y, sr=SR, n_fft=2048, hop_length=HOP, n_mels=48, fmin=25, fmax=16000))
tm = librosa.frames_to_time(np.arange(M.shape[1]), sr=SR, hop_length=HOP)
def at(t, x, tt, a_, b_):
    i0 = np.searchsorted(tt, t + a_); i1 = max(i0 + 1, np.searchsorted(tt, t + b_)); return x[..., i0:i1]
feat = np.array([np.concatenate([at(t, M, tm, -0.003, 0.03).mean(1), at(t, M, tm, 0.06, 0.12).mean(1)]) for t in ot])
bandv = {k: np.array([at(t, v, tf, -0.003, 0.03).mean() for t in ot]) for k, v in E.items()}
decay = np.array([at(t, E["hi"], tf, 0.08, 0.11).mean() / (at(t, E["hi"], tf, -0.003, 0.03).max() + 1e-9) for t in ot])
Z = (feat - feat.mean(0)) / (feat.std(0) + 1e-6)
ncl = int(np.clip(len(ot) // 25, 4, 14))
lab = fcluster(linkage(Z, "ward"), ncl, "maxclust")
cl = {}
for c in np.unique(lab):
    m = lab == c
    cl[c] = dict(n=int(m.sum()), low=float(np.median(bandv["kick"][m])), crack=float(np.median(bandv["crack"][m])),
                 body=float(np.median(bandv["body"][m])), hi=float(np.median(bandv["hi"][m])), dec=float(np.median(decay[m])))
big = [c for c in cl if cl[c]["n"] >= max(4, 0.02 * len(ot))]
mx = {k: max(cl[c][k] for c in big) for k in ("low", "crack", "hi")}
for c in cl:
    d = cl[c]; d.update(nlow=d["low"] / mx["low"], ncrack=d["crack"] / mx["crack"], nhi=d["hi"] / mx["hi"])
# the purest snare: most crack for its low; its own highs-to-crack ratio is what a snare alone makes
sn_c = [c for c in big if cl[c]["ncrack"] >= 0.45]
snare_ratio = min((cl[c]["hi"] / cl[c]["crack"] for c in sn_c), default=1e9)
# Named by the RAW highs-to-crack ratio (measured 2026-11-22 over Look at Me, Crank That, Ice Cream Paint Job,
# A Milli): every hat cluster 6-87, every snare/clap 0.25-0.9, A Milli's bright clap 1.3, Look at Me's distorted
# kick 1.0. Comparing bands only to the song's loudest cluster called A Milli's clap "snare + hat" in 178 places.
for c, d in cl.items():
    lanes = set(); hc = d["hi"] / (d["crack"] + 1e-9)
    if d["nlow"] >= 0.35: lanes.add("kick")
    # softer claps count too (Lemonade's sit at 0.33-0.44 of its loudest): leak never repeats, so it never loops
    if d["ncrack"] >= 0.3 and hc < 3 and d["ncrack"] >= 0.6 * d["nlow"]: lanes.add("snare")
    # Right Thurr's hats have mids (raw ratio 1.4-1.8) but full highs and almost no crack: a hat too
    hatlike = hc >= 3 or (d["nhi"] >= 0.5 and d["ncrack"] <= 0.3 and d["nhi"] >= 2 * d["ncrack"])
    hat = (hatlike and "snare" not in lanes and d["nhi"] >= (0.3 if "kick" in lanes else 0.12)) or ("snare" in lanes and hc >= 1.8 and d["nhi"] >= 0.5)
    if hat: lanes.add("ohat" if d["dec"] > 0.3 else "hat")
    d["lanes"] = sorted(lanes)
hl = [(t, s, cl[c]["lanes"]) for t, s, c in zip(ot, ost, lab)]

# ---- beat 1: which of the 16 sixteenth phases puts the snares on 2 & 4 (or on 3) and the kicks on 1
P16 = beat / 4; base = t00 % P16
def ph(t): return int(round((t - base) / P16)) % 16
cnt = {l: np.zeros(16) for l in ("kick", "snare")}
for t, s, ls in hl:
    for l in ls:
        if l in cnt and abs(((t - base) / P16) - round((t - base) / P16)) < 0.3: cnt[l][ph(t)] += 1
for l in cnt: cnt[l] /= max(1, cnt[l].max())
def b1score(q):
    s = cnt["snare"]; k = cnt["kick"]
    return k[q] - s[q] + max((s[(q + 4) % 16] + s[(q + 12) % 16]) / 2, s[(q + 8) % 16])
q1 = a.shift16 if a.shift16 is not None else max(range(16), key=b1score)
s_ = cnt["snare"]
backbeat = "2 & 4" if (s_[(q1 + 4) % 16] + s_[(q1 + 12) % 16]) / 2 > s_[(q1 + 8) % 16] else "3 (half-time)"
barlen = 4 * beat
t0 = base + q1 * P16
dens = np.histogram([t for t, s, ls in hl if ls], bins=np.arange(t0, dur + barlen, barlen))[0]
first = next(k for k, e in enumerate(dens) if e >= 0.35 * np.median(dens[dens > 0]))
t0 += first * barlen; nbars = int((dur - t0) / barlen)
# refit the grid on the song's own hits: every labelled hit within a third of a 16th of the grid, time against its
# grid index, straight line -> the exact tempo and bar 1 (grid_song's fold is 0.002 BPM coarse and snaps whole
# numbers: Crank That read 140.000 and its hits sat 12.8 ms early by bar 50)
for _ in range(2):
    xs, ts_ = [], []
    for t, s, ls in hl:
        if not ls: continue
        k = (t - t0) / (beat / 4); kr = round(k)
        if abs(k - kr) < 0.33 and kr >= 0: xs.append(kr); ts_.append(t)
    xs, ts_ = np.array(xs), np.array(ts_)
    (c0, c1), *_ = np.linalg.lstsq(np.vstack([np.ones_like(xs, dtype=float), xs]).T, ts_, rcond=None)
    t0, beat = float(c0), float(4 * c1); bpm = 60 / beat
barlen = 4 * beat; nbars = int((dur - t0) / barlen)
fit_ms = float(np.std(ts_ - (t0 + xs * beat / 4)) * 1000)

# ---- each hit on the grid: 96 positions a bar (4 ticks); prefer 16ths, then 8th triplets, then 32nds / 16th triplets
def quant(tk):
    for step, tol in ((24, 6), (32, 4), (12, 3), (16, 3)):
        g = round(tk / step) * step
        if abs(tk - g) <= tol: return int(g)
    return int(min(((abs(tk - round(tk / s) * s), round(tk / s) * s) for s in (12, 16)))[1])
LN = ("kick", "snare", "hat", "ohat")
H = np.zeros((nbars, 4, NPOS)); HS = np.zeros((nbars, 4, NPOS)); DEV = np.full((nbars, 4, NPOS), np.nan)
XC = [c for c in cl if not cl[c]["lanes"] and cl[c]["n"] >= max(6, 0.02 * len(ot))]      # unnamed sounds
HX = np.zeros((nbars, len(XC), NPOS))
for t, s, c in zip(ot, ost, lab):
    ls = cl[c]["lanes"]
    tk = (t - t0) / beat * PPQ; b = int(np.floor((tk + 6) / BAR)); g = quant(tk - b * BAR)
    if g >= BAR: b, g = b + 1, g - BAR
    if not (0 <= b < nbars) or g < 0: continue
    dv = tk - b * BAR - g
    for l in ls:
        i = LN.index(l); H[b, i, g // U] = 1; HS[b, i, g // U] = max(HS[b, i, g // U], s); DEV[b, i, g // U] = dv
    if c in XC: HX[b, XC.index(c), g // U] = 1
live = np.array([H[b, :3].sum() >= 3 and H[b, 0].sum() + H[b, 1].sum() >= 1 for b in range(nbars)])
L = a.bars_loop
def wsim(s, o):
    A_, B_ = H[s:s + L].ravel(), H[o:o + L].ravel(); return (A_ * B_).sum() / max(1, ((A_ + B_) > 0).sum())
starts = [s for s in range(nbars - L + 1) if live[s:s + L].all()]
# prefer the song's FULL beat: kick, backbeat and hats in every bar (Lemonade's first pick was a kicks-only intro)
has_hats = H[:, 2:].sum() >= 2 * nbars * 0.25          # Lemonade has no hat sound at all: do not ask for one
fullb = np.array([H[b, 0].sum() >= 1 and H[b, 1].sum() >= 1 and (not has_hats or H[b, 2].sum() + H[b, 3].sum() >= 2) for b in range(nbars)])
sf_ = [s for s in starts if fullb[s:s + L].all()]
if len(sf_) >= 2: starts = sf_
if not starts: sys.exit("no run of live drum bars")
def group(s): return [o for o in starts if (o == s or abs(o - s) >= L) and wsim(s, o) > a.sim]
if a.from_bar: start = a.from_bar - 1
else: start = max(starts, key=lambda s: (len(group(s)), np.mean([wsim(s, o) for o in group(s)]), -s))
def nonover(s):
    out = []
    for o in sorted(set(group(s)) | {s}):
        if all(abs(o - k) >= L for k in out): out.append(o)
    return out
grp = nonover(start)
# a song whose 4-bar windows never repeat exactly (hat variations, ad-lib drops): loosen the match, never below 0.5
while len(grp) < 3 and a.sim > 0.5 and not a.from_bar:
    a.sim = round(a.sim - 0.1, 2)
    start = max(starts, key=lambda s: (len(nonover(s)), np.mean([wsim(s, o) for o in group(s)]), -s)); grp = nonover(start)
pres = np.mean([np.concatenate([H[o + k] for k in range(L)], axis=1) for o in grp], axis=0)     # 4 x (L*96)
strn = np.mean([np.concatenate([HS[o + k] for k in range(L)], axis=1) for o in grp], axis=0)
found = {l: [p for p in range(L * NPOS) if pres[i, p] >= 0.5] for i, l in enumerate(LN)}
# each hit keeps its own timing: the median of how far it sits off the grid over the repeats (A Milli's hats sat
# ~10 ms late everywhere; snapped straight, the loop is "off" against the record)
devc = np.concatenate([DEV[grp[0] + k] for k in range(L)], axis=1) * 0
devs = np.array([np.concatenate([DEV[o + k] for k in range(L)], axis=1) for o in grp])
nudge = np.nan_to_num(np.nanmedian(np.where(np.isnan(devs), np.nan, devs), axis=0))
# unnamed sounds that repeat at the same spots in most repeats are a drum too: a rim if they are mid, a shaker if high
xtra = []
if XC:
    px = np.mean([np.concatenate([HX[o + k] for k in range(L)], axis=1) for o in grp], axis=0)
    for j, c in enumerate(XC):
        spots = [p for p in range(L * NPOS) if px[j, p] >= 0.6]
        if len(spots) >= 2 * L:
            ln = "rim" if cl[c]["ncrack"] >= cl[c]["nhi"] else "shaker"
            xtra.append((ln, spots, c)); cl[c]["lanes"] = [ln + " (repeats)"]

back_lane = "clap" if a.clap else ("snap" if a.snap else "snare")
LANE = {"kick": "kick", "snare": back_lane, "hat": "hat", "ohat": "ohat"}
ev = []
for i, l in enumerate(LN):
    if not found[l]: continue
    vals = [strn[i, p] / max(pres[i, p], 1e-9) for p in found[l]]; ref = np.percentile(vals, 90)
    for p, v in zip(found[l], vals):
        nd = nudge[i, p]; tk = p * U + (int(round(nd)) if abs(nd) >= 1.5 else 0)
        ev.append({"lane": LANE[l], "tick": max(0, tk), "vel": int(np.clip(50 + 77 * (v / ref) ** 0.8, 35, 127)), "pitch": 0, "len": 0, "pos": p})
for ln, spots, c in xtra:
    for p in spots: ev.append({"lane": ln, "tick": p * U, "vel": 80, "pitch": 0, "len": 0, "pos": p})
clus_lines = [f"  cluster {c:2}: {d['n']:4} hits  low {d['nlow']:.2f} crack {d['ncrack']:.2f} hi {d['nhi']:.2f} decay {d['dec']:.2f}  raw hi/crack {d['hi']/d['crack']:.2f} low/crack {d['low']/d['crack']:.2f} -> {'+'.join(d['lanes']) or 'ignored'}"
              for c, d in sorted(cl.items(), key=lambda kv: -kv[1]["n"])]

# ---- the 808, from the group's first window
key = None
if not a.no_808:
    yb, _ = librosa.load(os.path.join(a.dir, "stems/bass.wav"), sr=22050, mono=True)
    w0, w1 = t0 + grp[0] * barlen, t0 + (grp[0] + L) * barlen
    # v4 (2026-11-22): follow the bass's PITCH over the window, not only its attacks. Attack-only missed Crank That's
    # one long held 808 (no new attack in four bars) and Lemonade's first 808 (its backtracked attack fell before the
    # window). A note = a run of loud voiced frames; it ends where the sound stops, re-attacks, or moves a semitone.
    seg0, seg1 = int(max(0, w0 - 0.3) * 22050), int(min(len(yb), (w1 + 0.3) * 22050))
    ys = yb[seg0:seg1]
    f0, vf, _ = librosa.pyin(ys, fmin=25, fmax=160, sr=22050, frame_length=4096, hop_length=256)
    tp = seg0 / 22050 + librosa.times_like(f0, sr=22050, hop_length=256)
    rms = librosa.feature.rms(y=ys, frame_length=2048, hop_length=256)[0][:len(f0)]; rdb = 20 * np.log10(rms + 1e-9)
    allr = 20 * np.log10(librosa.feature.rms(y=yb, frame_length=2048, hop_length=1024)[0] + 1e-9)
    loud = np.percentile(allr, 95)
    on = librosa.onset.onset_detect(y=ys, sr=22050, hop_length=256, units="time", backtrack=False, delta=0.1) + seg0 / 22050
    onf = set(int(np.argmin(abs(tp - t))) for t in on)
    # an attack inside a held note splits it only if the bass really gets louder again (drum bleed fires onsets
    # all over a held 808: Look At Me!'s one drone came out as 46 notes)
    onf = {j for j in onf if 4 <= j < len(rdb) - 4 and rdb[j:j + 5].max() - rdb[max(0, j - 6):j].min() >= 4}
    mid = np.where(np.isnan(f0), np.nan, librosa.hz_to_midi(np.where(np.isnan(f0), 1.0, f0)))
    act = (~np.isnan(mid)) & (rdb > loud - 18)
    notes = []; i = 0; N = len(f0)
    while i < N:
        if not act[i]: i += 1; continue
        j = i + 1; ref = np.nanmedian(mid[i:i + 4])
        while j < N and act[j] and j not in onf and abs(np.nanmedian(mid[j:j + 4]) - ref) < 0.7: j += 1
        st, en = tp[i], tp[min(j, N - 1)]
        if en - st >= 0.06:
            body = mid[i + 2:min(j, i + 2 + int(0.15 * 22050 / 256))]; body = body[~np.isnan(body)]
            pitch = int(round(np.median(body) if len(body) else ref))
            s_ = max(st, w0); e_ = min(en, w1)
            if e_ - s_ >= 0.06:
                g = int(round((s_ + 0.008 - w0) / beat * PPQ / 12) * 12)
                ln = max(24, int(round((e_ - s_) / beat * PPQ / 12)) * 12)
                if 0 <= g < L * BAR: notes.append([g, pitch, min(ln, L * BAR - g)])
        i = j
    merged = []
    for n_ in notes:
        if merged and n_[1] == merged[-1][1] and n_[0] <= merged[-1][0] + merged[-1][2] + 12:
            st_t = w0 + n_[0] / PPQ * beat; j_ = int(np.argmin(abs(tp - st_t)))
            if not any(abs(j_ - o) <= 2 for o in onf):
                merged[-1][2] = n_[0] + n_[2] - merged[-1][0]; continue
        merged.append(n_)
    notes = merged
    # pitch tracker octave slips inside one held note show up as +-12 neighbours: fold them to the note's octave
    for k in range(1, len(notes)):
        if notes[k][0] == notes[k - 1][0] + notes[k - 1][2] and abs(notes[k][1] - notes[k - 1][1]) == 12 and notes[k][2] <= 24:
            notes[k][1] = notes[k - 1][1]
    if notes:
        pcs = Counter(); [pcs.update({n % 12: ln}) for _, n, ln in notes]
        rpc = pcs.most_common(1)[0][0]; m = np.median([n for _, n, _ in notes]); root = int(rpc + 12 * round((m - rpc) / 12))
        key = librosa.midi_to_note(root, unicode=False)
        for g, n, ln in notes: ev.append({"lane": "b808", "tick": g, "vel": 110, "pitch": int(n - root), "len": int(ln)})
ev.sort(key=lambda e: (e["tick"], e["lane"]))

# ---- gate
gen = librosa.onset.onset_detect(y=y, sr=SR, hop_length=64, units="time", backtrack=False, delta=0.02)
def score(evs):
    mine = np.array(sorted(t0 + o * barlen + e["tick"] / PPQ * beat for o in grp for e in evs if e["lane"] != "b808"))
    real = np.concatenate([gen[(gen >= t0 + o * barlen - 0.03) & (gen < t0 + (o + L) * barlen - 0.03)] for o in grp])
    if len(mine) == 0 or len(real) == 0: return dict(matched=0.0, missed=1.0, offset_ms=None, n=len(mine), real=len(real))
    d = np.array([real[np.argmin(abs(real - x))] - x for x in mine]); hit = abs(d) < 0.03
    miss = [x for x in real if np.min(abs(mine - x)) > 0.03]
    # whose sound each unplayed onset is: its nearest clustered hit (within 20 ms)
    who = Counter(); drum_real = 0; drum_miss = 0
    def is_drum(x):
        j = np.argmin(abs(ot - x)); return abs(ot[j] - x) < 0.02 and bool(cl[lab[j]]["lanes"])
    for x in real: drum_real += is_drum(x)
    for x in miss:
        j = np.argmin(abs(ot - x)); c = int(lab[j]) if abs(ot[j] - x) < 0.02 else -1
        who[c] += 1; drum_miss += (c >= 0 and bool(cl[c]["lanes"]))
    # "not played" counts the onsets of sounds named as drums; onsets of sounds that never repeat on the grid (vocal
    # and synth leak in the stem: Right Thurr 35 % of all onsets, A Milli 26 %) are listed by sound, not counted
    return dict(matched=float(hit.mean()), missed=float(drum_miss / max(1, drum_real)), missed_all=len(miss) / len(real),
                drum_onsets=int(drum_real), n=len(mine), real=len(real),
                offset_ms=float(np.median(d[hit]) * 1000) if hit.any() else None,
                miss_by=" ".join(f"{'cl' + str(c) + '(' + ('+'.join(cl[c]['lanes']) or 'unnamed') + ')' if c >= 0 else 'no cluster'}:{n}" for c, n in who.most_common(8)))
gate = {"loop": score(ev)}
ctl = os.environ.get("FT_CONTROL")
if ctl: gate["control"] = score(json.load(open(ctl)))
g = gate["loop"]
# fewer than 3 repeats is the loop checked against the very bars it was copied from (Rip Roach "passed" that way)
gate["pass"] = bool(len(grp) >= 3 and g["matched"] >= 0.9 and g["missed"] <= 0.2 and g["offset_ms"] is not None and abs(g["offset_ms"]) <= 10
                    and (not ctl or g["matched"] >= gate["control"]["matched"] + 0.15))

# ---- report
names = {"kick": "K", "snare": "S", "hat": "h", "ohat": "o"}
lines = [f"{a.song}  ->  '{a.name}' ({a.style})",
         f"grid: {bpm:.3f} BPM (refit on {len(xs)} hits, scatter {fit_ms:.1f} ms), backbeat on {backbeat}, bar 1 at {t0:.3f} s, {nbars} bars; loop = bars {start+1}-{start+L}, "
         f"averaged over {len(grp)} repeats (bars {', '.join(str(o+1) for o in grp)})" + (f"; 808 key {key}" if key else ""),
         f"GATE: {g['n']} hit times over the repeats, {100*g['matched']:.0f}% on a real hit, {100*g['missed']:.0f}% of the stem's {g.get('drum_onsets')} drum "
         f"onsets not played ({100*g.get('missed_all', 0):.0f}% of all {g['real']} onsets), median offset {None if g['offset_ms'] is None else round(g['offset_ms'], 1)} ms"]
lines.append("      not played, by sound: " + g.get("miss_by", ""))
if ctl: c = gate["control"]; lines.append(f"      CONTROL (old invented beat on the same bars): {100*c['matched']:.0f}% on a real hit, {100*c['missed']:.0f}% not played")
lines.append("      " + ("PASS" if gate["pass"] else "FAIL") + " (>= 3 repeats, >= 90% on a real hit, <= 20% of drum onsets not played, |offset| <= 10 ms, 15 points over the control)")
lines += ["how each kind of hit was named (bands relative to the song's loudest cluster):"] + clus_lines
lines.append("the loop, one line per drum, a character per 32nd ('|' = beat; X loud x normal . soft; 3 = a triplet hit):")
for l in ("kick", "snare", "hat", "ohat"):
    for b in range(L):
        row = ""
        for p32 in range(32):
            if p32 % 8 == 0: row += "|"
            ps = [p for p in found[l] if b * NPOS + p32 * 3 <= p < b * NPOS + p32 * 3 + 3]
            if not ps: row += "-"; continue
            p = ps[0]; v = [e["vel"] for e in ev if e["lane"] == LANE[l] and e.get("pos") == p]
            v = v[0] if v else 0
            row += ("3" if p % 3 else ("X" if v >= 110 else "x" if v >= 75 else "."))
        lines.append(f"  {l:5} bar {b+1}: {row}")
for ln, spots, c in xtra:
    lines.append(f"  {ln:5} (a repeating unnamed sound, cluster {c}): " + " ".join(f"{p * U / PPQ:.2f}b" for p in spots))
nd = [(e["lane"], e["tick"] - e["pos"] * U) for e in ev if "pos" in e and e["tick"] != e["pos"] * U]
if nd:
    lines.append("  hits kept off the straight grid (ticks of 96 a beat, + = late): " + ", ".join(
        f"{l} {Counter(d for ll, d in nd if ll == l).most_common(1)[0][0]:+d} on {sum(1 for ll, d in nd if ll == l)}" for l in sorted({l for l, _ in nd})))
if key: lines.append("  808: " + "  ".join(f"{e['tick']/PPQ:.2f}b {e['pitch']:+d} x{e['len']/PPQ:.2f}" for e in ev if e["lane"] == "b808"))
json.dump({"name": a.name, "style": a.style, "source": a.song, "bpm": round(bpm, 3), "bars": L, "from_bar": start + 1,
           "repeats": [o + 1 for o in grp], "key": key, "ev": ev, "gate": gate}, open(os.path.join(a.dir, "pattern.json"), "w"), indent=1)
open(os.path.join(a.dir, "report.txt"), "w").write("\n".join(lines) + "\n")
print("\n".join(lines))
