# the intro riff as a MIDI file, as the record plays it (120 BPM; three steps off the grid; the F before the early G
# still held 60 ms into it, so that G slides): panic_midi.py <out.mid> [bars] [--grid]   Then it reads the file back and checks it.
# --grid puts every note on its eighth (the record plays steps 2, 5 and 7 off it); the F is still held into the G.
# The keys are for FROST SYNTH BASS, whose lower oscillator sounds the note an octave under the key: on another synth
# play it an octave down.
import sys, struct, panic_lib as P
if '--grid' in sys.argv: sys.argv.remove('--grid'); P.OFF = [0.0] * 8
out = sys.argv[1]; bars = int(sys.argv[2]) if len(sys.argv) > 2 else 4; PPQ = 480; BPM = 120; OVER = 0.060
tick = lambda s: int(round(s * BPM / 60 * PPQ))
ev = []
for n, (s, e, k) in enumerate(P.riff(0.0, bars)):
    ev.append((tick(s), 1, k, 100)); ev.append((tick(e + (OVER if n % 8 == 5 else 0)), 0, k, 0))
ev.sort(key=lambda a: (a[0], a[1]))   # at one tick, a note's end before the next note's start
def vlq(v):
    b = [v & 0x7F]; v >>= 7
    while v: b.append((v & 0x7F) | 0x80); v >>= 7
    return bytes(reversed(b))
trk = b'\x00\xff\x03' + vlq(len(b'PANIC!!! intro riff')) + b'PANIC!!! intro riff' + b'\x00\xff\x51\x03' + struct.pack('>I', int(60e6 / BPM))[1:] + b'\x00\xff\x58\x04\x04\x02\x18\x08'
last = 0
for t, on, k, v in ev:
    trk += vlq(t - last) + bytes([0x90 if on else 0x80, k, v]); last = t
trk += vlq(tick(bars * P.BAR) - last) + b'\xff\x2f\x00'
open(out, 'wb').write(b'MThd' + struct.pack('>IHHH', 6, 0, 1, PPQ) + b'MTrk' + struct.pack('>I', len(trk)) + trk)
# ---- read it back
d = open(out, 'rb').read(); assert d[:4] == b'MThd' and struct.unpack('>H', d[12:14])[0] == PPQ
i = 22; t = 0; notes = []; open_ = {}; tempo = None
while i < len(d):
    v = 0
    while True:
        c = d[i]; i += 1; v = (v << 7) | (c & 0x7F)
        if not c & 0x80: break
    t += v; st = d[i]
    if st == 0xFF:
        kind, ln = d[i + 1], d[i + 2]
        if kind == 0x51: tempo = 60e6 / int.from_bytes(d[i + 3:i + 6], 'big')
        i += 3 + ln
    else:
        k, vel = d[i + 1], d[i + 2]; i += 3
        if st == 0x90 and vel: open_[k] = t
        else: notes.append((open_.pop(k) / PPQ * 60 / BPM, t / PPQ * 60 / BPM, k))
notes.sort(); want = P.riff(0.0, bars)
worst = max(abs(a[0] - b[0]) for a, b in zip(notes, want)); keys = all(a[2] == b[2] for a, b in zip(notes, want))
print(f'{out}: {len(notes)} notes (want {len(want)}), tempo {tempo:.2f}, keys right: {keys}, worst start error {worst * 1000:.2f} ms, length {t / PPQ / 4:.2f} bars')
assert len(notes) == len(want) and keys and worst < 0.0012 and abs(tempo - 120) < 1e-6
