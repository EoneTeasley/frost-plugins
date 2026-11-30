#!/usr/bin/env python3
"""FROST STRINGS: the Canned Heat string line as an organized FL Studio project, written without the screen.
    PY=~/.local/share/flstudio-mcp/.venv/bin/python
    $PY tools/fl_project.py <out.flp>            build it
    $PY tools/fl_project.py --check <out.flp>    its notes against the record's own lists, with a control

What it writes (the house rules: FrostMilano .claude/skills/fl-studio-project). One channel, "Strings": Frost Strings,
sound Canned Heat, on its own mixer track, strings sky blue, named everywhere. Three patterns at the bars they sit in on
the record, so the song dropped at bar 1 lines up under them (128.105 BPM; the record's beat 1 is 14 ms in):
    Strings - Hook            bars 26-28 (0:48)     reference/hook-notes.csv
    Strings - Run and chord   bars 74-76 (2:17)     reference/run-and-held-chord-notes.csv
    Strings - Outro           bars 104-112 (3:14)   reference/outro-line-notes.csv
  markers "Hook", "Run and chord" and "Outro", SONG mode. Every note is on FL's sixteenth grid: the lists' times count
  from the record's beat 1 (14 ms in), and the record under them is the copy with those 14 ms cut off its head.
  The record: an audio clip "Canned Heat - the record" on playlist track 2 from bar 1, its own channel (grey, FX family)
  on mixer insert 2, copied from the one audio-clip channel of DONOR (his FL 26.1.2 project) and re-pointed at RECORD.
FL scanned Frost Strings on 2026-11-25 (03:23) and it is filed under Generators > Frost, so the project opens it by name.

Where it starts: FrostBass/reference/fl-blank-with-frost-funk-bass.flp (his blank FL 26 project with Frost Funk Bass on
one channel, read by path). That channel's wrapper record is re-addressed to Frost Strings: chunk 52 (FrML aumu FStr,
each back to front), chunk 54 (FL's name for it) and chunk 53 (the built plugin's own fresh state, reference/
fresh-state.plist from `tools/hosttest <bundle> <dir> --fresh-state <file>`). The playlist clip record and the reader
of a saved project are Frost Synth Bass's (FrostSynthBass/tools/fl_project.py, used by path, never copied).
"""
import csv, os, plistlib, struct, sys, importlib.util

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.expanduser("~/RiderProjects/FrostMilano/scripts/fl-organize"))
import flp_organize as flo
_spec = importlib.util.spec_from_file_location("fsb_project", os.path.join(ROOT, "..", "FrostSynthBass", "tools", "fl_project.py"))
fsb = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(fsb)

TEMPLATE = os.path.join(ROOT, "..", "FrostBass", "reference", "fl-blank-with-frost-funk-bass.flp")
# the record, as an audio clip on its own playlist track under the strings: the channel is copied from one of his own FL
# 26.1.2 projects that holds one audio clip (FL saved it; read by path, nothing in it is changed), re-pointed at RECORD
DONOR = os.path.expanduser("~/Documents/Image-Line/FL Studio/Projects/Baseball Mix/Build/cal.flp")
SONGDIR = os.path.expanduser("~/Music/FL Samples/7 Songs/Jamiroquai - Canned Heat (strings)")
RECORD = os.path.join(SONGDIR, "Full song", "2 Canned Heat - from beat 1 (the first 14 ms cut off, for the grid).wav")
RECORD_NAME = "Canned Heat - the record"
BPM = 128.105; PPQ = 96; BAR = 4 * PPQ
SECTIONS = [("Strings - Hook", "Hook", "hook-notes.csv"), ("Strings - Run and chord", "Run and chord", "run-and-held-chord-notes.csv"),
            ("Strings - Outro", "Outro", "outro-line-notes.csv")]
# The record is played, not clicked: by the outro its beat sits about 18 ms later than in the hook and the run (README "The
# record's beat drifts"). The notes stay on the sixteenths inside their pattern, and the outro's clip goes in the playlist 4
# ticks after its bar (19.5 ms at this tempo: FL's grid here is 96 a beat, so 4 ticks is the nearest to 18 ms), so in FL it
# plays where the record does.
LATE_TICKS = {"Outro": 4}
LATE_S = {"Outro": 0.018}   # what the record measured (the check holds the clip within 3 ms of it)


def notes_of(name):
    out = []
    for row in open(os.path.join(ROOT, "reference", name)):
        p = row.strip().split(",")
        try: out.append((float(p[0]), float(p[1]), int(p[2]), int(p[3])))
        except (ValueError, IndexError): pass
    return out


