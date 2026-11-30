#!/usr/bin/env python3
"""FROST FUNK BASS: EVERYTHING SIDE BY SIDE in one FL Studio project (his ask, 2026-11-25, on reel 15: "can you put this all
in fl studio so i undestand what is going on"). Written without the screen.
    ~/.local/share/flstudio-mcp/.venv/bin/python tools/fl_compare_project.py <out.flp>            build it
    ~/.local/share/flstudio-mcp/.venv/bin/python tools/fl_compare_project.py --check <out.flp>    read it back, with a control
What is in it, top to bottom (one playlist track each). ONE SWITCH: the playlist track's light. Every channel-rack switch
is on; a track that does not play has its light off, so FL draws it dim. To try another bass: turn off the lights of the
three playing bass tracks and turn on the three of the one to hear (or solo one track to hear a part alone).
  our three bass parts (roots, octave line, chords), three ways, named by the plugin's own cards:
      Soft (before)       Soft / Soft / Soft Clean, as the Soft project had them (muted)
      Soft Deep           all three on Soft Deep, octave line 14 dB and chords 15 dB under the roots, measured (PLAYS: its tone
                          measured closest to the record's bass, 440-880 Hz -20.0 dB against the record's -20.2)
      Soft Deep + Clean   roots and octave line on Soft Deep, the chords on Soft Clean 8 dB under the roots, measured (muted)
  the record, split by Demucs (Packs > Samples > 7 Songs > Thundercat - Them Changes, all 6 dB under the record):
      Record - Bass (muted, right under our versions) | Record - Drums (PLAYS) | Record - Other, guitar and keys (PLAYS)
      Record - Singing (muted) | Record - Whole Song (muted)
  Each version's Volume knobs put it at the record bass file's loudness (-25.1 LUFS, all three measured on tools/render of
  the same notes), so swapping one for another is fair; with drums and other each version peaks -2.2 to -2.4 dBFS.
Timing: our notes start at bar 2 and the record's audio 61 ms before (8 ticks at 96 a beat), so the tab's bar 1, 0.0648 s
into the record (tools/tempo_fit.py), lands 3.6 ms early at most. The section markers are the tab's, a bar later.
The audio-clip channel is copied from his own FL 26.1.2 project "Bass Maker" (its guitar take); its colour is not.
NOT PROVEN BY THIS FILE: that FL opens it, and that FL plays the audio at its own speed. Open it in FL and look."""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import fl_project as fp
from fl_project import flp_organize, _raw_events, _blocks, _event, u, t

LIB = "~/Music/FL Samples/7 Songs/Thundercat - Them Changes"
DONOR = "~/Documents/Image-Line/FL Studio/Projects/Bass Maker/Bass Maker.flp"
AUDIO = [  # channel and playlist track name, file, family, plays. Record - Bass first, so it sits right under our versions
    ("Record - Bass", "3 Them Changes - bass.wav", "Bass", False),
    ("Record - Drums", "2 Them Changes - drums.wav", "Drums", True),
    ("Record - Other (guitar, keys)", "4 Them Changes - other (guitar, keys).wav", "Guitar", True),
    ("Record - Singing", "5 Them Changes - singing.wav", "Vocals", False),
    ("Record - Whole Song", "1 Them Changes - whole song.wav", "FX", False),
]
VERSIONS = [  # name (the plugin's own card names), sound for roots and octave line, sound for the chords, Volume knobs (dB), plays
    ("Soft (before)", "soft", "softclean", (-10.1, -10.1, -13.1), False),
    ("Soft Deep", "softdeep", "softdeep", (-6.4, -21.4, -23.4), True),
    ("Soft Deep + Clean", "softdeep", "softclean", (-6.2, -21.2, -13.2), False),
]
PARTS3 = [("Roots", "roots"), ("Octave Line", "secondary"), ("Chords", "main")]
fp.PARTS = [("%s - %s" % (v, p), which, "%s - %s" % (v, p), (s2 if which == "main" else s1), vols[i])
            for v, s1, s2, vols, _ in VERSIONS for i, (p, which) in enumerate(PARTS3)]
fp.FAMILIES = {n: "Bass" for n, *_ in fp.PARTS}                # the names say the sound, not "Bass"
FAMS = dict(fp.FAMILIES, **{name: fam for name, _, fam, _ in AUDIO})
PLAYS = [on for *_, on in VERSIONS for _ in PARTS3] + [on for *_, on in AUDIO]   # playlist track by track (the channels all stay on)
OFF = fp.BAR                                                  # everything one bar later, so the record can start before bar 1
LEAD = round(fp.BAR1 * fp.BPM / 60 * fp.PPQ)                  # 0.0648 s = 8.47 ticks -> 8 (61 ms)
SONG_S = 188.5

_laid = fp.laid_out
def shifted():
    secs, patterns, clips, placed = _laid()
    return ([(n, f + 1, a + 1) for n, f, a in secs], patterns, [(s + OFF, p, l, k) for s, p, l, k in clips], [(s + OFF, *r) for s, *r in placed])
