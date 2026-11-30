#!/usr/bin/env python3
"""FROST FUNK BASS: the record's three bass parts as an organized FL Studio project, written without the screen.
    ~/.local/share/flstudio-mcp/.venv/bin/python tools/fl_project.py <out.flp>             build it
    ~/.local/share/flstudio-mcp/.venv/bin/python tools/fl_project.py --check <out.flp>     its notes against the tab's, with a control
What it writes (the house rules for an FL project: FrostMilano .claude/skills/fl-studio-project):
  three channels of Frost Funk Bass, each on its own mixer track, all bass blue and named:
      Bass Roots          sound Changes (the envelope filter, as he picked it by ear), Volume knob -4 dB
      Bass Octave Line    sound Changes, Volume knob -4 dB
      Bass Main (clean)   sound Bare String, Volume knob -7 dB (3 dB under the other two, as the listening reels were mixed)
  The -4 dB is headroom: with the knobs at 0 / 0 / -3 the three parts together peak at +1.5 dBFS, which clips FL's
  Master (measured on tools/render of the same notes); as written they peak at -2.5 dBFS.
  a pattern per part per section (a section played again with the same notes reuses its pattern), a playlist track
  per part, the tab's own section names as markers, 81.7 BPM, SONG mode. Bars are the tab's bars AS PLAYED.
Where it starts: reference/fl-blank-with-frost-funk-bass.flp, his own blank FL 26 project with this plugin on one
channel (FL's autosave of 2026-11-24 18:40). The plugin's channel is copied three times; the other channels of the
blank project are left out. Each copy's saved state is FL's own wrapper record with the plugin's property list
replaced; tools/statecheck loads each one into the built plugin to prove it means what this file says.
The notes are reference/notes/whole-song-*.csv (tools/tab_notes.py), put on a grid of 96 steps a beat (7.6 ms).
NOT PROVEN BY THIS FILE: that FL opens it. Only FL can say, and opening a project replaces the one he has open."""
import os, plistlib, struct, subprocess, sys
from fl_studio_mcp.music.flp_effects import _raw_events, _blocks, _event

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.expanduser("~/RiderProjects/FrostMilano/scripts/fl-organize"))
import flp_organize

BPM, BAR1 = 81.7, 0.0648            # the record's tempo and where the tab's bar 1 sits in it (tools/tempo_fit.py)
PPQ = 96; BAR = 4 * PPQ
PARTS = [  # channel and playlist track, notes, pattern prefix, sound id, Volume knob (dB)
    ("Bass Roots", "roots", "Roots", "changes", -4.0),
    ("Bass Octave Line", "secondary", "Octave Line", "changes", -4.0),
    ("Bass Main (clean)", "main", "Main", "bare", -7.0),
]
# FB_SOUNDS=record,recordclean builds the same project on another pair of sounds (the filtered one for roots and octave
# line, the clean one for the main part): 2026-11-24, the Record Match pair, after "the synth still sounds very far off"
if os.environ.get("FB_SOUNDS"):
    _f, _c = os.environ["FB_SOUNDS"].split(",")
    PARTS = [(n, w, p, _f if s == "changes" else _c, v) for n, w, p, s, v in PARTS]
# FB_VOLUMES=-1,-1,-4 sets the three Volume knobs (dB): 2026-11-25, the Soft pair, 3 dB up on -4/-4/-7 with the same
# balance, so the project is as loud as the Changes one (Soft with no drive is about 3 LU quieter at the same knobs)
if os.environ.get("FB_VOLUMES"):
    _v = [float(x) for x in os.environ["FB_VOLUMES"].split(",")]
    PARTS = [(n, w, p, s, _v[i]) for i, (n, w, p, s, v) in enumerate(PARTS)]
# one playlist clip of a pattern, as FL 26.1.2 wrote it (from his project "Midnight Highway Bass v5 with song")
# CLIP flags at [18:20] are 0x0040, a plain live clip. They were 0x3040, and 0x2000 is FL's clip MUTE: FL drew every clip grey
# with an X and played nothing from it (found 2026-11-27 in Them Changes - everything side by side; MegaJam's build_song.py knew).
CLIP = bytes.fromhex("000000000050025000540000f10100007800400040648080ffffffffffffffff05000000000000000000000000000000000000000000803f0000000000000000000000000000f03f00000000ffffffff0000000000000000")
FAMILIES = {}   # {channel name: family} for names the organizer cannot read a family from
u = lambda s: (s + "\0").encode("utf-16-le")
t = lambda b: b.decode("utf-16-le", "replace").rstrip("\0")


