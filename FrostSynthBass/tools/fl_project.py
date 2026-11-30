#!/usr/bin/env python3
"""FROST SYNTH BASS: the record's break and its main riff as an organized FL Studio project, written without the screen.
    PY=~/.local/share/flstudio-mcp/.venv/bin/python
    $PY tools/fl_project.py <out.flp>            build it (and Build/state - <channel>.plist beside it, for tools/statecheck)
    $PY tools/fl_project.py --check <out.flp>    its notes against the tables below and the record's own lists, with controls

What it writes (the house rules: FrostMilano .claude/skills/fl-studio-project). One channel, "Synth Bass": Frost Synth
Bass, sound Holy Ghost, on its own mixer track, bass blue, named everywhere. Two sections on one playlist track:
    Break (bars 1-12)   the record's breakdown at 3:06, where its bass is this synth alone. Three patterns:
                            Synth Bass - Hit            the long B-flat on beat 1                        (bars 1-3, 5, 6, 8-12)
                            Synth Bass - Hit + pickup   the same, and a short B-flat on the "and" of 4   (bar 4)
                            Synth Bass - Hit + walk-up  the same, then G, G-sharp, A in eighth notes      (bar 7)
    Riff (bars 13-16)   the two bars of the main riff at 0:20 (Synth Bass - Riff A, Riff B), played twice. On the record
                        this is a bass guitar with the synth under its long D: here the synth plays all of it, so he
                        can hear what it does with the riff. It is NOT a match (README "The main riff": 7.1 dB from the
                        record note by note, where the record is 3.3 from itself).
  markers "Break" at bar 1 and "Riff" at bar 13, 104.1 BPM, SONG mode. On the record the riff comes first; here the
  break does, because it is the sound this plugin was measured from.
The notes are the record's, put on the sixteenth grid: reference/break-12-bars-notes.csv and
reference/riff-two-bars-notes.csv hold them at the record's own times (tools/notes_vs_record.py checks both lists
against the record). --check proves the file plays the tables below, that the tables are those lists rounded to the
nearest sixteenth, and that a note moved in the file or a grid moved a sixteenth fails. Left out: a 70 ms stab on G
that leads into the break's bar 1, and the riff's very first pickup (it sits before the bar).
The Tune knob is left at 0 (concert pitch, for playing with his own instruments). The record sits 31 cents sharp: set
Tune to +31 to play along with it.

Where it starts: FrostBass/reference/fl-blank-with-frost-funk-bass.flp, his own blank FL 26 project with Frost Funk
Bass on one channel (read by path, not copied). That channel's wrapper record is re-addressed to this plugin: FL names
an Audio Unit by three four-letter codes (chunk 52: manufacturer, type, subtype, each back to front), a name (chunk 54:
FL's own name for an AU is the part after "Frost: ") and the plugin's own saved state (chunk 53, a property list). The
state is the built plugin's own (reference/fresh-state.plist, from tools/statecheck --fresh) with the sound set here.
NOT PROVEN BY THIS FILE: that FL opens it. Only FL can say, and opening a project replaces the one he has open. FL must
also have listed Frost Synth Bass first (its own scan, after a restart of FL): opened before that, FL says "Missing".
So build it into FrostSynthBass/fl-project/, not into his Projects folder, until FL has opened it once.
"""
import csv, os, plistlib, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.expanduser("~/RiderProjects/FrostMilano/scripts/fl-organize"))
import flp_organize as flo

TEMPLATE = os.path.join(ROOT, "..", "FrostBass", "reference", "fl-blank-with-frost-funk-bass.flp")
BPM = 104.1            # the break's own tempo, and
BAR1 = 186.694         # where the break's bar 1 sits on the record, s: the straight line through its sixteen notes' starts
                       # (least squares; a drummer, not a clock: the notes sit up to 59 ms either side of it)
