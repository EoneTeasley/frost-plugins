#!/usr/bin/env python3
"""FROST SYNTH BASS: PANIC!!!'s intro synth as an organized FL Studio project, written without the screen.
    PY=~/.local/share/flstudio-mcp/.venv/bin/python
    $PY tools/fl_project_panic.py <out.flp>            build it (and Build/state - Synth Bass.plist beside it)
    $PY tools/fl_project_panic.py --check <out.flp>    its notes and clips against reference/panic/intro-3-bars-notes.csv, with controls

Two sections, so he can play the record, then the synth on the same notes, without muting anything:
    Record             bars 1-3   the record's own first three bars (his sample library's file 2, "intro synth alone"),
                                  on the playlist track "PANIC!!! (record)", its own mixer track
    Frost Synth Bass   bars 4-6   one channel "Synth Bass": Frost Synth Bass on the sound PANIC!!!, Tune 0 (the record is
                                  in tune), its own mixer track. One pattern "Synth Bass - Intro riff" holds the record's
                                  24 notes at the record's own times (not on a grid: README "PANIC!!!"; the grid version
                                  is the library's MIDI file 02), bar 1 of the pattern = the record's first sound (0.152 s)
120 BPM (a bar is 2.000 s), markers "Record" at bar 1 and "Frost Synth Bass" at bar 4, SONG mode.
Built on tools/fl_project.py (his blank FL 26 project, the plugin's saved-state wrapper, the pattern clip) and
reference/fl-audio-clip-channel.json (an audio clip's channel and playlist item, copied from one of his FL 26.1.2
projects; see that file). The sample is named by FL's own %FLStudioFactoryData% path to his Packs > Samples link, the
way his projects name it. NOT PROVEN BY THIS FILE: that FL opens it (only FL can say, and opening replaces his project).
"""
import csv, json, math, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import fl_project as fp
flo = fp.flo

NOTES = os.path.join(fp.ROOT, "reference", "panic", "intro-3-bars-notes.csv")
AUDIO = os.path.join(fp.ROOT, "reference", "fl-audio-clip-channel.json")
SAMPLE_DIR = "7 Songs/Paris Texas - PANIC!!!"
SAMPLE = "2 PANIC!!! - intro synth alone, 3 bars as the song opens (6 s, 120 BPM).wav"
SAMPLE_FL = "%FLStudioFactoryData%/Data/Patches/Packs/Samples/" + SAMPLE_DIR + "/" + SAMPLE
SAMPLE_DISK = os.path.expanduser("~/Music/FL Samples/" + SAMPLE_DIR + "/" + SAMPLE)
BPM = 120.0
PPQ = fp.PPQ; BAR = fp.BAR
TICK = 60.0 / BPM / PPQ                 # seconds a tick (about 5.2 ms)
T0 = 0.152                              # the record's first sound (tools/panic_lib.py T0), which is bar 1 of the pattern
NAME, SOUND, TUNE_PARAM, TUNE = "Synth Bass", "panic", 11, 0.0   # au/sb_params.h: kSbTune = 11
RECORD = "PANIC!!! (record)"
PATTERN = "Synth Bass - Intro riff"
SYNTH_BAR = 4                           # the synth's section starts at bar 4 (bars 1-3 are the record)


def sample_seconds():
    import soundfile as sf
    i = sf.info(SAMPLE_DISK); return i.frames / i.samplerate


def rows():
    return [(float(r["start_s"]) - T0, float(r["end_s"]) - T0, int(r["key"]), int(r["velocity"])) for r in csv.DictReader(open(NOTES))]


def ticks(rs):
    """the notes in ticks: (start, length, key, velocity); a note joined to the next stays joined (an overlap of a tick at
    least), a note before a gap keeps a gap of a tick at least, whatever the rounding does"""
    out = []
    for s, e, k, v in rs:
        a, b = int(round(s / TICK)), int(round(e / TICK))
        out.append([a, max(1, b - a), k, v])
    for i in range(len(out) - 1):
        a, n = out[i][0], out[i][1]; nxt = out[i + 1][0]; joined = rs[i + 1][0] < rs[i][1] - 1e-9
        if joined and a + n <= nxt: out[i][1] = nxt - a + 1
        if not joined and a + n > nxt: out[i][1] = max(1, nxt - a)
    return out


def note(start, length, key, vel, channel):
    return struct.pack("<IHHIHHBBBBBBBB", start, 0x4000, channel, length, key, 0, 0x78, 0, 0x40, 0, 0x40, min(128, round(vel * 128 / 127)), 0x80, 0x80)


def audio_block(channel):
    t = json.load(open(AUDIO)); out = []
    for e, h in t["events"]:
        p = bytes.fromhex(h)
        if e == 64: p = struct.pack("<H", channel)
        elif e == 203: p = flo.utf16(RECORD)
        elif e == 196: p = flo.utf16(SAMPLE_FL)
        elif e == 104: p = struct.pack("<H", 2)
        out.append((e, p))
    return out, bytearray(bytes.fromhex(t["item"]))


