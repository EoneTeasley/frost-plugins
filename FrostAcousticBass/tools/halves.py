# Cut the record's solo and its note list in two at a gap between notes near the middle: fit on one half, hold the other.
#   halves.py <ref.wav> <notes.csv> <out-prefix>     writes <prefix>-a.wav/-a.csv and -b.wav/-b.csv (times from 0 in each)
import sys, csv, soundfile as sf, numpy as np
x, sr = sf.read(sys.argv[1], always_2d=True); rows = [r for r in csv.reader(open(sys.argv[2]))][1:]
n = [(float(r[0]), float(r[1]), r[2], r[3]) for r in rows]; mid = len(x) / sr / 2
cut = min((abs(n[i][0] - mid), n[i][0] - 0.02) for i in range(1, len(n)))[1]
for tag, lo, hi in (('a', 0, cut), ('b', cut, len(x) / sr)):
    sf.write(f'{sys.argv[3]}-{tag}.wav', x[int(lo * sr):int(hi * sr)], sr, subtype='FLOAT')
    with open(f'{sys.argv[3]}-{tag}.csv', 'w', newline='') as f:
        w = csv.writer(f); w.writerow(['start_time_s', 'end_time_s', 'pitch_midi', 'velocity'])
        for a, b, k, v in n:
            if lo <= a < hi: w.writerow([f'{a - lo:.4f}', f'{min(b, hi) - lo:.4f}', k, v])
print(f'cut at {cut:.3f} s')