RIFF_BARS = (20.640, 22.950)   # where the riff's two bars start on the record, s (each bar's long D)
PPQ = 96; SIXTEENTH = PPQ // 4; BAR = 4 * PPQ
# ---- the channels: name, plugin, sound, knobs by the plugin's own parameter number, mixer track
CHANNELS = [
    ("Synth Bass", "synth", "holyghost", {}, 1),
]
# ---- the patterns: (name, channel, [(sixteenth from the bar's start, length in sixteenths, key)])
HIT = [(0, 4, 34)]
RIFF_A = [(0, 2, 38), (2, 1, 38), (4, 1, 33), (5, 1, 36), (7, 1, 38), (15, 1, 36)]   # ... and the pickup into the next bar
RIFF_B = [(0, 3, 38), (4, 1, 33), (5, 1, 36), (7, 2, 38), (14, 1, 36)]
PATTERNS = [
    ("Synth Bass - Hit", 0, HIT),
    ("Synth Bass - Hit + pickup", 0, HIT + [(14, 1, 34)]),
    ("Synth Bass - Hit + walk-up", 0, HIT + [(10, 2, 31), (12, 2, 32), (14, 2, 33)]),
    ("Synth Bass - Riff A", 0, RIFF_A),
    ("Synth Bass - Riff B", 0, RIFF_B),
]
BREAK = [1, 1, 1, 2, 1, 1, 3, 1, 1, 1, 1, 1]      # which pattern each of the break's twelve bars plays
RIFF_FROM = 12                                    # the riff's first bar, counted from 0
# the playlist: (bar from 0, pattern number, length in sixteenths). The last riff bar is cut before its pickup: nothing follows it.
CLIPS = [(bar, pat, 16) for bar, pat in enumerate(BREAK)] + [(RIFF_FROM + i, pat, 14 if i == 3 else 16) for i, pat in enumerate([4, 5, 4, 5])]
SECTIONS = [[1, "Break"], [13, "Riff"]]


def table():
    """every note the tables play: (sixteenth from bar 1, length, key, channel name)"""
    out = []
    for bar, pat, length in CLIPS:
        name, channel, rows = PATTERNS[pat - 1]
        out += [(bar * 16 + s, n, k, CHANNELS[channel][0]) for s, n, k in rows if s < length]
    return sorted(out)


# one playlist clip of a pattern as FL 26.1.2 writes it (88 bytes; from his project "Midnight Highway Bass v5 with song")
# CLIP flags at [18:20] are 0x0040, a plain live clip. They were 0x3040, and 0x2000 is FL's clip MUTE: FL drew every clip grey
# with an X and played nothing from it (found 2026-11-27 in Them Changes - everything side by side; MegaJam's build_song.py knew).
CLIP = bytes.fromhex("000000000050025000540000f10100007800400040648080ffffffffffffffff05000000000000000000000000000000000000000000803f0000000000000000000000000000f03f00000000ffffffff0000000000000000")


def with_knobs(state, knobs):
    """an Audio Unit's saved state with some knobs set: its "data" is scope, element, count, then (number, value) pairs"""
    data = bytearray(state["data"]); scope, element, count = struct.unpack_from(">III", data, 0)
    assert (scope, element) == (0, 0) and len(data) == 12 + 8 * count
    left = dict(knobs)
    for i in range(count):
        number = struct.unpack_from(">I", data, 12 + 8 * i)[0]
        if number in left: struct.pack_into(">f", data, 16 + 8 * i, left.pop(number))
    assert not left, left
    out = dict(state); out["data"] = bytes(data)
    return out