def build(out_path):
    assert os.path.exists(SAMPLE_DISK), SAMPLE_DISK
    head, events = flo.parse(open(fp.TEMPLATE, "rb").read()); events = list(events)
    assert events[0][0] == 199 and events[0][1].startswith(b"26."), events[0]
    starts = [i for i, (e, _) in enumerate(events) if e == 64]; ends = []
    for a in starts:
        b = a + 1
        while b < len(events) and events[b][0] not in (51, 64): b += 1
        ends.append(b + 1 if b < len(events) and events[b][0] == 51 else b)
    last_end = ends[-1]
    after = next(i for i in range(last_end, len(events)) if events[i][0] == 233)
    block = next((a, b) for a, b in zip(starts, ends) if any(e == 203 and flo.text(p) == "Frost Funk Bass" for e, p in events[a:b]))
    mine, state = [], None
    for e, p in events[block[0]:block[1]]:
        if e == 64: p = struct.pack("<H", 0)
        elif e == 203: p = flo.utf16(NAME)
        elif e == 213: p, state = fp.wrapper(p, "synth", SOUND, {TUNE_PARAM: TUNE})
        elif e == 104: p = struct.pack("<H", 1)
        mine.append((e, p))
    audio, item = audio_block(1)
    t = ticks(rows()); length = 3 * BAR
    assert max(a for a, _, _, _ in t) < length
    first226 = next(i for i, (e, _) in enumerate(events) if e == 226)
    notes = [(65, struct.pack("<H", 1)), (224, b"".join(note(a, n, k, v, 0) for a, n, k, v in t))]
    names = [(65, struct.pack("<H", 1)), (193, flo.utf16(PATTERN)), (157, b"\xff" * 4), (158, b"\xff" * 4), (164, bytes(4))]
    c = bytearray(fp.CLIP)                                      # the synth's pattern: bar 4, track 1
    struct.pack_into("<I", c, 0, (SYNTH_BAR - 1) * BAR); struct.pack_into("<H", c, 4, 0x5000); struct.pack_into("<H", c, 6, 0x5001)
    struct.pack_into("<I", c, 8, length); struct.pack_into("<H", c, 12, 499); struct.pack_into("<I", c, 32, 0x0c)
    struct.pack_into("<I", item, 0, 0); struct.pack_into("<H", item, 6, 1)   # the record: bar 1, track 2, channel 1
    struct.pack_into("<I", item, 8, length); struct.pack_into("<H", item, 12, 498); struct.pack_into("<I", item, 32, 0x0d)
    struct.pack_into("<ff", item, 24, 0.0, 1000 * sample_seconds())   # the whole file: offsets are ms into it (the donor's were its own trim)
    assert events[after][0] == 233 and len(events[after][1]) == 0
    events = events[:first226] + notes + events[first226:starts[0]] + mine + names + audio + events[last_end:after] + [(233, bytes(c) + bytes(item))] + events[after + 1:]
    for i, (e, p) in enumerate(events):
        if e == 156: events[i] = (e, struct.pack("<I", int(round(BPM * 1000))))
        elif e == 67: events[i] = (e, struct.pack("<H", 1))
        elif e == 9: events[i] = (e, b"\x01")
    plan = {"families": {RECORD: "FX"}, "markers": [[1, "Record"], [SYNTH_BAR, "Frost Synth Bass"]]}
    final, report = flo.organize(flo.assemble(bytes(head), events), plan, force=True)
    head2, events2 = flo.parse(final); events2 = list(events2)
    for i, (e, p) in enumerate(events2):     # each playlist track takes its channel's name, not its pattern's or family's
        nm = flo.text(p) if e == 239 else ""
        if nm == PATTERN or nm.startswith("Bass"): events2[i] = (239, flo.utf16(NAME))
        elif nm.startswith("FX"): events2[i] = (239, flo.utf16(RECORD))
    final = flo.assemble(head2, events2)
    problems = flo.check(final, plan); assert not problems and not report["unknown"], (problems, report)
    folder = os.path.join(os.path.dirname(os.path.abspath(out_path)), "Build"); os.makedirs(folder, exist_ok=True)
    open(out_path, "wb").write(final)
    open(os.path.join(folder, "state - %s.plist" % NAME), "wb").write(state)
    print("%s: %d bytes, 2 channels (synth + record clip), 1 pattern, %d notes, %.0f BPM; organize: %s" % (out_path, len(final), len(t), BPM, {k: v for k, v in report.items() if v}))