BEAT0 = 0.014   # the record's beat 1 is 14 ms in: a note's tick counts from there, so the notes sit ON the grid, and the record
                # goes on the playlist as a copy with those 14 ms trimmed off its head (RECORD), so its beat 1 is bar 1 too


def tick(t): return int(round((t - BEAT0) * BPM / 60 * PPQ))


def layout():
    """each section: (pattern name, marker, first bar from 0, bars long, [(tick in the pattern, length, key, velocity)])"""
    out = []
    for pattern, marker, csvname in SECTIONS:
        ns = notes_of(csvname); first = min(tick(a) for a, *_ in ns) // BAR; last = -(-max(tick(b) for _, b, *_ in ns) // BAR)
        out.append((pattern, marker, first, last - first, [(tick(a) - first * BAR, tick(b) - tick(a), k, v) for a, b, k, v in ns]))
    return out


def strings_wrapper(record):
    """the template channel's wrapper record (event 213), re-addressed from Frost Funk Bass to Frost Strings"""
    chunks, at = [], 4
    while at < len(record):
        cid, size = struct.unpack_from("<IQ", record, at); chunks.append([cid, record[at + 12:at + 12 + size]]); at += 12 + size
    assert at == len(record)
    state = plistlib.load(open(os.path.join(ROOT, "reference", "fresh-state.plist"), "rb"))
    assert (state["manufacturer"], state["type"], state["subtype"]) == tuple(struct.unpack(">I", c)[0] for c in (b"FrML", b"aumu", b"FStr"))
    assert state.get("frost-strings-sound") == "canned-heat"
    made = plistlib.dumps(state, fmt=plistlib.FMT_BINARY); seen = set()
    for c in chunks:
        if c[0] == 52: assert c[1] == b"LMrFumuaknFF\0\0\0\0", c[1]; c[1] = b"LMrFumuartSF\0\0\0\0"   # FrML aumu FStr, back to front
        elif c[0] == 54: assert c[1] == b"Frost Funk Bass", c[1]; c[1] = b"Frost Strings"
        elif c[0] == 53: assert c[1][12:18] == b"bplist"; c[1] = struct.pack("<IQ", 0, len(made)) + made
        seen.add(c[0])
    assert {52, 53, 54} <= seen
    return record[:4] + b"".join(struct.pack("<IQ", cid, len(body)) + body for cid, body in chunks), made


def record_channel():
    """-> (the donor's audio-clip channel block as channel 1, named RECORD_NAME, playing RECORD, on mixer insert 2;
    the donor's playlist item of it, 88 bytes)"""
    _, ev = flo.parse(open(DONOR, "rb").read()); ev = list(ev)
    assert next(p for e, p in ev if e == 199).startswith(b"26.1.2"), "the donor must be an FL 26.1.2 project"
    s = next(i for i, (e, p) in enumerate(ev) if e == 64 and any(e2 == 21 and p2 == b"\x04" for e2, p2 in ev[i + 1:next(
        (j for j in range(i + 1, len(ev)) if ev[j][0] == 64), len(ev))]))
    j = s + 1
    while ev[j][0] not in (51, 64): j += 1
    donor_ch = struct.unpack("<H", ev[s][1])[0]; block = []
    for e, p in ev[s:j + 1 if ev[j][0] == 51 else j]:
        if e == 64: p = struct.pack("<H", 1)
        elif e == 203: p = flo.utf16(RECORD_NAME)
        elif e == 196: p = flo.utf16(RECORD)
        elif e == 104: p = struct.pack("<H", 2)
        block.append((e, p))
    assert sum(1 for e, _ in block if e == 196) == 1 and sum(1 for e, _ in block if e == 203) == 1, "donor channel not understood"
    items = next(p for e, p in ev if e == 233)
    item = next(items[k:k + 88] for k in range(0, len(items), 88) if struct.unpack_from("<H", items, k + 6)[0] == donor_ch)
    return block, item


