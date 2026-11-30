# Is a note list early or late against the record? The list is played on the plugin and the two loudness curves
# (5 ms steps, 150 Hz - 5 kHz) are slid past each other: the lag where they agree best, in ms (+ = the record is LATER
# than the list, so the list's notes should move later by that much).
#   uv run --python 3.11 --with "numpy<2" --with scipy --with soundfile python tools/clav_lag.py <keys-stem> <notes.csv>
import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import clav_match as cm
rows = cm.notes_of(sys.argv[2]); a, b = cm.span(rows); x, sr = cm.read(sys.argv[1], a, b); y, sr2 = cm.render(sys.argv[2], a)
ex = np.diff(10 * np.log10(cm.loudness(x, sr))); ey = np.diff(10 * np.log10(cm.loudness(y, sr2))); n = min(len(ex), len(ey)); ex, ey = np.maximum(ex[:n], 0), np.maximum(ey[:n], 0)
best = max(range(-30, 31), key=lambda k: np.sum(ex[max(0, k):n + min(0, k)] * ey[max(0, -k):n - max(0, k)]))
for k in range(-20, 21, 2): print(f'{5 * k:+4d} ms  {np.sum(ex[max(0, k):n + min(0, k)] * ey[max(0, -k):n - max(0, k)]):9.0f}' + ('  <- best' if k == best else ''))
print(f'best lag {5 * best:+d} ms')
