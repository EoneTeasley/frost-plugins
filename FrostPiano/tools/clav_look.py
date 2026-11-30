# The record's split-out keys over the plugin's render of the same notes, as two pictures one above the other (a row
# every third of a semitone, the same seconds, each scaled to its own loudest cell): look before believing a score.
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile --with librosa --with matplotlib python \
#       tools/clav_look.py <keys-stem> <notes.csv> <from_s> <to_s> <out.png> [--piano id] [--clav "k=v,.."]
import sys, os, numpy as np, soundfile as sf, librosa, matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import clav_match as cm
stem, notes, a, b, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4]), sys.argv[5]
opt = lambda k, d: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d
x, sr = cm.read(stem, a, b); y, sr2 = cm.render(notes, 0.0, opt('--piano', 'maybe-your-baby-clav'), opt('--clav', '')); y = y[int(a * sr2):int(b * sr2)]
LO = 28; names = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B']
fig, ax = plt.subplots(2, 1, figsize=(22, 14))
for axis, sig, rate, title in ((ax[0], x, sr, 'the record\'s keys, split out by machine'), (ax[1], y, sr2, 'the plugin playing the list')):
    C = np.abs(librosa.cqt(sig.mean(axis=1), sr=rate, hop_length=256, fmin=librosa.midi_to_hz(LO), n_bins=3 * 72, bins_per_octave=36)); D = 20 * np.log10(C + 1e-9); D -= D.max()
    axis.imshow(D, origin='lower', aspect='auto', extent=[a, b, LO - 0.5, LO + 71.5], vmin=-50, vmax=0, cmap='magma'); axis.set_title(title)
    axis.set_yticks(range(LO, LO + 72, 2)); axis.set_yticklabels([f'{names[k % 12]}{k // 12 - 1}' for k in range(LO, LO + 72, 2)], fontsize=7); axis.grid(alpha=0.2)
plt.tight_layout(); plt.savefig(out, dpi=60)
