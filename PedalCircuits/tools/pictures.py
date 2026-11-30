# Spectrogram pictures of the renders (lightness only: loud = white, quiet = black, no hue to tell apart).
# numpy + a hand-written PNG; labels go in an SVG around it; qlmanage turns the SVG into a PNG.
import os, sys, zlib, struct, base64, subprocess
import numpy as np, soundfile as sf

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
R = lambda f: os.path.join(HERE, "renders", f)
TAKE = os.path.expanduser("~/Documents/Image-Line/FL Studio/Projects/Poly Blue Octave Fuzz/Samples/Guitar test - Blitzkreig take.wav")


def mono(p):
    x, fs = sf.read(p, dtype="float64"); return (x.mean(axis=1) if x.ndim > 1 else x), fs


def png(gray):                                           # 8-bit greyscale PNG bytes
    h, w = gray.shape
    raw = b"".join(b"\0" + gray[i].tobytes() for i in range(h))
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    return b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw, 9)) + ch(b"IEND", b"")


def spectro(x, fs, t0, t1, f0, f1, W, H, n=8192, floor=70):
    x = x[int(t0 * fs):int(t1 * fs)]
    hop = max(1, (len(x) - n) // W); win = np.hanning(n)
    cols = []
    for i in range(W):
        s = x[i * hop:i * hop + n]
        if len(s) < n: s = np.pad(s, (0, n - len(s)))
        cols.append(np.abs(np.fft.rfft(s * win)) ** 2)
    S = np.array(cols).T; freqs = np.fft.rfftfreq(n, 1 / fs)
    fy = np.exp(np.linspace(np.log(f1), np.log(f0), H))  # log frequency, high at the top
    img = np.array([S[np.argmin(np.abs(freqs - f))] for f in fy])
    db = 10 * np.log10(img + 1e-20); db -= db.max()
    return np.clip((db + floor) / floor * 255, 0, 255).astype(np.uint8)


def panel_svg(panels, title, f0, f1, t0, t1, W=1400, H=300, out="x"):
    pad_l, pad_t, gap = 90, 70, 60
    total_h = pad_t + len(panels) * (H + gap) + 20
    s = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" font-family="Helvetica" >' % (W + pad_l + 30, total_h),
         '<rect width="100%%" height="100%%" fill="#ffffff"/>',
         '<text x="%d" y="40" font-size="30" font-weight="bold">%s</text>' % (pad_l, title)]
    for k, (label, gray) in enumerate(panels):
        y = pad_t + k * (H + gap) + 30
        s.append('<text x="%d" y="%d" font-size="22">%s</text>' % (pad_l, y - 8, label))
        s.append('<image x="%d" y="%d" width="%d" height="%d" preserveAspectRatio="none" href="data:image/png;base64,%s"/>'
                 % (pad_l, y, W, H, base64.b64encode(png(gray)).decode()))
        for f in (20, 30, 50, 100, 200, 500, 1000, 2000, 5000):
            if f0 <= f <= f1:
                fy = y + H * (np.log(f1) - np.log(f)) / (np.log(f1) - np.log(f0))
                s.append('<line x1="%d" x2="%d" y1="%.1f" y2="%.1f" stroke="#000" />' % (pad_l - 8, pad_l, fy, fy))
                s.append('<text x="%d" y="%.1f" font-size="16" text-anchor="end">%s</text>' % (pad_l - 12, fy + 5, ("%d Hz" % f) if f < 1000 else ("%d kHz" % (f // 1000))))
        for t in np.arange(np.ceil(t0), t1 + 1e-9, 1 if t1 - t0 <= 12 else 2):
            tx = pad_l + W * (t - t0) / (t1 - t0)
            s.append('<text x="%.1f" y="%d" font-size="15" text-anchor="middle">%gs</text>' % (tx, y + H + 20, t))
    s.append('</svg>')
    svg = out + ".svg"; open(svg, "w").write("\n".join(s))
    chrome = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"   # headless, own throwaway profile, exits itself
    prof = os.path.join(os.path.dirname(svg), ".chrome-profile")
    subprocess.run([chrome, "--headless", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + prof, "--screenshot=" + out + ".png",
                    "--window-size=%d,%d" % (W + pad_l + 30, total_h), "file://" + svg], capture_output=True, timeout=120)
    subprocess.run(["rm", "-rf", prof])
    return out + ".png"


if __name__ == "__main__":
    pics = os.path.join(HERE, "renders", "pictures"); os.makedirs(pics, exist_ok=True)
    x, fs = mono(TAKE); a, b = (float(v) for v in (sys.argv[1:3] if len(sys.argv) > 2 else (6, 12)))
    bb, _ = mono(R("bluebox-blend90.wav"))
    p1 = panel_svg([("His take, dry (the guitar alone)", spectro(x, fs, a, b, 15, 2000, 1400, 300, floor=60)),
                    ("Through the simulated MXR Blue Box, Blend 90%: new energy under 50 Hz (his low E is 82 Hz; two octaves under it is 20.6 Hz)", spectro(bb, fs, a, b, 15, 2000, 1400, 300, floor=60))],
                   "MXR Blue Box circuit: his take, %g to %g s, 15 Hz to 2 kHz" % (a, b), 15, 2000, a, b, out=os.path.join(pics, "bluebox-two-octaves-down"))
    nz, _ = mono(R("noise.wav")); pz, _ = mono(R("phase90-noise.wav"))
    p2 = panel_svg([("White noise in (flat)", spectro(nz, fs, 0.5, 10.5, 50, 8000, 1400, 300, n=4096, floor=40)),
                    ("Through the simulated MXR Phase 90, Speed 40%: two dark notches sweeping up and down 0.8 times a second", spectro(pz, fs, 0.5, 10.5, 50, 8000, 1400, 300, n=4096, floor=40))],
                   "MXR Phase 90 circuit: the moving notches, 50 Hz to 8 kHz", 50, 8000, 0.5, 10.5, out=os.path.join(pics, "phase90-sweeping-notches"))
    print(p1); print(p2)
