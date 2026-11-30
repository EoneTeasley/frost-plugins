# HOW FAST DOES A RENDERED NOTE COME ON? Ten notes a file, one every 1.5 s from 1 s (reference/test-ten-stabs-velocity-*.csv),
# rendered with tools/render (--from 0); for each: how long its loudness (8 ms windows, 2 ms apart) takes from 10% to 50%
# and to 90% of its top. Printed as median and range over the ten. tools/bow.py on reads the record but locks onto the
# second note of a render, so this one reads renders. Nothing is played.
#   bow_on_render.py <render.wav> ...
import sys, numpy as np, soundfile as sf
def times(path):
    x, sr = sf.read(path); x = x.mean(axis=1); out = []
    for i in range(10):
        t = 1 + i * 1.5; a = int((t - 0.05) * sr); y = x[a:a + int(0.6 * sr)]
        hop = int(0.002 * sr); w = int(0.008 * sr)
        e = np.array([np.sqrt(np.mean(y[k:k + w] ** 2)) for k in range(0, len(y) - w, hop)])
        top = e.max(); pk = int(np.argmax(e)); ts = np.arange(len(e)) * 0.002 + 0.004
        f = lambda q: ts[np.argmax(e[:pk + 1] >= q * top)]
        out.append((1000 * (f(0.5) - f(0.1)), 1000 * (f(0.9) - f(0.1))))
    return np.array(out)
for p in sys.argv[1:]:
    o = times(p); print(f"{p:14s} 10-50%: median {np.median(o[:,0]):4.0f} ms (range {o[:,0].min():.0f}-{o[:,0].max():.0f})   10-90%: median {np.median(o[:,1]):4.0f} ms (range {o[:,1].min():.0f}-{o[:,1].max():.0f})")
