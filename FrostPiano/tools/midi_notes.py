#!/usr/bin/env python3
"""FROST PIANO: a MIDI file as the notes CSV tools/render plays (start_s,end_s,key,velocity).
    uv run --with mido python tools/midi_notes.py in.mid > notes.csv
The right pedal (CC 64) is folded into the notes: a key let go while the pedal is down ends when the pedal comes up (or
when the same key is struck again), which is what a piano does. So render the result WITHOUT --pedal."""
import sys, mido
mid = mido.MidiFile(sys.argv[1])
t = 0.0; on = {}; notes = []; pedal = False; waiting = []; ups = 0
for msg in mid:                       # iterating a MidiFile gives every track merged, times in seconds
    t += msg.time
    if msg.type == "control_change" and msg.control == 64:
        down = msg.value >= 64
        if pedal and not down:
            for n in waiting: n[1] = t
            waiting = []; ups += 1
        pedal = down
    elif msg.type == "note_on" and msg.velocity > 0:
        for n in waiting[:]:
            if n[2] == msg.note: n[1] = t; waiting.remove(n)
        if msg.note in on: on[msg.note][1] = t; notes.append(on.pop(msg.note))
        on[msg.note] = [t, None, msg.note, msg.velocity]
    elif msg.type in ("note_off", "note_on"):
        n = on.pop(msg.note, None)
        if n:
            n[1] = t; notes.append(n)
            if pedal: waiting.append(n)
for n in list(on.values()) + waiting:
    if n[1] is None or n in waiting: n[1] = t
notes += [n for n in on.values()]
notes.sort()
print("start_time_s,end_time_s,pitch_midi,velocity")
for a, b, k, v in notes: print("%.4f,%.4f,%d,%d" % (a, max(b, a + 0.02), k, v))
sys.stderr.write("%d notes, %.1f s, pedal let up %d times\n" % (len(notes), t, ups))