def build(out_path):
    head, events = flo.parse(open(TEMPLATE, "rb").read()); events = list(events)
    assert events[0][0] == 199 and events[0][1].startswith(b"26."), events[0]
    sections = layout()
    # the template's channel blocks (each from its event 64 to the next 64, or through its closing 51): only the Frost
    # Funk Bass one is kept, as channel 0, and the rest of the template's channels are left out
    starts = [i for i, (e, _) in enumerate(events) if e == 64]; ends = []
    for s in starts:
        e2 = s + 1
        while e2 < len(events) and events[e2][0] not in (51, 64): e2 += 1
        ends.append(e2 + 1 if e2 < len(events) and events[e2][0] == 51 else e2)
    a, b = next((s, e2) for s, e2 in zip(starts, ends) if any(e == 203 and flo.text(p) == "Frost Funk Bass" for e, p in events[s:e2]))
    channel, state = [], None
    for e, p in events[a:b]:
        if e == 64: p = struct.pack("<H", 0)
        elif e == 203: p = flo.utf16("Strings")
        elif e == 213: p, state = strings_wrapper(p)
        elif e == 104: p = struct.pack("<H", 1)
        channel.append((e, p))
    # a note: position, flags, channel, length, key, group, fine pitch (centre), -, release, MIDI channel, pan, velocity, mods
    note = lambda pos, length, key, vel: struct.pack("<IHHIHHBBBBBBBB", pos, 0x4000, 0, max(6, length - 6), key, 0, 0x78, 0, 0x40, 0, 0x40, min(128, vel), 0x80, 0x80)
    pats = [ev for n, (_, _, _, _, rows) in enumerate(sections) for ev in ((65, struct.pack("<H", n + 1)), (224, b"".join(note(*r) for r in sorted(rows))))]
    names = [ev for n, (name, *_) in enumerate(sections) for ev in ((65, struct.pack("<H", n + 1)), (193, flo.utf16(name)), (157, b"\xff" * 4), (158, b"\xff" * 4), (164, bytes(4)))]
    clips = b""
    for i, (_, marker, first, bars, _) in enumerate(sections):
        c = bytearray(fsb.CLIP)
        struct.pack_into("<I", c, 0, first * BAR + LATE_TICKS.get(marker, 0)); struct.pack_into("<H", c, 4, 0x5000); struct.pack_into("<H", c, 6, 0x5000 + i + 1)
        struct.pack_into("<I", c, 8, bars * BAR); struct.pack_into("<H", c, 12, 499); struct.pack_into("<I", c, 32, 0x0c + i)
        clips += bytes(c)
    rec_block, rec_item = record_channel()   # the record: channel 1, playlist track 2, from bar 1, its whole length
    import soundfile as _sf
    info = _sf.info(RECORD); r = bytearray(rec_item)
    struct.pack_into("<I", r, 0, 0); struct.pack_into("<H", r, 6, 1)
    struct.pack_into("<I", r, 8, int(round(info.frames / info.samplerate * BPM / 60 * PPQ))); struct.pack_into("<H", r, 12, 498)
    struct.pack_into("<I", r, 32, 0x0c + len(sections))
    clips += bytes(r); channel = channel + rec_block
    first226 = next(i for i, (e, _) in enumerate(events) if e == 226)
    after = next(i for i in range(ends[-1], len(events)) if events[i][0] == 233); assert len(events[after][1]) == 0
    events = events[:first226] + pats + events[first226:starts[0]] + channel + names + events[ends[-1]:after] + [(233, clips)] + events[after + 1:]
    for i, (e, p) in enumerate(events):   # the tempo, pattern 1 showing, SONG mode
        if e == 156: events[i] = (e, struct.pack("<I", int(round(BPM * 1000))))
        elif e == 67: events[i] = (e, struct.pack("<H", 1))
        elif e == 9: events[i] = (e, b"\x01")
    plan = {"families": {"Strings": "Strings", RECORD_NAME: "FX"}, "markers": [[first + 1, marker] for _, marker, first, _, _ in sections]}
    final, report = flo.organize(flo.assemble(head, events), plan, force=True)
    head2, events2 = flo.parse(final); events2 = list(events2)   # the playlist track gets the channel's name, not its family's
    for i, (e, p) in enumerate(events2):
        if e == 239 and flo.text(p) in ("Strings", "Strings 1"): events2[i] = (239, flo.utf16("Strings"))
        elif e == 239 and flo.text(p).startswith("FX"): events2[i] = (239, flo.utf16(RECORD_NAME))
    final = flo.assemble(head2, events2)
    problems = flo.check(final, plan); assert not problems and not report["unknown"], (problems, report)
    folder = os.path.dirname(os.path.abspath(out_path)); os.makedirs(os.path.join(folder, "Build"), exist_ok=True)
    open(out_path, "wb").write(final); open(os.path.join(folder, "Build", "state - Strings.plist"), "wb").write(state)
    print("%s: %d bytes, 2 channels (Frost Strings and the record), %d patterns, %d notes, %.3f BPM; organizer: %s" % (out_path, len(final), len(sections), sum(len(s[4]) for s in sections), BPM, report))


