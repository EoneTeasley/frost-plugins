#!/usr/bin/env python3
"""MAYBE YOUR BABY: the record, the Moog bass and the Clavinet together in one organized FL Studio project, written without
the screen (his ask through the parent session, 2026-11-25: "Yes, build it"; then, asked whether to cut the first 51 ms of
the record's first hit so the song starts on FL's bar 1 or to give it a count-in bar: "Count-in bar (Recommended)").
    PY=~/.local/share/flstudio-mcp/.venv/bin/python
    $PY tools/fl_project_maybe.py <out.flp>            build it (Build/ beside it: both plugins' saved states, the two FL
                                                       files it is built from, this script)
    $PY tools/fl_project_maybe.py --check <out.flp>    read the saved file back: channels, plugins, notes, the record, the
                                                       grid against the record's drums, the faders, the mix's peak; controls

Three channels, in the house order (Bass, Keys, FX), each on its own mixer track and playlist track, named and coloured.
The record wears the FX family's light grey: the family table has no row for a reference record.
    Synth Bass   Frost Synth Bass, sound Maybe Your Baby, Tune +30 cents (where the record's Moog sits; 0 = in tune with
                 Frost Piano and his own instruments). FrostSynthBass/reference/maybe-your-baby/opening-and-verse-notes.csv:
                 the opening's 56 notes (intro-notes.csv) and the first verse's 80 (verse-notes.csv, read 2026-11-25 by the
                 same tools/slide_notes.py, checked by tools/pitch_vs_record.py: on pitch 90%, the opening 93%; half a beat
                 late 54%, a key up 4%). Slides kept joined.
    Clavinet     Frost Piano, the "Maybe Your Baby" card, its Volume +6 dB (so its fader has room both ways).
                 reference/maybe-your-baby/keys-intro-0-21s.notes.csv and keys-verse-21-43s.notes.csv.
    The record   Stevie Wonder - Maybe Your Baby (his sample library's copy) as an audio clip that starts in the count-in bar,
                 3.4 ms into the file (in the silence before the first hit, at 0.098 s), so the song's first beat is bar 2's
                 line and nothing of the song is cut.
Patterns: "Synth Bass - Opening", "Synth Bass - First verse", "Clavinet - Opening", "Clavinet - First verse".
THE GRID IS THE RECORD'S: 90.18 BPM, the song's first beat at 0.149 s into the record, a straight line through the record's
drum ATTACKS over 0-45 s (librosa's onsets; where each hit's envelope first reaches 30% of its peak; read 0.1504 at 30% and 0.1533 at 10%,
and the stem's own hit pasted at known times reads 1-2 ms late; a click reads within 0.5 ms). The drummer moves about
+-15 ms around any straight line from one 10 s stretch to the next. Bar 1 is a count-in: the song's bar N is FL's bar
N + 1. Opening FL bars 2-9, First verse 10-17; bar 18 on is the record alone (the parts were read up to there). The record
speeds up gradually after about 45 s (about 91.7 BPM by 45-65 s), so past bar 18 its beats drift ahead of FL's grid.
Notes keep the record's own timing (within half a tick), NOT FL's grid: the bass's first note is a push 62 ms before bar
2's line, as on the record.
The Opening clips start on bar 1 (the count-in holds the push), the First verse clips on bar 10; a clip runs to the sixteenth after its last note's end when a note rings past the bar,
so a clip can overlap the next section's by a sixteenth.
FADERS, from the parts' measured levels (each Frost part matched to the record's own split-out part, then all three
trimmed so the sum of the file's own notes peaks at -2.6 dBFS, FL bars 1-17): Synth Bass -14.72 dB, Clavinet -2.63 dB (with
Frost Piano's Volume at +6), the record -3.91 dB, Master 0. Channel volumes are FL's default, the same on all three.
Built on his blank FL 26 project (FrostBass/reference/fl-blank-with-frost-funk-bass.flp, by FrostSynthBass/tools/
fl_project.py's plugin wrapper and clip record) and the audio-clip channel of his own FL 26.1.2 project Baseball Mix/Build/
cal.flp (as FrostStrings/tools/fl_project.py does); both are copied into the project's Build/ and read from there after.
The organizer is FrostMilano's scripts/fl-organize/flp_organize.py as committed in 9a6279d9ca (read from git, never from the
shared checkout's working copy, which other sessions edit).
NOT PROVEN BY THIS FILE: that FL opens it, and how it sounds. Only FL can say; nobody has opened or listened to it.
"""
import bisect, csv, importlib.util, math, os, plistlib, shutil, struct, subprocess, sys, tempfile, types

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
RP = os.path.expanduser("~/RiderProjects")
ORGANIZER = "9a6279d9ca"        # FrostMilano: "FL organizer: define edits before the channel loop, so FL 20 projects organize"
_src = subprocess.run(["git", "-C", os.path.join(RP, "FrostMilano"), "show", ORGANIZER + ":scripts/fl-organize/flp_organize.py"],
                      capture_output=True, check=True).stdout
flo = types.ModuleType("flp_organize"); flo.__file__ = "flp_organize@" + ORGANIZER
exec(compile(_src, flo.__file__, "exec"), flo.__dict__); sys.modules["flp_organize"] = flo    # fl_project.py imports this one
_spec = importlib.util.spec_from_file_location("fsb_project", os.path.join(RP, "FrostSynthBass", "tools", "fl_project.py"))
fsb = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(fsb)
assert fsb.flo is flo

