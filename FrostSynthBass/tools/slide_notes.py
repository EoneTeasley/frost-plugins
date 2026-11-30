# The notes of a synth bass that SLIDES between notes (Maybe Your Baby's Moog), read from its split-out stem, written
# so a one-voice synth with a joined-up slide plays the same line: a note that the record slides into is written
# OVERLAPPING the note before it (the synth slides only between overlapping notes); a note after a gap starts clean.
#   slide_notes.py <bass.wav> <from_s> <to_s> <out.csv> [--tune cents] [--shift keys] [--over 0.1] [--png out.png]
# How: the pitch every 6 ms from two readers (pYIN with a long window for the low notes, a short one for the high
# and fast ones), joined; level from the stem. A "run" is a stretch where the bass sounds without a gap. Inside a run,
# stretches where the pitch stays within 0.4 of a key for 45 ms or more are notes; between two of them the pitch slid,
# so the second is written starting where the pitch LEAVES the first (that is when the key was pressed) and the first
# is held 15 ms past it. Where the pitch turns round without resting (the top of a slide up and back) a key is written
# at the turn (--over 0.1 writes it a tenth of the slide's length further, since an eased slide never quite arrives).
# A run that begins already moving began on a short note at the pitch it starts from.
# Where the pitch cannot be read for 0.1 s or more inside a slide and comes back far from the note before, the key it
# comes back on is a key slid THROUGH (held as long as it rests there).
# --rate is the row's glideRate (50): a slid-into note's VELOCITY is its slide's speed against it (96 = the same).
# --tune is how far the record's bass sits above concert pitch (30). --shift 12 writes the keys an octave up (Frost
# Synth Bass's lower oscillator is the record's low tone). Check the list with tools/pitch_vs_record.py.
import sys, numpy as np, soundfile as sf, librosa
opt = lambda k, d: float(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d

def track(path, a, b):
    """(t, key, level_db): key is NaN where nothing is sounding or no pitch can be read"""
    r = sf.info(path).samplerate; pad = 0.3; x, sr = sf.read(path, start=max(0, int((a - pad) * r)), stop=int((b + pad) * r)); x = x.mean(axis=1) if x.ndim > 1 else x
    t0 = max(0, a - pad); x = librosa.resample(x, orig_sr=sr, target_sr=11025); sr = 11025; hop = 64
    lo, _, _ = librosa.pyin(x, fmin=30, fmax=300, sr=sr, frame_length=2048, hop_length=hop, fill_na=np.nan)
    hi, _, _ = librosa.pyin(x, fmin=55, fmax=520, sr=sr, frame_length=768, hop_length=hop, fill_na=np.nan)
    n = min(len(lo), len(hi)); lo, hi = lo[:n], hi[:n]; t = t0 + np.arange(n) * hop / sr
    kl, kh = 69 + 12 * np.log2(lo / 440), 69 + 12 * np.log2(hi / 440)
    # the short window wins from A1 up (it follows a fast slide; the long one smears it), the long one below
    # the long window is believed wherever it reads (the short one takes a low note for its octave); the short one is
    # used where both say the note is high (it follows a fast slide better) and where the long one reads nothing
    key = np.where(~np.isnan(kl) & ~np.isnan(kh) & (kl >= 40) & (np.abs(kh - kl) < 2.5), kh, kl); key = np.where(np.isnan(key), kh, key)
    rms = librosa.feature.rms(y=x, frame_length=512, hop_length=hop)[0][:n]; db = 20 * np.log10(rms + 1e-9)
    key[db < np.percentile(db, 95) - 26] = np.nan
    m = (t >= a) & (t < b); return t[m], key[m], db[m]

def notes_of(t, key, db, tune, over=0.0, rate=50.0):
    dt = t[1] - t[0]; n = len(t); rows = []
    on = db >= np.percentile(db, 95) - 26; gap = int(0.045 / dt); i = 0
    while i < n:
        if not on[i]: i += 1; continue
        j = i; miss = 0
        while j + 1 < n and miss <= gap:   # a run: the bass sounding without a gap of more than 45 ms
            j += 1; miss = miss + 1 if not on[j] else 0
        j -= miss; lo, hi = i, j; i = j + 1
        if (hi - lo) * dt < 0.05: continue
        kk = key[lo:hi + 1] - tune / 100; ok = ~np.isnan(kk)
        if ok.sum() < 5: continue
        idx = np.arange(len(kk)); kk = np.interp(idx, idx[ok], kk[ok])          # the pitch drawn through where it could not be read
        w = max(1, int(0.03 / dt)); sm = np.convolve(np.pad(kk, w, mode='edge'), np.ones(2 * w + 1) / (2 * w + 1), mode='valid')
        # ---- where the pitch RESTS (a note): within 0.45 of a key for 45 ms or more
        marks = []; q = 0
        while q < len(kk):
            c = round(kk[q]); r = q
            while r + 1 < len(kk) and abs(kk[r + 1] - c) <= 0.45: r += 1
            if (r - q) * dt >= 0.045: marks.append([q, r, int(c)]); q = r + 1
            else: q += 1
        # two rests on the same key with nothing between them are one note, unless the level dips 5 dB between them and
        # comes back (the same key struck again)
        ldb = db[lo:hi + 1]; merged = []
        for m in marks:
            if merged and merged[-1][2] == m[2] and (m[0] - merged[-1][1]) * dt < 0.08:
                a0, b0 = merged[-1][1] - int(0.03 / dt), m[0] + int(0.04 / dt); around = max(np.median(ldb[max(0, merged[-1][0]):merged[-1][1] + 1]), np.median(ldb[m[0]:m[1] + 1]))
                if ldb[max(0, a0):b0 + 1].min() > around - 5: merged[-1][1] = m[1]; continue
            merged.append(m)
        marks = merged
        # ---- where it TURNS without resting (the top or bottom of a slide): 2 keys or more past both neighbours
        ends = [(-1, None)] + [(m[1], m[2]) for m in marks]; starts = [(m[0], m[2]) for m in marks] + [(len(kk), None)]
        turns = []
        for (e0, k0), (s1, k1) in zip(ends, starts):
            a0, b0 = e0 + 1, s1 - 1
            if b0 - a0 < 3: continue
            seg = sm[a0:b0 + 1]; left = k0 if k0 is not None else seg[0]; right = k1 if k1 is not None else seg[-1]
            for ext, far in ((int(np.argmax(seg)), 1), (int(np.argmin(seg)), -1)):
                v = seg[ext]
                if far * (v - left) >= 2 and far * (v - right) >= 2: turns.append([a0 + ext, a0 + ext, int(round(v + far * over * max(abs(v - left), abs(v - right)))), 'turn'])
            if k0 is None and abs(seg[0] - (k1 if k1 is not None else seg[-1])) >= 1.5 and not any(tn[0] < a0 + 4 for tn in turns):
                turns.append([a0, a0, int(round(seg[0])), 'from'])                # the run began already moving: the note it slid from
            if k1 is None and abs(seg[-1] - (k0 if k0 is not None else seg[0])) >= 1.5 and not any(tn[0] > b0 - 4 for tn in turns):
                turns.append([b0, b0, int(round(seg[-1])), 'to'])                 # ... and ended still moving: where it had got to
            # a slide that runs straight into a JUMP (the pitch leaves a note, slides on, then a new key is struck with no
            # rest between): where it had got to before the jump is a key too, or the slide is lost (5.2-5.6 s of the
            # opening: the record slides down from A-sharp to G and the list stopped on the A-sharp)
            if k0 is not None and k1 is not None:
                rseg = kk[a0:b0 + 1]; steps = np.abs(np.diff(rseg)); jump = int(np.argmax(steps)) if len(steps) else -1
                if jump >= 0 and steps[jump] >= 2 and jump >= 3:
                    v = float(np.median(rseg[max(0, jump - 2):jump + 1]))
                    if abs(v - k0) >= 1.5 and abs(v - k1) >= 1.5 and not any(a0 <= tn[0] <= a0 + jump for tn in turns):
                        turns.append([a0 + jump, a0 + jump, int(round(v)), 'to'])
                # a key slid THROUGH under a hole in the reading: the pitch goes unreadable for 0.1 s or more and comes
                # back far from the note before, still moving (17.74-17.93 s of the opening: nothing can be read while the
                # level keeps RISING, -34 to -21 dB, no new attack, and it is back on G-sharp climbing to the top). The slide
                # went slowly to that key and fast on from it; one straight slide from the C-sharp ran 3 keys ahead of the
                # record at 18.0 s
                seen = ok[a0:b0 + 1]; holes = np.nonzero(~seen)[0]
                if len(holes):
                    cut = np.nonzero(np.diff(holes) > 1)[0]; firsts = np.r_[holes[0], holes[cut + 1]]; lasts = np.r_[holes[cut], holes[-1]]
                    for h0, h1 in zip(firsts, lasts):
                        back = a0 + h1 + 1
                        if (h1 - h0 + 1) * dt < 0.1 or back > b0 - 3: continue
                        v = float(np.median(kk[back:back + 3]))
                        if abs(v - k0) >= 2 and abs(v - k1) >= 1.5 and not any(back - 4 <= tn[0] <= back + 4 for tn in turns):
                            r = back                                       # ... held as long as it rests there (25 ms at 17.93 s)
                            while r + 1 <= b0 - 3 and abs(kk[r + 1] - kk[back]) <= 0.3: r += 1
                            turns.append([back, r, int(round(v)), 'via'])
        marks = sorted(marks + turns, key=lambda m: m[0])
        if not marks: continue
        # between two marks the pitch either SLID (it can be read on the way, between the two keys) or JUMPED (a new key
        # struck: nothing readable in between, under half of the way readable, or the two 30 ms or less apart). Only a slide
        # is written overlapping.
        raw = key[lo:hi + 1] - tune / 100; slid = []
        for m0, m1 in zip(marks, marks[1:]):
            a0, b0 = m0[1] + 1, m1[0] - 1; between = raw[a0:b0 + 1] if b0 >= a0 else np.array([])
            klo, khi = min(m0[2], m1[2]), max(m0[2], m1[2]); way = np.sum((between > klo + 0.6) & (between < khi - 0.6))
            seen = between[~np.isnan(between)]; reach = (seen.max() - seen.min()) if len(seen) else 0   # how much of the way can be read
            if m1[2] == m0[2]: slid.append(False); continue   # the same key again is a new strike, never a slide (a key held over itself would cut the note)
            slid.append(abs(m1[2] - m0[2]) <= 2 or ((b0 - a0 + 1) * dt >= 0.03 and way >= 0.5 * max(1, len(between)) and reach >= 0.5 * (khi - klo)) or 'turn' in m0 or 'turn' in m1 or 'from' in m0 or 'to' in m1 or 'via' in m0 or 'via' in m1)
        # where each slid-into key was PRESSED: where the pitch leaves the note before. (A rule that moved it later where the
        # level dipped 6 dB first was tried for 17.72 s and dropped: it fixed little there and put 4.4-5.7 s from 60% on
        # pitch to 48%. What 17.72 s needed was the 'from' under a hole above.)
        press = [None] + [m0[1] + 1 for m0 in marks[:-1]]
        for z, m in enumerate(marks):
            if z == 0: s = t[lo]
            elif slid[z - 1]: s = t[lo + press[z]]                                 # a slide: pressed where the pitch leaves the note before
            else: s = t[lo + m[0]]                                                # a jump: struck where it is first heard
            if z + 1 == len(marks) and 'to' in m:
                e = t[hi] + dt                                                    # still sliding when the run ends: held to its end
            elif z + 1 == len(marks):
                # the run's last note is let go where its level starts to fall: the last moment it is within 6 dB of
                # what it was 150 ms before the run's end (the run itself ends 26 dB down, when the tail has gone)
                ref = ldb[max(0, len(ldb) - 1 - int(0.15 / dt))]; still = np.nonzero(ldb >= ref - 6)[0]
                e = t[lo + still[-1]] + dt if len(still) else t[hi] + dt
            elif slid[z]: e = t[lo + press[z + 1]] + 0.015                        # held just past the next key going down
            else: e = t[lo + marks[z + 1][0]] - 0.012                             # let go just before the next is struck
            # the velocity: a slid-into note's says how fast the record slid there (the synth's glideTouch: 96 = the row's
            # glideRate, every 32 up doubles it); from where the pitch left the note before to where it got to this one
            vel = 96
            if z > 0 and slid[z - 1]:
                took = max(dt, (m[0] - press[z] + 1) * dt); keys = abs(m[2] - marks[z - 1][2])
                if keys > 0: vel = int(round(min(127, max(1, 96 + 32 * np.log2(keys / took / rate)))))
            rows.append((float(s), float(max(e, s + 0.03)), m[2], vel))
    return rows

if __name__ == '__main__':
    p, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]; tune, shift = opt('--tune', 30), int(opt('--shift', 0))
    t, key, db = track(p, a, b); rows = notes_of(t, key, db, tune, opt('--over', 0.0), opt('--rate', 50.0))
    names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
    with open(out, 'w') as f:
        f.write('start_s,end_s,pitch_midi,velocity\n')
        for s, e, k, v in rows: f.write(f'{s:.3f},{e:.3f},{k + shift},{v}\n')   # velocity: the slide's speed (see notes_of)
    for (s, e, k, v), nxt in zip(rows, rows[1:] + [(1e9, 0, 0, 0)]):
        print(f'{s:8.3f} {e:8.3f}  {e - s:5.2f} s  {names[k % 12]}{k // 12 - 1} ({k + shift}) vel {v:3d}' + ('   slides into the next' if nxt[0] < e else ''))
    print(len(rows), 'notes ->', out)
    if '--png' in sys.argv:
        import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
        fig, ax = plt.subplots(figsize=(20, 6), dpi=90); ax.plot(t, key - tune / 100, '.', ms=3, color='k')
        for s, e, k, _ in rows: ax.plot([s, e], [k, k], lw=5, alpha=0.45, color='C0')
        ax.set_yticks(range(22, 60, 2)); ax.set_yticklabels([f'{names[k % 12]}{k // 12 - 1}' for k in range(22, 60, 2)]); ax.grid(True, alpha=0.4)
        ax.set_title('the record\'s bass pitch (dots) and the notes written for it (bars)'); fig.tight_layout(); fig.savefig(sys.argv[sys.argv.index('--png') + 1])