def check(path):
    say = lambda ok, what: (print("%s  %s" % ("ok  " if ok else "FAIL", what)), ok)[1]
    data = open(path, "rb").read()
    # Frost Synth Bass's reader knows pattern clips only (an item whose word at 6 is 0x5000 + a pattern): the record's audio
    # item (its word at 6 is the channel, 1) is left out of the copy it reads, and is checked on its own below
    hd, evs = flo.parse(data); evs = [(e, b"".join(p[k:k + 88] for k in range(0, len(p), 88) if struct.unpack_from("<H", p, k + 6)[0] >= 0x5000)
                                       if e == 233 else p) for e, p in evs]
    got, nclips, npats, plugins = fsb.played(flo.assemble(hd, evs))
    # fsb.played reads sixteenths of ITS pattern grid (PPQ 96 / 4): back to seconds on this tempo
    secs = sorted((round(BEAT0 + s * (PPQ // 4) / PPQ * 60 / BPM, 3), k) for s, n, k, c in got)
    head0, ev0 = flo.parse(data); starts = []
    for e, p in ev0:   # every note's own tick in its pattern (the patterns start on whole bars)
        if e == 224: starts += [struct.unpack_from("<I", p, k)[0] for k in range(0, len(p), 24)]
    off = [s for s in starts if s % (PPQ // 4)]
    ok0 = say(starts and not off, "every one of the %d notes starts on a sixteenth of FL's grid (off it: %d)" % (len(starts), len(off)))
    bad = bytearray(next(p for e, p in ev0 if e == 224)); struct.pack_into("<I", bad, 0, struct.unpack_from("<I", bad, 0)[0] + 3)
    say(struct.unpack_from("<I", bad, 0)[0] % (PPQ // 4) != 0, "control: a note 3 ticks late is off the grid by the same test")
    # the record's own time for each note: the list's, and in the outro 18 ms later (where the record's beat has drifted to)
    want = sorted((round(a + LATE_S.get(m, 0), 3), k) for _, m, f in SECTIONS for a, b, k, v in notes_of(f))
    worst = max(abs(x[0] - y[0]) for x, y in zip(secs, want)) if len(secs) == len(want) and [k for _, k in secs] == [k for _, k in want] else None
    ok = say(worst is not None and worst < 0.003, "%d clips of %d patterns play %d notes, the record's %d, every start within 3 ms of the record's own time (the outro's 18 ms later; furthest %s ms)"
             % (nclips, npats, len(secs), len(want), "%.1f" % (1000 * worst) if worst is not None else "-"))
    grid = sorted((round(a, 3), k) for _, _, f in SECTIONS for a, b, k, v in notes_of(f))   # control: the outro back on the grid
    off = max(abs(x[0] - y[0]) for x, y in zip(secs, grid)) if len(secs) == len(grid) else 0
    ok &= say(off > 0.015, "control: against the lists' grid times (the outro not moved) the furthest start is %.1f ms off, so the check sees the outro's place" % (1000 * off))
    head, events = hd, list(evs)   # control: one note moved a sixteenth (on the copy without the audio item)
    for i, (e, p) in enumerate(events):
        if e == 224: q = bytearray(p); struct.pack_into("<I", q, 0, struct.unpack_from("<I", q, 0)[0] + PPQ // 4); events[i] = (e, bytes(q)); break
    ok &= ok0
    moved = sorted((round(BEAT0 + s * (PPQ // 4) / PPQ * 60 / BPM, 3), k) for s, n, k, c in fsb.played(flo.assemble(head, events))[0])
    ok &= say(moved != secs and max(abs(x[0] - y[0]) for x, y in zip(moved, want)) > 0.1, "control: with one note moved a sixteenth the file no longer matches the record")
    ok &= say(plugins == {"Strings": (b"LMrFumuartSF\0\0\0\0", b"Frost Strings")}, "the channel names its plugin (Frost Strings: FrML aumu FStr)")
    bad = flo.check(data, {"families": {"Strings": "Strings", RECORD_NAME: "FX"}}); ok &= say(not bad, "named and colour coded everywhere" + ("" if not bad else ": %s" % bad))
    tempo = [struct.unpack("<I", p)[0] / 1000 for e, p in flo.parse(data)[1] if e == 156]; ok &= say(tempo == [BPM], "tempo %s" % tempo)
    paths = [flo.text(p) for e, p in ev0 if e == 196]
    items = next(p for e, p in ev0 if e == 233); recs = [items[k:k + 88] for k in range(0, len(items), 88)]
    rec = [r for r in recs if struct.unpack_from("<H", r, 6)[0] == 1]
    ok &= say(paths == [RECORD] and os.path.exists(RECORD) and len(rec) == 1 and struct.unpack_from("<I", rec[0], 0)[0] == 0,
              "the record is one audio clip from bar 1, its channel pointing at the file trimmed to beat 1 (%s)" % os.path.basename(paths[0] if paths else "none"))
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or sys.argv[1].startswith("-") or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)
    build(sys.argv[1])