BPM = 90.18; FIRST_BEAT = 0.149                     # the record's tempo and its first beat (song bar 1), s; see the docstring
PPQ = fsb.PPQ; BAR = fsb.BAR; SIXTEENTH = PPQ // 4; TICK = 60.0 / BPM / PPQ    # a tick is about 6.9 ms
VERSE, END = 9 * BAR, 17 * BAR                      # bar 10, where the first verse starts; bar 18, where the read parts stop
REC_POS = BAR - int(FIRST_BEAT // TICK)             # the record's clip starts here, in the count-in bar ...
REC_FROM = FIRST_BEAT - (BAR - REC_POS) * TICK      # ... this far into the file, s, so the song's first beat is on bar 2's line
FIRST_HIT = 0.098                                   # the record's first sound: drums, bass and Clavinet together (10 ms envelope)
assert 0 <= REC_FROM < FIRST_HIT
REF = os.path.join(RP, "FrostSynthBass", "reference", "maybe-your-baby")
BASS_NOTES = os.path.join(REF, "opening-and-verse-notes.csv")
CLAV_NOTES = [os.path.join(ROOT, "reference", "maybe-your-baby", f) for f in ("keys-intro-0-21s.notes.csv", "keys-verse-21-43s.notes.csv")]
CLAV_VOLUME = 6.0                                   # Frost Piano's Volume knob, dB (a clean gain: the last multiply in piano.hpp)
CLAV_STATE = os.path.join(ROOT, "reference", "fl", "fresh-state-maybe-your-baby-clav-volume6.plist")   # tools/statecheck --fresh ... maybe-your-baby-clav Volume=6
STATECHECK, PIANO_AU = os.path.join(HERE, "statecheck"), os.path.join(ROOT, "au", "build", "FrostPiano.component")
DRUMS = os.path.join(REF, "record-drums-stem.flac")   # the record's drums, split out
BASES = {"template": os.path.join(RP, "FrostBass", "reference", "fl-blank-with-frost-funk-bass.flp"),
         "donor": os.path.expanduser("~/Documents/Image-Line/FL Studio/Projects/Baseball Mix/Build/cal.flp")}
BASE_NAMES = {"template": "base - blank FL 26 project with Frost Funk Bass.flp", "donor": "base - audio clip channel (Baseball Mix cal.flp).flp"}
RECORD = os.path.expanduser("~/Music/FL Samples/7 Songs/Stevie Wonder - Maybe Your Baby/Stevie Wonder - Maybe Your Baby.wav")
BASS, CLAV, REC = "Synth Bass", "Clavinet", "Maybe Your Baby - the record"
PATTERNS = {1: "Synth Bass - Opening", 2: "Synth Bass - First verse", 3: "Clavinet - Opening", 4: "Clavinet - First verse"}
TUNE_PARAM, TUNE = 11, 30.0            # FrostSynthBass au/sb_params.h: kSbTune = 11
MARKERS = [[1, "Count-in"], [2, "Opening"], [10, "First verse"], [18, "Record only from here"]]
PLAN = {"families": {BASS: "Bass", CLAV: "Keys", REC: "FX"}, "markers": MARKERS}
FADERS = {1: -14.72, 2: -2.63, 3: -3.91}    # mixer insert: dB (insert 0, the Master, stays at 0 dB)
# FL's mixer fader: stored value -> dB, read off FL's own fader hints; between two points it goes straight in dB
FADER_TABLE = [(1600, -29.13), (2400, -24.92), (3200, -21.71), (4800, -16.73), (6400, -12.70), (8000, -9.18), (9600, -5.95),
               (11200, -2.91), (12800, 0.0), (14400, 2.83), (16000, 5.59)]


def fader_db(value):
    vs = [v for v, _ in FADER_TABLE]; i = min(max(1, bisect.bisect_left(vs, value)), len(vs) - 1)
    (v0, d0), (v1, d1) = FADER_TABLE[i - 1], FADER_TABLE[i]
    return d0 + (d1 - d0) * (value - v0) / (v1 - v0)


def fader_value(db):
    ds = [d for _, d in FADER_TABLE]; assert ds[0] <= db <= ds[-1], db
    i = min(max(1, bisect.bisect_left(ds, db)), len(ds) - 1)
    (v0, d0), (v1, d1) = FADER_TABLE[i - 1], FADER_TABLE[i]
    return int(round(v0 + (v1 - v0) * (db - d0) / (d1 - d0)))


def at(s):
    return int(round((s - FIRST_BEAT) / TICK)) + BAR   # a record time, s -> the project's tick (the record's first beat = bar 2)


def bass_rows():
    return [(float(r["start_s"]), float(r["end_s"]), int(r["pitch_midi"]), int(r["velocity"])) for r in csv.DictReader(open(BASS_NOTES)) if at(float(r["start_s"])) < END]


def clav_rows():
    return sorted(r for r in ((float(r["start_s"]), float(r["end_s"]), int(r["key"]), int(r["velocity"])) for f in CLAV_NOTES for r in csv.DictReader(open(f))) if at(r[0]) < END)


def bass_ticks(rs):
    """the bass in project ticks: (start, length, key, velocity). A slide (a note starting before the one before it ends)
    keeps an overlap of at least one tick, and a note after a gap keeps a gap of at least one tick, whatever the rounding.
    (A note before tick 0 would start on it; with the count-in bar none is.)"""
    out = [[max(0, at(s)), max(1, at(e) - max(0, at(s))), k, v] for s, e, k, v in rs]
    for i in range(len(out) - 1):
        a, n = out[i][0], out[i][1]; nxt = out[i + 1][0]; joined = rs[i + 1][0] < rs[i][1]
        if joined and a + n <= nxt: out[i][1] = nxt - a + 1
        if not joined and a + n >= nxt: out[i][1] = max(1, nxt - a - 1)
    return out


def clav_ticks(rs):
    """the Clavinet in project ticks; a key never overlaps its own next strike (it ends a tick before it at the latest)"""
    out = [[max(0, at(s)), max(1, at(e) - max(0, at(s))), k, v] for s, e, k, v in rs]
    for i, n in enumerate(out):
        nxt = min((m[0] for m in out[i + 1:] if m[2] == n[2] and m[0] > n[0]), default=None)
        if nxt is not None and n[0] + n[1] >= nxt: n[1] = max(1, nxt - n[0] - 1)
    return out


def sections(notes):
    """notes in project ticks -> (opening, first verse), each relative to its clip's start (bar 1, bar 10)"""
    opening = [n for n in notes if n[0] < VERSE]; verse = [[n[0] - VERSE] + n[1:] for n in notes if VERSE <= n[0] < END]
    return opening, verse


def clip_length(notes, floor):
    """a clip long enough for every note in it: at least `floor`, else up to the sixteenth after the last note's end"""
    end = max(a + n for a, n, _, _ in notes)
    return floor if end <= floor else int(math.ceil(end / SIXTEENTH)) * SIXTEENTH


def note(start, length, key, vel, channel):
    return struct.pack("<IHHIHHBBBBBBBB", start, 0x4000, channel, length, key, 0, 0x78, 0, 0x40, 0, 0x40, min(128, round(vel * 128 / 127)), 0x80, 0x80)


def piano_wrapper(funk_bass_213):
    """the template's Frost Funk Bass wrapper record re-addressed to Frost Piano (FrML aumu FPno, as FL's own Frost Piano.fst
    names it), its state the built plugin's own fresh state with the Maybe Your Baby card chosen and Volume set"""
    out = bytearray(funk_bass_213[:4]); k = 4; seen = set(); made = None
    while k < len(funk_bass_213):
        chunk, size = struct.unpack_from("<IQ", funk_bass_213, k); body = funk_bass_213[k + 12:k + 12 + size]; k += 12 + size
        if chunk == 52: assert body == b"LMrFumuaknFF\0\0\0\0", body; body = b"LMrFumuaonPF" + bytes(4)
        elif chunk == 54: assert body == b"Frost Funk Bass", body; body = b"Frost Piano"
        elif chunk == 53:
            state = plistlib.load(open(CLAV_STATE, "rb"))
            assert state["subtype"] == struct.unpack(">I", b"FPno")[0] and state["frost-piano"] == "maybe-your-baby-clav", state
            made = plistlib.dumps(state, fmt=plistlib.FMT_BINARY); body = struct.pack("<IQ", 0, len(made)) + made
        seen.add(chunk); out += struct.pack("<IQ", chunk, len(body)) + body
    assert {52, 53, 54} <= seen and k == len(funk_bass_213)
    return bytes(out), made


def record_channel(donor, number, insert):
    """the audio-clip channel of his own FL 26.1.2 project (read only) as channel `number`, named REC, playing RECORD, on
    mixer insert `insert`; and the donor's 88-byte playlist item of it"""
    _, ev = flo.parse(open(donor, "rb").read()); ev = list(ev)
    assert next(p for e, p in ev if e == 199).startswith(b"26.1.2"), "the donor must be an FL 26.1.2 project"
    s = next(i for i, (e, p) in enumerate(ev) if e == 64 and any(e2 == 21 and p2 == b"\x04" for e2, p2 in ev[i + 1:next(
        (j for j in range(i + 1, len(ev)) if ev[j][0] == 64), len(ev))]))
    j = s + 1
    while ev[j][0] not in (51, 64): j += 1
    donor_ch = struct.unpack("<H", ev[s][1])[0]; block = []
    for e, p in ev[s:j + 1 if ev[j][0] == 51 else j]:
        if e == 64: p = struct.pack("<H", number)
        elif e == 203: p = flo.utf16(REC)
        elif e == 196: p = flo.utf16(RECORD)
        elif e == 104: p = struct.pack("<H", insert)
        block.append((e, p))
    assert sum(1 for e, _ in block if e == 196) == 1 and sum(1 for e, _ in block if e == 203) == 1, "donor channel not understood"
    items = next(p for e, p in ev if e == 233)
    item = next(items[k:k + 88] for k in range(0, len(items), 88) if struct.unpack_from("<H", items, k + 6)[0] == donor_ch)
    assert struct.unpack_from("<ff", item, 24) == (-1.0, -1.0), "the donor's clip is trimmed; this needs an untrimmed one"
    return block, item


def set_faders(events):
    """the faders into event 225 (FL's mixer parameters: a fader is id 192, kind 31, insert = (data >> 6) - 448)"""
    done = set()
    for i, (e, p) in enumerate(events):
        if e != 225: continue
        q = bytearray(p)
        for j in range(0, len(q), 12):
            r = struct.unpack_from("<IBBHi", q, j)
            if r[1] == 192 and r[2] == 31 and (r[3] >> 6) - 448 in FADERS:
                ins = (r[3] >> 6) - 448; struct.pack_into("<i", q, j + 8, fader_value(FADERS[ins])); done.add(ins)
        events[i] = (e, bytes(q))
    assert done == set(FADERS), done
    return events


def bases(folder):
    """the two FL files this is built from, copied into the project's Build/ the first time, and read from there after"""
    out = {}
    for k, src in BASES.items():
        mine = os.path.join(folder, "Build", BASE_NAMES[k])
        if not os.path.exists(mine): shutil.copyfile(src, mine)
        out[k] = mine
    return out


def build(out_path):
    import soundfile as sf
    assert os.path.exists(RECORD), RECORD
    folder = os.path.dirname(os.path.abspath(out_path)); os.makedirs(os.path.join(folder, "Build"), exist_ok=True); base = bases(folder)
    head, events = flo.parse(open(base["template"], "rb").read()); events = list(events)
    assert events[0][0] == 199 and events[0][1].startswith(b"26."), events[0]
    starts = [i for i, (e, _) in enumerate(events) if e == 64]; ends = []
    for a in starts:
        b = a + 1
        while b < len(events) and events[b][0] not in (51, 64): b += 1
        ends.append(b + 1 if b < len(events) and events[b][0] == 51 else b)
    block = next((a, b) for a, b in zip(starts, ends) if any(e == 203 and flo.text(p) == "Frost Funk Bass" for e, p in events[a:b]))
    bass, clav, states = [], [], {}
    for e, p in events[block[0]:block[1]]:          # channel 0: Frost Synth Bass on insert 1; channel 1: Frost Piano on insert 2
        q = p; r = p
        if e == 64: q, r = struct.pack("<H", 0), struct.pack("<H", 1)
        elif e == 203: q, r = flo.utf16(BASS), flo.utf16(CLAV)
        elif e == 213: (q, states[BASS]), (r, states[CLAV]) = fsb.wrapper(p, "synth", "maybeyourbaby", {TUNE_PARAM: TUNE}), piano_wrapper(p)
        elif e == 104: q, r = struct.pack("<H", 1), struct.pack("<H", 2)
        bass.append((e, q)); clav.append((e, r))
    rec, item = record_channel(base["donor"], 2, 3)
    (b_open, b_verse), (c_open, c_verse) = sections(bass_ticks(bass_rows())), sections(clav_ticks(clav_rows()))
    assert b_open and b_verse and c_open and c_verse and min(n[0] for n in b_verse + c_verse) >= 0
    pats = {1: (b_open, 0), 2: (b_verse, 0), 3: (c_open, 1), 4: (c_verse, 1)}          # pattern: (notes, channel)
    info = sf.info(RECORD); dur = info.frames / info.samplerate; rlen = int(round((dur - REC_FROM) / TICK))
    first226 = next(i for i, (e, _) in enumerate(events) if e == 226)
    notes = [ev for n, (ns, chan) in pats.items() for ev in ((65, struct.pack("<H", n)), (224, b"".join(note(a, m, k, v, chan) for a, m, k, v in ns)))]
    names = [ev for n, name in PATTERNS.items() for ev in ((65, struct.pack("<H", n)), (193, flo.utf16(name)), (157, b"\xff" * 4), (158, b"\xff" * 4), (164, bytes(4)))]
    layout = [(1, 0, clip_length(b_open, VERSE), 0), (2, VERSE, clip_length(b_verse, END - VERSE), 0),    # (pattern, tick, length, track)
              (3, 0, clip_length(c_open, VERSE), 1), (4, VERSE, clip_length(c_verse, END - VERSE), 1)]
    clips = b""
    for i, (pat, pos, length, track) in enumerate(layout):
        c = bytearray(fsb.CLIP)
        struct.pack_into("<I", c, 0, pos); struct.pack_into("<H", c, 4, 0x5000); struct.pack_into("<H", c, 6, 0x5000 + pat)
        struct.pack_into("<I", c, 8, length); struct.pack_into("<H", c, 12, 499 - track); struct.pack_into("<I", c, 32, 0x0c + i)
        clips += bytes(c)
    r = bytearray(item)     # the record: in the count-in bar, track 3, from just before its first hit (offsets are ms into the file, as FL writes)
    struct.pack_into("<I", r, 0, REC_POS); struct.pack_into("<H", r, 6, 2); struct.pack_into("<I", r, 8, rlen)
    struct.pack_into("<H", r, 12, 499 - 2); struct.pack_into("<I", r, 32, 0x0c + len(layout))
    struct.pack_into("<ff", r, 24, REC_FROM * 1000, dur * 1000)
    clips += bytes(r)
    last_end = ends[-1]; after = next(i for i in range(last_end, len(events)) if events[i][0] == 233)
    assert events[after][0] == 233 and len(events[after][1]) == 0
    events = events[:first226] + notes + events[first226:starts[0]] + bass + names + clav + rec + events[last_end:after] + [(233, clips)] + events[after + 1:]
    for i, (e, p) in enumerate(events):      # the tempo, pattern 1 showing, SONG mode
        if e == 156: events[i] = (e, struct.pack("<I", int(round(BPM * 1000))))
        elif e == 67: events[i] = (e, struct.pack("<H", 1))
        elif e == 9: events[i] = (e, b"\x01")
    events = set_faders(events)
    final, report = flo.organize(flo.assemble(head, events), PLAN, force=True)
    head2, events2 = flo.parse(final); events2 = list(events2)   # each playlist track takes its channel's name, not its family's
    for i, (e, p) in enumerate(events2):
        t = flo.text(p) if e == 239 else ""
        if t.startswith("Bass") or t.startswith(BASS): events2[i] = (239, flo.utf16(BASS))
        elif t.startswith("Keys") or t.startswith(CLAV): events2[i] = (239, flo.utf16(CLAV))
        elif t.startswith("FX"): events2[i] = (239, flo.utf16(REC))
    final = flo.assemble(head2, events2)
    problems = flo.check(final, PLAN); assert not problems and not report["unknown"], (problems, report)
    open(out_path, "wb").write(final)
    for name, state in states.items(): open(os.path.join(folder, "Build", "state - %s.plist" % name), "wb").write(state)
    if os.path.abspath(__file__) != os.path.join(folder, "Build", os.path.basename(__file__)): shutil.copyfile(__file__, os.path.join(folder, "Build", os.path.basename(__file__)))
    print("%s: %d bytes, 3 channels (Frost Synth Bass, Frost Piano, the record), 4 patterns (%s notes), %.2f BPM, the record "
          "from %.0f ms; faders %s; organizer %s: %s" % (out_path, len(final), "+".join(str(len(n)) for n, _ in pats.values()), BPM,
          REC_FROM * 1000, {k: round(v, 2) for k, v in FADERS.items()}, ORGANIZER, {k: v for k, v in report.items() if v}))


def read_back(data):
    """the saved file as FL would load it: channels (name, plugin codes, plugin name, state, sample, mixer insert), the
    patterns' notes, the playlist items, the playlist track names, markers, tempo, the faders"""
    _, events = flo.parse(data); ch, cur, pat, pats, pnames, items, tracks, marks, faders = {}, None, None, {}, {}, [], [], [], {}
    for e, p in events:
        if e == 64: cur = struct.unpack("<H", p)[0]; ch.setdefault(cur, {})
        elif e == 65: pat = struct.unpack("<H", p)[0]
        elif e == 224: pats[pat] = [struct.unpack_from("<IHHIHHBBBBBBBB", p, j) for j in range(0, len(p), 24)]
        elif e == 193: pnames[pat] = flo.text(p)
        elif e == 203 and cur is not None and "name" not in ch[cur]: ch[cur]["name"] = flo.text(p)
        elif e == 196 and cur is not None: ch[cur]["sample"] = flo.text(p)
        elif e == 104 and cur is not None: ch[cur]["insert"] = struct.unpack("<H", p)[0]
        elif e == 213 and cur is not None and len(p) > 16:
            k = 4
            while k + 12 <= len(p):
                chunk, size = struct.unpack_from("<IQ", p, k); body = p[k + 12:k + 12 + size]; k += 12 + size
                if chunk == 52: ch[cur]["codes"] = body
                elif chunk == 54: ch[cur]["plugin"] = body
                elif chunk == 53 and body[12:18] == b"bplist": ch[cur]["state"] = plistlib.loads(body[12:]); ch[cur]["state_bytes"] = body[12:]
        elif e == 233: items = [(struct.unpack_from("<I", p, j)[0], struct.unpack_from("<H", p, j + 6)[0], struct.unpack_from("<I", p, j + 8)[0],
                                 499 - struct.unpack_from("<H", p, j + 12)[0], struct.unpack_from("<ff", p, j + 24)) for j in range(0, len(p), 88)]
        elif e == 239: tracks.append(flo.text(p))
        elif e == 205: marks.append(flo.text(p))
        elif e == 225:
            for j in range(0, len(p), 12):
                r = struct.unpack_from("<IBBHi", p, j)
                if r[1] == 192 and r[2] == 31: faders[(r[3] >> 6) - 448] = r[4]
    mpos = [struct.unpack("<I", p)[0] for e, p in events if e == 148]
    tempo = [struct.unpack("<I", p)[0] / 1000 for e, p in events if e == 156]
    song = [p for e, p in events if e == 9]
    return dict(ch=ch, pats=pats, pnames=pnames, items=items, tracks=tracks, marks=list(zip(mpos, marks)), tempo=tempo, song=song, faders=faders)


def played(f):
    """every note as it plays: (absolute tick, length, key, velocity, pattern, fits its clip), by the clips that place each pattern"""
    out = []
    for pos, it, length, track, _ in f["items"]:
        if it >= 0x5000:
            for n in f["pats"].get(it - 0x5000, []): out.append((pos + n[0], min(n[3], length - n[0]), n[4], n[11], it - 0x5000, n[0] + n[3] <= length))
    return sorted(out)


def record_start(f):
    """where the record is at FL's tick 0, s: its clip's start offset (ms into the file) less its position"""
    rec = next(i for i in f["items"] if i[1] == 2); tick = 60.0 / f["tempo"][0] / PPQ
    return rec[4][0] / 1000 - rec[0] * tick


def drum_attacks():
    """the record's stronger drum hits, each where its envelope (1 ms average) first reaches 30% of the hit's peak, s (0-60 s)"""
    import numpy as np, soundfile as sf
    x, sr = sf.read(DRUMS, stop=int(60 * 44100)); x = x.mean(1) if x.ndim > 1 else x
    return attacks(x, sr)


def attacks(x, sr):
    import numpy as np
    hop = 128; fr = np.lib.stride_tricks.sliding_window_view(x, 1024)[::hop]
    L = np.log1p(100 * np.abs(np.fft.rfft(fr * np.hanning(1024), axis=1)))
    f = np.concatenate([[0], np.maximum(0, np.diff(L, axis=0)).sum(1)]); f = np.maximum(f - np.convolve(f, np.ones(64) / 64, "same"), 0)
    thr = np.median(f) + 4 * np.median(np.abs(f - np.median(f))) + 1e-9
    peaks = [i for i in range(1, len(f) - 1) if f[i] > thr and f[i] >= f[i - 1] and f[i] > f[i + 1]]
    keep = []
    for i in peaks:                                     # one candidate a hit: the strongest within 60 ms
        if keep and (i - keep[-1]) * hop / sr < 0.06:
            if f[i] > f[keep[-1]]: keep[-1] = i
        else: keep.append(i)
    cut = np.median([f[i] for i in keep]); keep = [i for i in keep if f[i] >= cut]   # the stronger half: kick and snare, not ghost notes
    k = int(0.001 * sr); env = np.convolve(np.abs(x), np.ones(k) / k, "same"); out = []
    for i in keep:
        t = (i * hop + 512) / sr; a = int((t - 0.04) * sr); b = int((t + 0.03) * sr)
        if a < 0 or b > len(env): continue
        seg = env[a:b]; out.append((a + np.argmax(seg >= 0.3 * seg.max())) / sr)
    return np.array(out)


def grid_offsets(hits, t0, beat, lo=0.0, hi=42.73):
    """each hit near an eighth line of the grid (first beat t0, record seconds): how far it lands after that line, s"""
    import numpy as np
    h = hits[(hits >= lo) & (hits < hi)]; P = beat / 2; d = h - (t0 + np.round((h - t0) / P) * P); m = np.abs(d) < 0.06
    return h[m], d[m]


def mix_peak(f, faders_db, tick, volume):
    """render the file's own notes through both plugins' offline renderers and sum them with the record, as the file places
    it, at the given faders: the peak, dBFS, over the parts' span; and each part's level against the record's own part"""
    import numpy as np, soundfile as sf
    from scipy.signal import resample_poly
    t0 = record_start(f); T = tempfile.mkdtemp(); SR = 44100; N = int((END * tick + 1.5) * SR)
    def notes_csv(path, pats, head):
        with open(path, "w") as o:
            o.write(head + "\n")
            for a, n, k, v, p, _ in played(f):
                if p in pats: o.write("%.4f,%.4f,%d,%d\n" % (a * tick, (a + n) * tick, k, round(v * 127 / 128)))
    notes_csv(T + "/b.csv", (1, 2), "start_s,end_s,pitch_midi,velocity"); notes_csv(T + "/c.csv", (3, 4), "start_s,end_s,key,velocity")
    subprocess.run([os.path.join(RP, "FrostSynthBass", "tools", "render"), T + "/b.csv", T + "/b.wav", "--sound", "maybeyourbaby", "--set", "tune=30", "--tail", "1.0"], check=True, capture_output=True)
    subprocess.run([os.path.join(HERE, "render"), T + "/c.csv", T + "/c.wav", "--piano", "maybe-your-baby-clav", "--sr", str(SR), "--tail", "1.5", "--knob", "volume=%g" % volume], check=True, capture_output=True)
    def rd(p, skip=0.0):
        x, sr = sf.read(p, always_2d=True)
        if sr != SR: x = resample_poly(x, SR, sr, axis=0)
        x = x[int(round(skip * SR)):] if skip >= 0 else np.pad(x, ((int(round(-skip * SR)), 0), (0, 0)))
        x = x[:N]; return np.pad(x, ((0, N - len(x)), (0, 0)))
    g = lambda d: 10 ** (d / 20); db = lambda x: 10 * np.log10(np.mean(x ** 2) + 1e-20)
    rec, b, c = rd(RECORD, t0) * g(faders_db[3]), rd(T + "/b.wav") * g(faders_db[1]), rd(T + "/c.wav") * g(faders_db[2])
    lib = os.path.dirname(RECORD) + "/1 Stems split by machine/"
    bs, ks = rd(lib + "01 Bass (the Moog).wav", t0) * g(faders_db[3]), rd(lib + "03 Clavinet and guitar.wav", t0) * g(faders_db[3])
    return 20 * np.log10(np.abs(rec + b + c).max()), db(b) - db(bs), db(c) - db(ks)


def check(path):
    import numpy as np, soundfile as sf
    say = lambda ok, what: (print("%s  %s" % ("ok  " if ok else "FAIL", what)), ok)[1]
    data = open(path, "rb").read(); f = read_back(data); ch = f["ch"]
    names = [ch[c].get("name") for c in sorted(ch)]
    ok = say(names == [BASS, CLAV, REC], "three channels in the house order: %s" % names)
    ok &= say(ch.get(0, {}).get("codes") == b"LMrFumuaBySF\0\0\0\0" and ch.get(0, {}).get("plugin") == b"Frost Synth Bass", "Synth Bass plays Frost Synth Bass (FrML aumu FSyB)")
    ok &= say(ch.get(1, {}).get("codes") == b"LMrFumuaonPF\0\0\0\0" and ch.get(1, {}).get("plugin") == b"Frost Piano", "Clavinet plays Frost Piano (FrML aumu FPno, as FL's Frost Piano.fst names it)")
    s0 = ch.get(0, {}).get("state", {})
    knobs = dict((struct.unpack_from(">I", s0["data"], 12 + 8 * i)[0], struct.unpack_from(">f", s0["data"], 16 + 8 * i)[0]) for i in range(struct.unpack_from(">I", s0["data"], 8)[0])) if s0 else {}
    ok &= say(s0.get("frost-synth-bass-sound") == "maybeyourbaby" and abs(knobs.get(TUNE_PARAM, 0) - TUNE) < 1e-6, "its saved state: sound maybeyourbaby, Tune %+g" % knobs.get(TUNE_PARAM, float("nan")))
    said = ""; vol = float("nan")
    if ch.get(1, {}).get("state_bytes"):       # Frost Piano's saved state loaded into the BUILT plugin, which says what it is set to
        fd, tmp = tempfile.mkstemp(suffix=".plist"); os.write(fd, ch[1]["state_bytes"]); os.close(fd)
        said = subprocess.run([STATECHECK, PIANO_AU, tmp], capture_output=True, text=True).stdout.strip()
        vol = float(said.split("Volume ")[1].split(",")[0]) if "Volume " in said else vol
    ok &= say("loaded, piano maybe-your-baby-clav," in said and vol == CLAV_VOLUME, "Frost Piano, given the file's saved state, says: the Maybe Your Baby card, Volume %+g dB" % vol)
    ok &= say(ch.get(2, {}).get("sample") == RECORD and os.path.exists(RECORD), "the record channel plays his library's song, which is on disk")
    ok &= say([ch[c].get("insert") for c in sorted(ch)] == [1, 2, 3], "each channel on its own mixer track (1, 2, 3)")
    ok &= say(f["pnames"] == PATTERNS, "patterns, one a part a section: %s" % f["pnames"])
    tempo = f["tempo"][0] if f["tempo"] else 0; tick = 60.0 / tempo / PPQ if tempo else TICK
    rec = [i for i in f["items"] if i[1] == 2]; t0 = record_start(f) if rec and tempo else 0
    notes = played(f)
    def against(got, rows):     # each note's start (where FL plays it, against the record as the file places it) vs the list
        if len(got) != len(rows) or [n[2] for n in got] != [k for _, _, k, _ in rows]: return None, None
        d = [n[0] * tick + t0 - s for n, (s, _, _, _) in zip(got, rows)]
        return max(abs(x) for x in d), d[0]
    bass = [n for n in notes if n[4] in (1, 2)]; clav = sorted((n for n in notes if n[4] in (3, 4)), key=lambda n: (n[0], n[2]))
    (bw, b0), (cw, _) = against(bass, bass_rows()), against(clav, sorted(clav_rows(), key=lambda r: (max(0, at(r[0])), r[2])))
    ok &= say(bw is not None and bw <= tick / 2 + 1e-9, "the bass as its two clips play it: %d notes, the list's keys in order, every start within half a tick of the record's, the opening push included (worst %s ms)" % (len(bass), "%.1f" % (1000 * bw) if bw is not None else "-"))
    rs0 = rec[0][4][0] / 1000 if rec else 9
    ok &= say(rs0 < FIRST_HIT - 0.02, "the record's clip starts %.1f ms into the file, before its first hit (%.0f ms): nothing of the song is cut" % (1000 * rs0, 1000 * FIRST_HIT))
    ok &= say(bass and bass[0][0] < BAR, "the bass's opening push sits in the count-in bar, %.0f ms before bar 2's line" % ((BAR - bass[0][0]) * tick * 1000 if bass else 0))
    ok &= say(cw is not None and cw <= tick / 2 + 1e-9, "the Clavinet as its two clips play it: %d notes, the two lists' keys, every start within half a tick (worst %s ms)" % (len(clav), "%.1f" % (1000 * cw) if cw is not None else "-"))
    ok &= say(all(n[5] for n in notes), "no note runs past the end of its clip (%d do)" % sum(not n[5] for n in notes))
    ok &= say(all((n[0] >= VERSE) == (n[4] in (2, 4)) and n[0] < END for n in notes), "every note in its section's pattern: FL bars 1-9 Opening (with the count-in), 10-17 First verse, none from bar 18")
    joined = [r[1] > n[0] for r, n in zip(bass_rows(), bass_rows()[1:])]
    ok &= say(joined == [a[0] + a[1] > b[0] for a, b in zip(bass, bass[1:])], "every bass slide still joined, every gap still a gap (%d slides)" % sum(joined))
    same = [(a, b) for i, a in enumerate(clav) for b in clav[i + 1:] if a[2] == b[2] and a[0] <= b[0] < a[0] + a[1]]
    ok &= say(not same, "no Clavinet key overlaps its own next strike (%d do)" % len(same))
    late = [(n[0] + int(0.33 / tick),) + n[1:] for n in bass]; lw, _ = against(late, bass_rows())
    ok &= say(lw is not None and lw > tick, "control: the bass notes half a beat late are %.0f ms off, which fails" % (1000 * (lw or 0)))
    lay = sorted((i[3], i[0], i[1]) for i in f["items"])
    want = [(0, 0, 0x5001), (0, VERSE, 0x5002), (1, 0, 0x5003), (1, VERSE, 0x5004), (2, REC_POS, 2)]
    ok &= say(lay == want, "the playlist: bass and Clavinet on their own tracks, Opening from bar 1 and First verse at bar 10; the record on the third from tick %d in the count-in (%s)" % (REC_POS, [(t, p, hex(i)) for t, p, i in lay]))
    info = sf.info(RECORD); dur = info.frames / info.samplerate
    ok &= say(bool(rec) and abs(rec[0][2] * tick - (dur - REC_FROM)) < 0.05 and abs(rec[0][4][0] - 1000 * REC_FROM) < 0.5 and abs(rec[0][4][1] - 1000 * dur) < 1,
              "the record's clip runs to the song's end (offsets %s ms, as FL writes them; a %.1f s clip of the %.1f s song); the song's first beat %.1f ms from bar 2's line" % (rec[0][4] if rec else "-", rec[0][2] * tick if rec else 0, dur, 1000 * (t0 + BAR * tick - FIRST_BEAT)))
    hits = drum_attacks(); beat = PPQ * tick
    h, d = grid_offsets(hits, t0, beat); wins = [(a, np.median(d[(h >= a) & (h < a + 10)])) for a in (0, 10, 20, 30) if ((h >= a) & (h < a + 10)).sum() >= 5]
    ok &= say(abs(np.median(d)) <= 0.005 and len(wins) == 4 and all(abs(w) <= 0.02 for _, w in wins),
              "FL's beat lines on the record's drum attacks, FL bars 2-17: %d hits on eighth lines, median %+.1f ms; each 10 s: %s (the drummer moves about 15 ms)" % (len(d), 1000 * np.median(d), ", ".join("%d-%d s %+.0f" % (a, a + 10, 1000 * w) for a, w in wins)))
    for shift in (0.025, -0.025):
        hc, dc = grid_offsets(hits, t0 + shift, beat)
        ok &= say(abs(np.median(dc)) > 0.005, "control: the grid %+.0f ms off reads median %+.1f ms, which fails" % (1000 * shift, 1000 * np.median(dc)))
    rng = np.random.RandomState(1); click = rng.randn(200) * np.exp(-np.arange(200) / 40); cx = np.zeros(int(44 * 44100))
    for t in np.arange(t0 + math.ceil(-t0 / (beat / 2)) * beat / 2, 43, beat / 2): cx[int(round(t * 44100)):int(round(t * 44100)) + 200] += click
    _, dk = grid_offsets(attacks(cx, 44100), t0, beat)
    ok &= say(abs(np.median(dk)) <= 0.001, "control: clicks placed on the grid read median %+.2f ms with the same attack reader" % (1000 * np.median(dk)))
    hl, dl = grid_offsets(hits, t0, beat, 45, 60)
    print("info  past bar 18 the record speeds up: at 45-60 s its hits land %+.0f ms from FL's lines" % (1000 * np.median(dl)))
    fdb = {k: fader_db(v) for k, v in f["faders"].items()}
    ok &= say(all(abs(fdb.get(k, 99) - d_) < 0.05 for k, d_ in FADERS.items()) and abs(fdb.get(0, 99)) < 0.01,
              "faders: Synth Bass %+.2f dB, Clavinet %+.2f, the record %+.2f, Master %+.2f" % tuple(fdb.get(k, float("nan")) for k in (1, 2, 3, 0)))
    pk, lb, lc = mix_peak(f, fdb, tick, vol if vol == vol else 0)
    ok &= say(pk <= -2.0, "the three together at those faders (the file's own notes, rendered offline) peak at %.2f dBFS" % pk)
    ok &= say(abs(lb) <= 1.5 and abs(lc) <= 1.5, "each Frost part against the record's own part (its split-out stem), FL bars 1-17: Synth Bass %+.1f dB, Clavinet %+.1f dB (the Clavinet stem has the guitar in it too)" % (lb, lc))
    pk0, _, _ = mix_peak(f, {1: 0, 2: 0, 3: 0}, tick, vol if vol == vol else 0)
    ok &= say(pk0 > -2.0, "control: every fader at 0 dB peaks at %+.2f dBFS, which fails" % pk0)
    whole = 20 * np.log10(np.abs(sf.read(RECORD)[0]).max()) + fdb.get(3, 0)
    ok &= say(whole <= -0.1, "the record alone over its whole 6:50 at its fader peaks at %.2f dBFS" % whole)
    ok &= say(f["tracks"][:3] == [BASS, CLAV, REC], "playlist tracks named %s" % f["tracks"][:3])
    ok &= say(f["marks"] == [((b - 1) * BAR, m) for b, m in MARKERS], "markers %s" % ["bar %d %s" % (p // BAR + 1, m) for p, m in f["marks"]])
    ok &= say(f["tempo"] == [BPM] and f["song"] == [b"\x01"], "tempo %s, SONG mode %s" % (f["tempo"], f["song"]))
    bad = flo.check(data, PLAN); ok &= say(not bad, "named and colour coded everywhere" + ("" if not bad else ": %s" % bad))
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--check": sys.exit(check(sys.argv[2]))
    if len(sys.argv) != 2 or sys.argv[1].startswith("-") or not sys.argv[1].endswith(".flp"): sys.exit(__doc__)
    build(sys.argv[1])
