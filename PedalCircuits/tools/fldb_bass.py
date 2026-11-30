# OBSOLETE since 2026-11-19, do not run: this wrote the entry under the name "Frost: <name>" (vendor "Frost Milano"), but FL
# registers an AU called "Frost: <name>" as "<name>" from vendor "Frost", and a project carrying the hand-written name
# got "Problems loading the project: Missing". Use FL: Options > Manage plugins > Find installed plugins.
raise SystemExit("obsolete: run FL's plugin scan instead (see the note at the top of this file)")
# Write FL Studio's plugin-database entry for the BASS MAKER AU ("Frost: Bass Maker.fst/.nfo") from the Tube Screamer's,
# changing only the AU's subtype (TS80 -> BsMk) and its name, and re-deriving every length that holds them.
# Control: rebuilding the Tube Screamer's own entry from itself with no change must give it back byte for byte.
# Run with an arm64 python: ~/.local/share/flstudio-mcp/.venv/bin/python tools/fldb_bass.py [--write]
import os, sys

DB = os.path.expanduser("~/Documents/Image-Line/FL Studio/Presets/Plugin database/Installed/Effects/AudioUnit")
SRC, SRC_SUB = "Frost: Tube Screamer circuit", b"TS80"
NAME, SUB = "Frost: Bass Maker", b"BsMk"


def varint(n):
    out = bytearray()
    while True:
        c = n & 0x7F; n >>= 7
        out.append(c | (0x80 if n else 0))
        if not n:
            return bytes(out)


def events(b, i):
    ev = []
    while i < len(b):
        e = b[i]; i += 1
        if e < 64: n = 1
        elif e < 128: n = 2
        elif e < 192: n = 4
        else:
            n = s = 0
            while True:
                c = b[i]; i += 1; n |= (c & 0x7F) << s; s += 7
                if c < 128: break
        ev.append((e, b[i:i + n])); i += n
    assert i == len(b)
    return ev


def enc(e, d):
    return bytes([e]) + (d if e < 192 else varint(len(d)) + d)


def rebuild(fst, old_name, new_name, old_sub, new_sub):
    assert fst[:4] == b"FLhd" and fst[14:18] == b"FLdt"
    out = bytearray()
    for e, d in events(fst, 22):
        if e == 203:
            assert d.decode("utf-16-le").rstrip("\0") == old_name
            d = (new_name + "\0").encode("utf-16-le")
        elif e == 213:
            d = bytearray(d)
            rs = old_sub[::-1]; k = d.find(rs); assert k > 0 and d.count(rs) == 1
            d[k:k + 4] = new_sub[::-1]
            on = old_name.encode(); k = d.find(on); assert k >= 8 and d.count(on) == 1
            assert int.from_bytes(d[k - 8:k], "little") == len(on)
            d[k - 8:k + len(on)] = len(new_name.encode()).to_bytes(8, "little") + new_name.encode()
            d = bytes(d)
        out += enc(e, d)
    return fst[:14] + b"FLdt" + len(out).to_bytes(4, "little") + bytes(out)


def guid(sub):
    r = sub[::-1]
    return "%08X-%04X-%04X-%04X-%04X" % (int.from_bytes(b"FrML", "big"), int.from_bytes(b"fx", "big"),
                                         int.from_bytes(b"au", "big"), int.from_bytes(r[:2], "big"), int.from_bytes(r[2:], "big"))


src = open(os.path.join(DB, SRC + ".fst"), "rb").read()
same = rebuild(src, SRC, SRC, SRC_SUB, SRC_SUB)
print("control: Tube Screamer rebuilt from itself is byte for byte the same:", same == src)
if same != src:
    sys.exit(1)
new = rebuild(src, SRC, NAME, SRC_SUB, SUB)
nfo = open(os.path.join(DB, SRC + ".nfo"), "rb").read().decode("utf-8-sig")
assert guid(SRC_SUB) in nfo, (guid(SRC_SUB), nfo)
nfo = nfo.replace(SRC, NAME).replace(guid(SRC_SUB), guid(SUB))
if "--write" in sys.argv:
    open(os.path.join(DB, NAME + ".fst"), "wb").write(new)
    open(os.path.join(DB, NAME + ".nfo"), "wb").write(("﻿" + nfo).encode("utf-8"))
    print("wrote", NAME + ".fst/.nfo")
else:
    print(nfo)
    print(new.hex())