fp.laid_out = shifted
_sections = fp.sections            # (left unpatched: laid_out reads it; the markers come out of shifted())


def add_audio(data):
    dn = open(DONOR, "rb").read(); de = _raw_events(dn); db = _blocks(de)
    assert de[0][3].startswith(b"26.1.2"), de[0][3]
    tpl = next(b for b in db if any(de[k][2] == 21 and de[k][3] == b"\x04" for k in range(*b)))
    tch = struct.unpack("<H", de[tpl[0]][3])[0]
    ditems = next(x[3] for x in de if x[2] == 233)
    item = next(ditems[j:j + 88] for j in range(0, len(ditems), 88) if struct.unpack_from("<H", ditems, j + 6)[0] == tch)
    ev = _raw_events(data); eb = _blocks(ev)
    top = max(struct.unpack("<H", ev[b[0]][3])[0] for b in eb); ntracks = len(fp.PARTS)
    arr = next(k for k, x in enumerate(ev) if x[2] == 233); items = ev[arr][3]
    ids = max([struct.unpack_from("<I", items, j + 32)[0] for j in range(0, len(items), 88)] + [0x0b])
    length = round(SONG_S * fp.BPM / 60 * fp.PPQ); blocks, new = bytearray(), bytearray()
    for n, (name, f, fam, _) in enumerate(AUDIO):
        path = os.path.join(LIB, f); assert os.path.exists(path), path
        ch = top + 1 + n
        for k in range(*tpl):
            s, en, e, p = de[k]
            if e == 64: blocks += _event(64, struct.pack("<H", ch))
            elif e == 203: blocks += _event(203, u(name))
            elif e == 196: blocks += _event(196, u(path))
            elif e == 104: blocks += _event(104, struct.pack("<H", ntracks + 1 + n))
            elif e == 128: blocks += _event(128, flp_organize.colour4(flp_organize.FAMILIES[fam]))  # not the donor's purple, which the
                                                                                                    # organizer keeps as a hand pick
            else: blocks += dn[s:en]
        r = bytearray(item); ids += 1
        struct.pack_into("<I", r, 0, OFF - LEAD); struct.pack_into("<H", r, 6, ch); struct.pack_into("<I", r, 8, length)
        struct.pack_into("<H", r, 12, 499 - (ntracks + n)); struct.pack_into("<I", r, 32, ids); new += r
    cut = ev[eb[-1][1]][0]; s233, e233 = ev[arr][0], ev[arr][1]; assert cut <= s233
    out = bytearray(data[:cut]) + blocks + data[cut:s233] + _event(233, items + bytes(new)) + data[e233:]
    at = 8 + struct.unpack_from("<I", data, 4)[0]; struct.pack_into("<I", out, at + 4, len(out) - at - 8)
    struct.pack_into("<H", out, 10, struct.unpack_from("<H", data, 10)[0] + len(AUDIO))
    return bytes(out)


def mute(data):
    """One switch, in the playlist where he works: every channel-rack switch on (event 0 in a channel block), and the
    tracks that do not play muted by their playlist light (byte 12 of track n's event 238: 1 on, 0 muted; FL then dims
    the light and the clips, a lightness cue, not a colour one)"""
    out = bytearray(data); cur = None; seen = set(); n = t = 0
    for s, en, e, p in _raw_events(data):
        if e == 64: cur = struct.unpack("<H", p)[0]
        elif e == 0 and cur is not None and cur not in seen:
            seen.add(cur); out[s + 1:en] = b"\x01"; n += 1
        elif e == 238:
            if t < len(PLAYS): assert p[12] == 1; out[en - len(p) + 12] = 1 if PLAYS[t] else 0
            t += 1
    assert n == len(PLAYS) and t >= len(PLAYS), (n, t, len(PLAYS))
    return bytes(out)


def build(out_path):
    fp.build(out_path)
    data = mute(add_audio(open(out_path, "rb").read()))
    plan = {"families": FAMS, "markers": [[f, n] for n, f, _ in shifted()[0]]}
    final, report = flp_organize.organize(data, plan, force=False)
    head, events = flp_organize.parse(final); events = list(events)
    names = [k for k, (e, p) in enumerate(events) if e == 239]
    want = [n for n, *_ in fp.PARTS] + [n for n, *_ in AUDIO]
    for k, name in zip(names, want): events[k] = (239, u(name))       # every playlist track named for its part
    final = flp_organize.assemble(head, events); _raw_events(final)
    bad = flp_organize.check(final, plan); assert not bad and not report["unknown"], (bad, report)
    open(out_path, "wb").write(final)
    print("audio: %d clips at tick %d (bar 2 less %d ticks, 61 ms), %d ticks long; on: %s" % (len(AUDIO), OFF - LEAD, LEAD, round(SONG_S * fp.BPM / 60 * fp.PPQ),
          ", ".join(n for n, on in zip(want, PLAYS) if on)))