def sections():
    rows = []
    for l in subprocess.run([sys.executable, os.path.join(HERE, "tab_notes.py"), os.path.join(ROOT, "reference/tab-bass-roots.json"), str(BPM), str(BAR1), "--sections"],
                            capture_output=True, text=True, check=True).stdout.splitlines():
        bar, name = l.split(",", 1); rows.append((int(bar), name))
    assert rows[-1][1] == "END" and rows[0][0] == 1, rows
    return [(rows[i][1], rows[i][0], rows[i + 1][0]) for i in range(len(rows) - 1)]    # name, first bar, the bar after its last


def part_notes(which):
    """(start step, length in steps, key, FL velocity 0..128) for every note of a part, from the start of bar 1"""
    out = []
    for l in open(os.path.join(ROOT, "reference/notes/whole-song-%s.csv" % which)):
        if not l[:1].isdigit(): continue
        a, b, key, vel = l.split(","); a, b = [(float(x) - BAR1) * BPM / 60 * PPQ for x in (a, b)]
        start = max(0, round(a)); out.append((start, max(1, round(b) - start), int(key), min(128, round(int(vel) * 128 / 127))))
    return sorted(out)


def laid_out():
    """patterns [(name, [(step, channel, length, key, velocity)])], clips [(start step, pattern number, length, track)], and every note as placed"""
    secs = sections(); patterns, clips, placed = [], [], []
    for ti, (_, which, prefix, _, _) in enumerate(PARTS):
        notes = part_notes(which); seen = {}
        for name, first, after in secs:
            lo, hi = (first - 1) * BAR, (after - 1) * BAR
            rel = tuple((s - lo, ti, min(n, hi - s), k, v) for s, n, k, v in notes if lo <= s < hi)   # a note held past its section ends with it
            if not rel: continue
            if rel not in seen: patterns.append(("%s - %s" % (prefix, name), list(rel))); seen[rel] = len(patterns)
            length = -(-max(s + n for s, _, n, _, _ in rel) // BAR) * BAR
            clips.append((lo, seen[rel], length, ti)); placed += [(lo + s, ti, n, k, v) for s, _, n, k, v in rel]
    return secs, patterns, sorted(clips), sorted(placed)


def state(base213, sound, volume_db):
    """FL's wrapper record for the plugin with the plugin's own saved state (a property list) set to this sound and Volume"""
    out = bytearray(base213[:4]); o = 4; done = 0
    while o < len(base213):
        cid, size = struct.unpack_from("<IQ", base213, o); data = base213[o + 12:o + 12 + size]; o += 12 + size
        if cid == 53:
            zero, n = struct.unpack_from("<IQ", data, 0); assert zero == 0 and n == len(data) - 12 and data[12:18] == b"bplist"
            d = plistlib.loads(data[12:]); assert d["frost-funk-bass-sound"] == "changes" and d["subtype"] == struct.unpack(">I", b"FFnk")[0]
            knobs = bytearray(d["data"]); scope, element, count = struct.unpack_from(">III", knobs, 0); assert (scope, element, count) == (0, 0, 11) and len(knobs) == 12 + 8 * count
            for k in range(count):
                if struct.unpack_from(">I", knobs, 12 + 8 * k)[0] == 0: struct.pack_into(">f", knobs, 16 + 8 * k, volume_db)
            d["data"] = bytes(knobs); d["frost-funk-bass-sound"] = sound
            pl = plistlib.dumps(d, fmt=plistlib.FMT_BINARY); data = struct.pack("<IQ", 0, len(pl)) + pl; done += 1
        out += struct.pack("<IQ", cid, len(data)) + data
    assert done == 1 and o == len(base213)
    return bytes(out)


def plugin_plist(state213):
    o = 4
    while o < len(state213):
        cid, size = struct.unpack_from("<IQ", state213, o)
        if cid == 53: return state213[o + 24:o + 12 + size]
        o += 12 + size


def build(out_path):
    e = open(os.path.join(ROOT, "reference/fl-blank-with-frost-funk-bass.flp"), "rb").read(); ee = _raw_events(e); eb = _blocks(ee)
    assert ee[0][2] == 199 and ee[0][3].startswith(b"26."), ee[0][3]
    bass = next(x for x in eb if any(ee[k][2] == 203 and t(ee[k][3]) == "Frost Funk Bass" for k in range(*x)))
    assert any(ee[k][2] == 201 and t(ee[k][3]) == "Fruity Wrapper" for k in range(*bass))
    base213 = next(ee[k][3] for k in range(*bass) if ee[k][2] == 213)

    def channel(index, name, st, insert):
        o = bytearray()
        for k in range(*bass):
            s, en, ev, p = ee[k]
            if ev == 64: o += _event(64, struct.pack("<H", index))
            elif ev == 203: o += _event(203, u(name))
            elif ev == 213: o += _event(213, st)
            elif ev == 104: o += _event(104, struct.pack("<H", insert))
            else: o += e[s:en]
        return bytes(o)

    states = [state(base213, sound, vol) for _, _, _, sound, vol in PARTS]
    blocks = [channel(i, PARTS[i][0], states[i], i + 1) for i in range(len(PARTS))]
    secs, patterns, clips, placed = laid_out()
    note_bytes = lambda rel: b"".join(struct.pack("<IHHIHHBBBBBBBB", p, 0x4000, c, n, k, 0, 0x78, 0, 0x40, 0, 0x40, v, 0x80, 0x80) for p, c, n, k, v in rel)
    first226 = next(k for k, x in enumerate(ee) if x[2] == 226); c0 = eb[0][0]
    assert all(ee[k][2] == 226 for k in range(first226, c0)) and ee[first226 - 1][2] == 216
    endc = ee[eb[-1][1]][0]; i233 = next(k for k, x in enumerate(ee) if x[2] == 233); assert len(ee[i233][3]) == 0 and eb[-1][1] <= i233
    items = b""
    for cid, (start, pat, length, ti) in enumerate(clips):
        rec = bytearray(CLIP)
        struct.pack_into("<I", rec, 0, start); struct.pack_into("<H", rec, 4, 0x5000); struct.pack_into("<H", rec, 6, 0x5000 + pat)
        struct.pack_into("<I", rec, 8, length); struct.pack_into("<H", rec, 12, 499 - ti); struct.pack_into("<I", rec, 32, 0x0c + cid)
        items += bytes(rec)
    pat = b"".join(_event(65, struct.pack("<H", i + 1)) + _event(224, note_bytes(rel)) for i, (_, rel) in enumerate(patterns))
    FF = b"\xff\xff\xff\xff"
    pname = b"".join(_event(65, struct.pack("<H", i + 1)) + _event(193, u(nm)) + _event(157, FF) + _event(158, FF) + _event(164, bytes(4)) for i, (nm, _) in enumerate(patterns))
    d = bytearray(e[:ee[first226][0]]) + pat + e[ee[first226][0]:ee[c0][0]] + blocks[0] + pname + b"".join(blocks[1:]) + e[endc:ee[i233][0]] + _event(233, items) + e[ee[i233][1]:]
    for s, en, k, p in _raw_events(bytes(d)):          # same-length edits: the tempo, pattern 1 showing, SONG mode
        if k == 156: d[s + 1:en] = struct.pack("<I", int(round(BPM * 1000)))
        if k == 67: d[s + 1:en] = struct.pack("<H", 1)
        if k == 9: d[s + 1:en] = b"\x01"
    struct.pack_into("<H", d, 10, len(PARTS))
    at = 8 + struct.unpack_from("<I", e, 4)[0]; struct.pack_into("<I", d, at + 4, len(d) - at - 8)
    plan = {"markers": [[first, name] for name, first, _ in secs]}
    if FAMILIES: plan["families"] = dict(FAMILIES)       # channel names that do not say their family (fl_compare_project's versions)
    final, report = flp_organize.organize(bytes(d), plan, force=True)
    # the playlist tracks: the organizer names a track of several patterns after its family ("Bass" three times); each gets its part's name
    head, events = flp_organize.parse(final); events = list(events); mine = [k for k, (ev, p) in enumerate(events) if ev == 239]   # (2026-11-27: every named track, in order; a track the organizer gave one pattern's name is not "Bass", and nine parts made some)
    assert len(mine) == len(PARTS), (len(mine), "playlist tracks named by the organizer")
    for k, (name, *_) in zip(mine, PARTS): events[k] = (239, u(name))
    final = flp_organize.assemble(head, events); _raw_events(final)
    bad = flp_organize.check(final, plan); assert not bad and not report["unknown"], (bad, report)
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True); open(out_path, "wb").write(final)
    folder = os.path.join(os.path.dirname(os.path.abspath(out_path)), "Build"); os.makedirs(folder, exist_ok=True)
    for (name, *_), st in zip(PARTS, states):     # each plugin state as a file, for tools/statecheck
        open(os.path.join(folder, "state - %s.plist" % name), "wb").write(plugin_plist(st))
    print("%s: %d bytes, %d channels, %d patterns, %d clips, %d notes, sections %s" % (out_path, len(final), len(PARTS), len(patterns), len(clips), len(placed), ", ".join("%s at bar %d" % (n, f) for n, f, _ in secs)))
    print("patterns: " + "; ".join("%d %s (%d notes)" % (i + 1, nm, len(rel)) for i, (nm, rel) in enumerate(patterns)))
    print("organizer: %s" % report)


