#!/usr/bin/env python3
"""Cut a long recording of spoken lines into one file per line, at the quiet between them.
usage: tools/py.sh tools/split_lines.py <in.wav> <outdir> [gap_s=0.45] [floor_db=-40]
A line ends where the level stays floor_db under the recording's loud level for gap_s; each file keeps 0.05 s before
the line and everything up to the next line's start (at most 2 s), so the room's tail stays on it.
Prints the list (start, length) and the noise floor between lines."""
import sys, os, numpy as np, soundfile as sf

def main():
    src, out = sys.argv[1], sys.argv[2]
    gap = float(sys.argv[3]) if len(sys.argv) > 3 else 0.45
    floor = float(sys.argv[4]) if len(sys.argv) > 4 else -40
    x, sr = sf.read(src, always_2d=True); m = x.mean(axis=1)
    print(f"{src}: {len(m)/sr:.1f} s, {x.shape[1]} ch, {sr} Hz; L/R correlation {np.corrcoef(x[:,0], x[:,-1])[0,1]:.4f}")
    hop = int(0.01 * sr); k = len(m) // hop
    e = 10 * np.log10(np.mean(m[:k * hop].reshape(k, hop) ** 2, axis=1) + 1e-20)
    loud = np.percentile(e, 95); on = e > loud + floor
    # runs of 'on', joined over gaps shorter than gap
    runs = []; i = 0
    while i < k:
        if on[i]:
            j = i
            while j < k and (on[j] or (np.any(on[j:j + int(gap / 0.01)]))): j += 1
            runs.append((i, j)); i = j
        else: i += 1
    runs = [(a, b) for a, b in runs if (b - a) * 0.01 > 0.25]
    os.makedirs(out, exist_ok=True)
    quiet = e[~on]
    print(f"{len(runs)} lines; loud level {loud:.1f} dB, between lines median {np.median(quiet):.1f} dB")
    for n, (a, b) in enumerate(runs):
        nxt = runs[n + 1][0] if n + 1 < len(runs) else k
        s = max(0, a - 5) * hop; t = min(nxt - 2, b + 200) * hop
        sf.write(os.path.join(out, f"{n:03d}_{a*0.01:07.2f}s.wav"), x[s:t], sr, subtype="FLOAT")
    print("first:", [(round(a * 0.01, 2), round((b - a) * 0.01, 2)) for a, b in runs[:12]])

if __name__ == "__main__":
    main()