def check(path):
    data = open(path, "rb").read(); secs = _sections(); ends = [(a - 1) * fp.BAR for _, _, a in secs]
    want = sorted((OFF + s, name, k, min(n, min(x for x in ends if x > s) - s), v) for name, which, *_ in fp.PARTS for s, n, k, v in fp.part_notes(which))
    _, ev = flp_organize.parse(data); ev = list(ev)
    pats, items, chan, onoff, cur, c = {}, [], {}, {}, None, None
    for e, p in ev:
        if e == 65: cur = struct.unpack("<H", p)[0]
        elif e == 224: pats[cur] = [struct.unpack_from("<IHHIHHBBBBBBBB", p, j) for j in range(0, len(p), 24)]
        elif e == 233: items = [p[j:j + 88] for j in range(0, len(p), 88)]
        elif e == 64: c = struct.unpack("<H", p)[0]
        elif e == 203 and c is not None and c not in chan: chan[c] = flp_organize.text(p)
        elif e == 0 and c is not None and c not in onoff: onoff[c] = p == b"\x01"
    notes, audio = [], []
    for r in items:
        st, ref, ln, tr = struct.unpack_from("<I", r, 0)[0], struct.unpack_from("<H", r, 6)[0], struct.unpack_from("<I", r, 8)[0], 499 - struct.unpack_from("<H", r, 12)[0]
        if ref >= 0x5000:
            for n in pats[ref - 0x5000]: notes.append((st + n[0], chan[n[2]], n[4], n[3], n[11]))
        else: audio.append((chan[ref], st, ln, tr))
    notes.sort(); ok = notes == want
    print("%d notes on %d channels; the tab's three parts three times, a bar later: %d; the same: %s" % (len(notes), len(fp.PARTS), len(want), "yes" if ok else "NO"))
    moved = [(a + (1 if i == 0 else 0), *b) for i, (a, *b) in enumerate(notes)] == want
    print("control: the first note moved one tick reads as the same: %s (must be no)" % ("yes" if moved else "no"))
    print("audio clips: " + "; ".join("%s at tick %d, %d ticks, track %d" % a for a in audio))
    aok = [a[0] for a in audio] == [n for n, *_ in AUDIO] and all(a[1] == OFF - LEAD for a in audio)
    rack_off = [chan[k] for k in sorted(chan) if not onoff.get(k)]
    print("channel rack: all %d switches on: %s" % (len(chan), "yes" if not rack_off else "NO, off: " + ", ".join(rack_off)))
    lights = [p[12] for e, p in ev if e == 238]                       # track n's playlist light
    tname = {}
    for r in items:
        ref, tr = struct.unpack_from("<H", r, 6)[0], 499 - struct.unpack_from("<H", r, 12)[0]
        tname.setdefault(tr, chan[pats[ref - 0x5000][0][2]] if ref >= 0x5000 else chan[ref])
    on = [tname[k] for k in sorted(tname) if lights[k]]; off = [tname[k] for k in sorted(tname) if not lights[k]]
    print("playlist, plays: %s\nplaylist, muted (light off): %s" % (", ".join(on), ", ".join(off)))
    names = [x[0] for x in fp.PARTS] + [x[0] for x in AUDIO]
    oknames = [tname[k] for k in sorted(tname)] == names and on == [n for n, q in zip(names, PLAYS) if q] and not rack_off
    flip = list(lights); flip[0] ^= 1                                  # control: one light flipped must read differently
    print("control: track 1's light flipped reads as the same plan: %s (must be no)" % ("yes" if [tname[k] for k in sorted(tname) if flip[k]] == on else "no"))
    bad = flp_organize.check(data, {"families": FAMS}); print("named and colour coded everywhere: %s" % ("yes" if not bad else bad))
    fams = {name: fam for name, _, fam, _ in AUDIO}; cols, c2 = {}, None
    for e, p in ev:
        if e == 64: c2 = struct.unpack("<H", p)[0]
        elif e == 128 and c2 is not None and c2 not in cols: cols[c2] = p[:3]
    wrong = [chan[k] for k in chan if chan[k] in fams and cols.get(k) != bytes(flp_organize.FAMILIES[fams[chan[k]]])]
    print("record channels in their family colour: %s" % ("yes" if not wrong else "NO: " + ", ".join(wrong)))
    muted = [r for r in items if struct.unpack_from("<H", r, 18)[0] & 0x2000]          # FL's clip-mute bit: a grey clip with an X
    ctl = bytearray(items[0]); struct.pack_into("<H", ctl, 18, struct.unpack_from("<H", ctl, 18)[0] | 0x2000)
    print("clips muted in the playlist: %d of %d (control: a clip with the mute bit set reads as muted: %s)" % (len(muted), len(items), "yes" if struct.unpack_from("<H", ctl, 18)[0] & 0x2000 else "NO"))
    return 0 if ok and not moved and aok and oknames and not bad and not muted and not wrong else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)
    build(sys.argv[1])