def expand(data):
    """every playlist clip of a saved project back to (step, channel name, key, length, velocity)"""
    _, ev = flp_organize.parse(data); pats, clips, chan, cur, c = {}, [], {}, None, None
    for e, p in ev:
        if e == 65: cur = struct.unpack("<H", p)[0]
        elif e == 224: pats[cur] = [struct.unpack_from("<IHHIHHBBBBBBBB", p, j) for j in range(0, len(p), 24)]
        elif e == 233: clips += [(struct.unpack_from("<I", p, j)[0], struct.unpack_from("<H", p, j + 6)[0] - 0x5000, struct.unpack_from("<I", p, j + 8)[0]) for j in range(0, len(p), 88)]
        elif e == 64: c = struct.unpack("<H", p)[0]
        elif e == 203 and c is not None and c not in chan: chan[c] = flp_organize.text(p)
    out = []
    for st, pn, ln in clips:
        for n in pats[pn]:
            assert n[0] + n[3] <= ln, "a note runs past the end of its clip"
            out.append((st + n[0], chan[n[2]], n[4], n[3], n[11]))
    return sorted(out), len(clips), len(pats)


def check(path):
    data = open(path, "rb").read(); secs = sections(); ends = [(a - 1) * BAR for _, _, a in secs]
    want = []
    for name, which, *_ in PARTS:
        for s, n, k, v in part_notes(which): want.append((s, name, k, min(n, min(x for x in ends if x > s) - s), v))
    want.sort(); got, nclips, npats = expand(data); ok = got == want
    print("%s: %d clips of %d patterns play %d notes; the tab's three parts have %d; the same notes at the same steps: %s" % (os.path.basename(path), nclips, npats, len(got), len(want), "yes" if ok else "NO"))
    head, ev = flp_organize.parse(data); ev = list(ev)                      # the control: one note of the file moved one step
    for k, (e, p) in enumerate(ev):
        if e == 224: q = bytearray(p); struct.pack_into("<I", q, 0, struct.unpack_from("<I", q, 0)[0] + 1); ev[k] = (e, bytes(q)); break
    moved = expand(flp_organize.assemble(head, ev))[0] == want
    print("control: one note moved one step still reads as the same: %s (must be no)" % ("yes" if moved else "no"))
    bad = flp_organize.check(data, None); print("named and colour coded everywhere: %s" % ("yes" if not bad else bad))
    tempo = [struct.unpack("<I", p)[0] / 1000 for e, p in flp_organize.parse(data)[1] if e == 156]; print("tempo %s, no tempo point in a pattern: %s" % (tempo, not any(e == 223 for e, _ in ev)))
    return 0 if ok and not moved and not bad and tempo == [BPM] else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or sys.argv[1].startswith("-") or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)   # ("--check" alone once built a project NAMED --check)
    build(sys.argv[1])
