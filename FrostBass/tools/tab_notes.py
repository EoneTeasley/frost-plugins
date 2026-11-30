#!/usr/bin/env python3
"""FROST FUNK BASS: one track of a tab (the JSON a tab site's player reads: measures > voices > beats > notes with
string and fret) as the notes CSV tools/render plays.
    python3 tools/tab_notes.py <track.json> <bpm> <seconds of bar 1's downbeat> [--from-bar N] [--bars M] [--show] [--straight] [--sections] > notes.csv
What it reads, each found the hard way (the first version read none of the first three, and an independent review caught
it: every note after the tab's bar 6 was three bars early, and a grace note pushed the rest of its bar a sixteenth late):
  repeats     `repeatStart`, `repeat: n` and `alternateEnding: [passes]` are UNROLLED, so bars are the bars as PLAYED
              (this tab: 62 written, 65 played). --from-bar and --bars count played bars. --straight ignores them: the
              control for tools/notes_vs_record.py, never a file to keep.
  grace notes a beat marked `graceNote` takes NO time in its bar: it is played short just before the beat after it.
  tuplets     a tuplet beat's `duration` already is its real length ([1, 6] for a quarter-note triplet): not rescaled.
  ties, staccato (half length), dead notes (a short soft thump), hammer-ons and pull-offs (softer: no new pluck).
Every bar must add up to its time signature: one that does not is named on stderr and the exit code is 3.
`tuning` lists the open strings, highest first. The tab is somebody's transcription, not the score."""
import json, sys
a = sys.argv[1:]; d = json.load(open(a[0])); bpm = float(a[1]); t0 = float(a[2])
first = int(a[a.index("--from-bar") + 1]) if "--from-bar" in a else 1
count = int(a[a.index("--bars") + 1]) if "--bars" in a else 10 ** 6
tuning = d["tuning"]; whole = 4 * 60.0 / bpm; names = "C C# D D# E F F# G G# A A# B".split()
nm = lambda k: "%s%d" % (names[k % 12], k // 12 - 1)
vel = {"ppp": 30, "pp": 42, "p": 56, "mp": 72, "mf": 88, "f": 104, "ff": 116, "fff": 127}
# ---- the bars in the order they are played
M = d["measures"]; order = []; i = 0; start = 0; turn = 1
while i < len(M):
    m = M[i]
    if "--straight" in a: order.append(i); i += 1; continue
    if m.get("repeatStart") and i != start: start = i; turn = 1
    if "alternateEnding" in m and turn not in m["alternateEnding"]: i += 1; continue
    order.append(i)
    if m.get("repeat") and turn < m["repeat"]: turn += 1; i = start; continue
    i += 1
if "--sections" in a:   # where each section the tab names starts, in bars as PLAYED (tools/fl_project.py reads this)
    named = set()
    for played, j in enumerate(order, 1):
        if "marker" in M[j] and j not in named: named.add(j); print("%d,%s" % (played, M[j]["marker"]["text"]))
    print("%d,END" % (len(order) + 1)); sys.exit(0)
# ---- the notes
t = 0.0; sig = (4, 4); sigs = {}; out = []; last = {}; loud = 88; shown = []; bad = []
s = (4, 4)
for j, m in enumerate(M):
    if "signature" in m: s = tuple(m["signature"])
    sigs[j] = s
for played, j in enumerate(order, 1):
    m = M[j]; sig = sigs[j]; begin = t; row = []; total = 0.0; grace = []
    for beat in m["voices"][0]["beats"]:
        n, den = beat["duration"]; length = whole * n / den
        loud = vel.get(beat.get("velocity"), loud)
        if beat.get("graceNote"):   # no time of its own: held for the beat after it
            grace += [tuning[x["string"]] + x["fret"] for x in beat.get("notes", []) if not x.get("rest")]; row.append("(" + "+".join(nm(k) for k in grace) + ")"); continue
        for key in grace:
            if first <= played < first + count: out.append([t - min(0.045, 0.4 * length), t, key, int(loud * 0.8)])
        grace = []
        keys = []
        for note in beat.get("notes", []):
            if note.get("rest"): continue
            key = tuning[note["string"]] + note["fret"]; keys.append(key)
            if note.get("tie") and key in last: last[key][1] = t + length; continue
            soft = 0.6 if note.get("dead") or note.get("ghost") else 0.75 if note.get("hp") else 1.0
            one = [t, t + (0.05 if note.get("dead") else length * (0.5 if note.get("staccato") else 0.95)), key, int(loud * soft)]
            last[key] = one
            if first <= played < first + count: out.append(one)
        row.append(("+".join(nm(k) for k in keys) or "-") + ":%d/%d" % (n, den))
        t += length; total += n / den
    if abs(total - sig[0] / sig[1]) > 1e-6: bad.append("written bar %d adds up to %.4f of a whole note, its signature is %d/%d" % (j + 1, total, sig[0], sig[1]))
    t = begin + whole * sig[0] / sig[1]
    if first <= played < first + count: shown.append("played bar %3d (written %2d)  %s" % (played, j + 1, "  ".join(row)))
for b in sorted(set(bad)): sys.stderr.write(b + "\n")
if "--show" in a: print("\n".join(shown)); sys.exit(3 if bad else 0)
print("start_time_s,end_time_s,pitch_midi,velocity")
for s0, e, k, v in sorted(out): print("%.4f,%.4f,%d,%d" % (t0 + s0, t0 + e, k, v))
sys.stderr.write("%d bars played (%d written), %d notes, ends at %.1f s\n" % (len(order), len(M), len(out), t0 + t))
sys.exit(3 if bad else 0)
