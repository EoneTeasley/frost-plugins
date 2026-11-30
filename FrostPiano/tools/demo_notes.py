#!/usr/bin/env python3
"""FROST PIANO: write the notes of the "alone" demo (single keys up the piano, soft to hard, chords, a tremolo, a slow
tune) as a CSV for tools/render.  python3 tools/demo_notes.py > renders/alone.notes.csv"""
t = 0.0; out = []
def note(key, length, vel, hold=None):
    out.append((t, t + (hold or length * 0.95), key, vel))
for k in (36, 48, 60, 72, 84, 96):            # one key in each octave
    note(k, 1.1, 96); t += 1.1
t += 0.4
for v in (30, 55, 80, 105, 127):              # middle C, soft to hard
    note(60, 0.7, v); t += 0.7
t += 0.4
for chord, v in (((48, 55, 60, 63, 67), 60), ((41, 53, 56, 60, 65), 100), ((43, 55, 59, 62, 67), 115), ((36, 48, 55, 60, 63, 72), 120)):
    for k in chord: note(k, 1.6, v)
    t += 1.6
t += 0.3
for i in range(24):                           # an octave tremolo, the way the saloon tune is played
    note(60 if i % 2 else 72, 0.085, 84 + (i % 4) * 6, hold=0.08); t += 0.085
t += 0.6
for k, l in ((67, 0.5), (63, 0.5), (60, 0.5), (62, 0.5), (63, 1.0), (58, 0.5), (55, 0.5), (60, 2.0)):   # a slow tune over a bass
    note(k, l, 88)
    if l >= 1.0: note(k - 24, l, 70)
    t += l
print("start_time_s,end_time_s,pitch_midi,velocity")
for o in out: print("%.4f,%.4f,%d,%d" % o)