def played(data):
    _, events = flo.parse(data); notes, items, samples, names, cur = [], [], {}, {}, None
    for e, p in events:
        if e == 224: notes = [struct.unpack_from("<IHHIHHBBBBBBBB", p, j) for j in range(0, len(p), 24)]
        elif e == 64: cur = struct.unpack("<H", p)[0]
        elif e == 203 and cur is not None and cur not in names: names[cur] = flo.text(p)
        elif e == 196 and cur is not None: samples[cur] = flo.text(p)
        elif e == 233: items = [(struct.unpack_from("<I", p, j)[0], struct.unpack_from("<H", p, j + 6)[0], struct.unpack_from("<I", p, j + 8)[0], 499 - struct.unpack_from("<H", p, j + 12)[0], struct.unpack_from("<ff", p, j + 24)) for j in range(0, len(p), 88)]
    return [(n[0], n[3], n[4], n[11]) for n in notes], items, samples, names


def check(path):
    say = lambda ok, what: (print("%s  %s" % ("ok  " if ok else "FAIL", what)), ok)[1]
    data = open(path, "rb").read(); got, items, samples, names = played(data); rs = rows()
    worst = max(abs(a * TICK - s) for (a, _, _, _), (s, _, _, _) in zip(got, rs)) if len(got) == len(rs) else 9
    keys = [k for _, _, k, _ in got] == [k for _, _, k, _ in rs]
    ok = say(len(got) == len(rs) and keys and worst <= TICK / 2 + 1e-9, "%d notes, the list's keys in order, every start within half a tick of the record's (worst %.1f ms)" % (len(got), 1000 * worst))
    joined = [rs[i + 1][0] < rs[i][1] - 1e-9 for i in range(len(rs) - 1)]; over = [got[i][0] + got[i][1] > got[i + 1][0] for i in range(len(got) - 1)]
    ok &= say(joined == over, "every joined-up note is still joined and every gap still a gap (%d joined)" % sum(joined))
    late = [(a + int(0.25 / TICK), n, k, v) for a, n, k, v in got]
    w2 = max(abs(a * TICK - s) for (a, _, _, _), (s, _, _, _) in zip(late, rs)); ok &= say(w2 > TICK, "control: the notes half a beat late are %.0f ms off, which fails" % (1000 * w2))
    rec = [i for i in items if samples.get(i[1]) == SAMPLE_FL]; syn = [i for i in items if i[1] not in samples]
    ok &= say(len(rec) == 1 and rec[0][0] == 0 and rec[0][2] == 3 * BAR, "the record clip is at bar 1 for 3 bars (%s)" % rec)
    ok &= say(len(syn) == 1 and syn[0][0] == (SYNTH_BAR - 1) * BAR and syn[0][3] != (rec[0][3] if rec else -1), "the synth's pattern is at bar %d, on a track of its own (%s)" % (SYNTH_BAR, syn))
    dur = sample_seconds(); offs = rec[0][4] if rec else None
    ok &= say(offs is not None and offs[0] == 0 and abs(offs[1] - 1000 * dur) < 1, "the record clip plays its file from the start: offsets %s ms (FL writes ms into the file), the file is %.0f ms" % (offs, 1000 * dur))
    ok &= say(abs(3 * BAR * TICK - dur) < 0.05, "the clip's 3 bars (%.2f s) are the file's length (%.2f s)" % (3 * BAR * TICK, dur))
    tracks = [flo.text(p) for e, p in flo.parse(data)[1] if e == 239][:2]
    ok &= say(tracks == [NAME, RECORD], "playlist tracks named %s" % tracks)
    ok &= say(os.path.exists(SAMPLE_DISK), "the record's file is in his library where the clip points: %s" % SAMPLE_DISK)
    ok &= say(os.path.exists(SAMPLE_DISK.replace("2 PANIC", "9 PANIC")) is False, "control: a file that is not there reads as not there")
    # fp.played reads pattern clips only: hand it the file without the audio clip's item
    _, ev = flo.parse(data); ev = [(e, b"".join(q[j:j + 88] for j in range(0, len(q), 88) if struct.unpack_from("<H", q, j + 6)[0] >= 0x5000) if e == 233 else q) for e, q in ev for q in [q]]
    plugins = fp.played(flo.assemble(flo.parse(data)[0], ev))[3]; ok &= say(plugins.get(NAME) == (b"LMrFumuaBySF\0\0\0\0", b"Frost Synth Bass"), "the channel names its plugin (Frost Synth Bass: FrML aumu FSyB)")
    bad = flo.check(data, {"families": {RECORD: "FX"}}); ok &= say(not bad, "named and colour coded everywhere" + ("" if not bad else ": %s" % bad))
    tempo = [struct.unpack("<I", p)[0] / 1000 for e, p in flo.parse(data)[1] if e == 156]; ok &= say(tempo == [BPM], "tempo %s" % tempo)
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or sys.argv[1].startswith("-") or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)
    build(sys.argv[1])