def wrapper(funk_bass_213, plugin, sound, knobs):
    """FL's wrapper record for a channel: the template's Frost Funk Bass record with its state set, or re-addressed to Frost Synth Bass"""
    out = bytearray(funk_bass_213[:4]); at = 4; seen = set(); made = None
    while at < len(funk_bass_213):
        chunk, size = struct.unpack_from("<IQ", funk_bass_213, at); body = funk_bass_213[at + 12:at + 12 + size]; at += 12 + size
        if chunk == 52:
            assert body == b"LMrFumuaknFF\0\0\0\0", body     # FrML, aumu, FFnk, each back to front
            if plugin == "synth": body = b"LMrF" + b"umua" + b"BySF" + bytes(4)
        elif chunk == 54:
            assert body == b"Frost Funk Bass", body
            if plugin == "synth": body = b"Frost Synth Bass"
        elif chunk == 53:
            assert body[12:18] == b"bplist"
            if plugin == "synth":
                state = plistlib.load(open(os.path.join(ROOT, "reference", "fresh-state.plist"), "rb"))
                assert state["subtype"] == struct.unpack(">I", b"FSyB")[0] and state["type"] == struct.unpack(">I", b"aumu")[0] and state["manufacturer"] == struct.unpack(">I", b"FrML")[0]
                state["frost-synth-bass-sound"] = sound
            else:
                state = plistlib.loads(body[12:]); assert state["subtype"] == struct.unpack(">I", b"FFnk")[0]
                state["frost-funk-bass-sound"] = sound
            made = plistlib.dumps(with_knobs(state, knobs), fmt=plistlib.FMT_BINARY)
            body = struct.pack("<IQ", 0, len(made)) + made
        seen.add(chunk); out += struct.pack("<IQ", chunk, len(body)) + body
    assert {52, 53, 54} <= seen and at == len(funk_bass_213)
    return bytes(out), made


def build(out_path):
    head, events = flo.parse(open(TEMPLATE, "rb").read()); events = list(events)
    assert events[0][0] == 199 and events[0][1].startswith(b"26."), events[0]
    # the template's channel blocks: each runs from its event 64 up to the next 64, or through its closing event 51
    starts = [i for i, (e, _) in enumerate(events) if e == 64]; ends = []
    for a in starts:
        b = a + 1
        while b < len(events) and events[b][0] not in (51, 64): b += 1
        ends.append(b + 1 if b < len(events) and events[b][0] == 51 else b)
    last_end = ends[-1]
    after = next(i for i in range(last_end, len(events)) if events[i][0] == 233)       # the playlist's clips come after every channel
    block = next((a, b) for a, b in zip(starts, ends) if any(e == 203 and flo.text(p) == "Frost Funk Bass" for e, p in events[a:b]))
    channels, states = [], []
    for number, (name, plugin, sound, knobs, insert) in enumerate(CHANNELS):
        mine = []
        for e, p in events[block[0]:block[1]]:
            if e == 64: p = struct.pack("<H", number)
            elif e == 203: p = flo.utf16(name)
            elif e == 213:
                p, state = wrapper(p, plugin, sound, knobs); states.append(state)
            elif e == 104: p = struct.pack("<H", insert)
            mine.append((e, p))
        channels.append(mine)
    note = lambda step, length, key, channel: struct.pack("<IHHIHHBBBBBBBB", step * SIXTEENTH, 0x4000, channel, length * SIXTEENTH - 6, key, 0, 0x78, 0, 0x40, 0, 0x40, 100, 0x80, 0x80)
    first226 = next(i for i, (e, _) in enumerate(events) if e == 226)
    notes = [ev for n, (_, channel, rows) in enumerate(PATTERNS) for ev in ((65, struct.pack("<H", n + 1)), (224, b"".join(note(s, l, k, channel) for s, l, k in rows)))]
    names = [ev for n, (name, _, _) in enumerate(PATTERNS) for ev in ((65, struct.pack("<H", n + 1)), (193, flo.utf16(name)), (157, b"\xff" * 4), (158, b"\xff" * 4), (164, bytes(4)))]
    clips = b""
    for i, (bar, pat, length) in enumerate(CLIPS):
        c = bytearray(CLIP)
        struct.pack_into("<I", c, 0, bar * BAR); struct.pack_into("<H", c, 4, 0x5000); struct.pack_into("<H", c, 6, 0x5000 + pat)
        struct.pack_into("<I", c, 8, length * SIXTEENTH); struct.pack_into("<H", c, 12, 499 - PATTERNS[pat - 1][1]); struct.pack_into("<I", c, 32, 0x0c + i)
        clips += bytes(c)
    assert events[after][0] == 233 and len(events[after][1]) == 0
    events = events[:first226] + notes + events[first226:starts[0]] + channels[0] + names + [ev for c in channels[1:] for ev in c] + events[last_end:after] + [(233, clips)] + events[after + 1:]
    for i, (e, p) in enumerate(events):      # the tempo, pattern 1 showing, SONG mode
        if e == 156: events[i] = (e, struct.pack("<I", int(round(BPM * 1000))))
        elif e == 67: events[i] = (e, struct.pack("<H", 1))
        elif e == 9: events[i] = (e, b"\x01")
    plan = {"markers": SECTIONS}
    final, report = flo.organize(flo.assemble(head, events), plan, force=True)
    # the playlist tracks: the organizer names a track of several patterns after its family ("Bass" three times); each gets its channel's name
    head2, events2 = flo.parse(final); events2 = list(events2); mine = [i for i, (e, p) in enumerate(events2) if e == 239 and flo.text(p) == "Bass"]
    assert len(mine) in (0, len(CHANNELS)), (len(mine), "playlist tracks named by the organizer")
    for i, (name, *_) in zip(mine, CHANNELS): events2[i] = (239, flo.utf16(name))
    final = flo.assemble(head2, events2)
    problems = flo.check(final, plan); assert not problems and not report["unknown"], (problems, report)
    folder = os.path.join(os.path.dirname(os.path.abspath(out_path)), "Build"); os.makedirs(folder, exist_ok=True)
    open(out_path, "wb").write(final)
    for (name, *_), state in zip(CHANNELS, states): open(os.path.join(folder, "state - %s.plist" % name), "wb").write(state)
    print("%s: %d bytes, %d channels, %d patterns, %d clips, %d notes, %.1f BPM" % (out_path, len(final), len(CHANNELS), len(PATTERNS), len(CLIPS), len(table()), BPM))
    print("organizer: %s" % report)


