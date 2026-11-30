# the slide into the early G (step 7): the row's Glide tried at several lengths, scored ONLY on that step's first 90 ms
# (where on the record the harmonics are smeared), and on the other seven steps as a control (they should not care).
#   glide_scan.py <record.wav> <render> "row"
import sys, numpy as np, panic_lib as P, panic_fit as F
row = F.parse(sys.argv[3]); T = F.T
def part(H, steps, looks):
    t = T[steps][:, looks]; h = H[steps][:, looks]; w = np.clip((t - T.max() + 45) / 30, 0, 1); off = np.sum((t - h) * w) / np.sum(w); d = h + off - t
    return float(np.sqrt(np.sum(w * d * d) / np.sum(w)))
print('glideMs   step 7, first 90 ms   the other steps, first 90 ms')
for g in (0, 20, 40, 60, 85, 110, 140, 180):
    r = dict(row); r['glideMs'] = g; y, sr = F.render(r, 'g'); H = P.table(y, sr, P.riff(F.LEAD, F.BARS))
    print(f'{g:6.0f}   {part(H, [6], slice(0, 9)):8.2f} dB           {part(H, [0, 1, 2, 3, 4, 5, 7], slice(0, 9)):8.2f} dB')