def played(data):
    """every playlist clip of a saved project back to (sixteenth from bar 1, length in sixteenths, key, channel name), and what each channel is addressed to"""
    _, events = flo.parse(data); patterns, clips, cur, chan, names, plugins = {}, [], None, None, {}, {}
    for e, p in events:
        if e == 65: cur = struct.unpack("<H", p)[0]
        elif e == 224: patterns[cur] = [struct.unpack_from("<IHHIHHBBBBBBBB", p, j) for j in range(0, len(p), 24)]
        elif e == 233: clips = [(struct.unpack_from("<I", p, j)[0], struct.unpack_from("<H", p, j + 6)[0] - 0x5000, struct.unpack_from("<I", p, j + 8)[0]) for j in range(0, len(p), 88)]
        elif e == 64: chan = struct.unpack("<H", p)[0]
        elif e == 203 and chan is not None and chan not in names: names[chan] = flo.text(p)
        elif e == 213 and chan is not None:
            at = 4
            while at < len(p):
                chunk, size = struct.unpack_from("<IQ", p, at); body = p[at + 12:at + 12 + size]; at += 12 + size
                if chunk == 52: plugins.setdefault(chan, [None, None])[0] = body
                if chunk == 54: plugins.setdefault(chan, [None, None])[1] = body
    out = sorted(((start + n[0]) / SIXTEENTH, (n[3] + 6) / SIXTEENTH, n[4], names[n[2]]) for start, pat, length in clips for n in patterns[pat] if n[0] < length)
    return out, len(clips), len(patterns), {names[c]: tuple(v) for c, v in plugins.items()}


def on_the_grid(rows, steps, bar_starts, shift=0.0):
    """the furthest any of the record's note starts sits from its sixteenth, s: rows are (start_s, key), steps (bar, sixteenth, key)"""
    beat = 60.0 / BPM; worst = 0
    if [k for _, k in rows] != [k for _, _, k in steps]: return None
    for (start, _), (bar, step, _) in zip(rows, steps): worst = max(worst, abs(start - (bar_starts[bar] + shift + step * beat / 4)))
    return worst


def check(path):
    say = lambda ok, what: (print("%s  %s" % ("ok  " if ok else "FAIL", what)), ok)[1]
    data = open(path, "rb").read(); got, nclips, npats, plugins = played(data); want = [(float(s), float(n), k, c) for s, n, k, c in table()]
    ok = say(got == want, "%d clips of %d patterns play %d notes; the tables have %d; the same notes at the same steps on the same channels" % (nclips, npats, len(got), len(want)))
    head, events = flo.parse(data); events = list(events)     # control: the file with one note moved a sixteenth
    for i, (e, p) in enumerate(events):
        if e == 224: q = bytearray(p); struct.pack_into("<I", q, 0, struct.unpack_from("<I", q, 0)[0] + SIXTEENTH); events[i] = (e, bytes(q)); break
    ok &= say(played(flo.assemble(head, events))[0] != want, "control: with one note moved a sixteenth the file no longer reads as the tables")
    load = lambda name: [(float(r["start_s"]), int(r["pitch_midi"])) for r in csv.DictReader(open(os.path.join(ROOT, "reference", name)))]
    # the break against the record: every note from BAR1 on one grid; half a sixteenth is 72 ms, and a drummer's own spread here is 59
    rows = load("break-12-bars-notes.csv"); steps = [(0, s, k) for s, _, k, c in table() if s < RIFF_FROM * 16]
    worst = on_the_grid(rows, steps, [BAR1]); moved = on_the_grid(rows, steps, [BAR1], 60.0 / BPM / 4)
    ok &= say(worst is not None and worst <= 0.065, "the break is the record's list on the grid: %d notes, the same keys in order, the furthest start %.0f ms from its sixteenth (65 allowed)" % (len(rows), 1000 * (worst if worst is not None else 9)))
    ok &= say(moved is not None and moved > 0.065, "control: with the grid a sixteenth late the furthest is %.0f ms, which fails" % (1000 * (moved or 0)))
    # the riff against the record: the first pass of A and B (bars 13 and 14 here), each bar from its own long D; the pickup into
    # a bar is counted back from that bar, and the record's very first pickup has no bar here
    rows = load("riff-two-bars-notes.csv")[1:]; guitar = [(s - RIFF_FROM * 16, k) for s, _, k, c in table() if RIFF_FROM * 16 <= s < (RIFF_FROM + 2) * 16][:len(rows)]
    steps = [(0 if s < 15 else 1, s if s < 15 else s - 16, k) for s, k in guitar]
    worst = on_the_grid(rows, steps, list(RIFF_BARS)); moved = on_the_grid(rows, steps, list(RIFF_BARS), 60.0 / BPM / 4)
    ok &= say(worst is not None and worst <= 0.072, "the riff is the record's list on the grid: %d notes, the same keys in order, the furthest start %.0f ms from its sixteenth (72 allowed: half a sixteenth)" % (len(rows), 1000 * (worst if worst is not None else 9)))
    ok &= say(moved is not None and moved > 0.072, "control: with the grid a sixteenth late the furthest is %.0f ms, which fails" % (1000 * (moved or 0)))
    want_plugins = {name: ((b"LMrFumuaBySF\0\0\0\0", b"Frost Synth Bass") if plugin == "synth" else (b"LMrFumuaknFF\0\0\0\0", b"Frost Funk Bass")) for name, plugin, *_ in CHANNELS}
    ok &= say(plugins == want_plugins, "the channel names its plugin (Frost Synth Bass: FrML aumu FSyB)")
    bad = flo.check(data, None); ok &= say(not bad, "named and colour coded everywhere" + ("" if not bad else ": %s" % bad))
    tempo = [struct.unpack("<I", p)[0] / 1000 for e, p in flo.parse(data)[1] if e == 156]; ok &= say(tempo == [BPM], "tempo %s" % tempo)
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or sys.argv[1].startswith("-") or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)
    build(sys.argv[1])
