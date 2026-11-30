# Measure the renders without playing them: octave-down content of the Blue Box, the Phase 90's moving notch.
# Run with ~/.local/share/flstudio-mcp/.venv/bin/python (numpy + soundfile).
import sys, os, json
import numpy as np, soundfile as sf

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
R = lambda f: os.path.join(HERE, "renders", f)
TAKE = os.path.expanduser("~/Documents/Image-Line/FL Studio/Projects/Poly Blue Octave Fuzz/Samples/Guitar test - Blitzkreig take.wav")


def mono(path):
    x, fs = sf.read(path, dtype="float64")
    return (x.mean(axis=1) if x.ndim > 1 else x), fs


def frames(x, n=8192, hop=2048):
    w = np.hanning(n)
    idx = range(0, len(x) - n, hop)
    return np.array([x[i:i + n] * w for i in idx]), n, hop


def f0_track(x, fs):                                   # autocorrelation pitch, 70..700 Hz, with a voicing confidence
    F, n, hop = frames(x, 4096, 2048)
    out = []
    for fr in F:
        fr = fr - fr.mean()
        ac = np.fft.irfft(np.abs(np.fft.rfft(fr, 2 * n)) ** 2)[:n]
        if ac[0] <= 0: out.append((0, 0)); continue
        ac = ac / ac[0]
        lo, hi = int(fs / 700), int(fs / 70)
        k = lo + int(np.argmax(ac[lo:hi]))
        out.append((fs / k, ac[k]))
    return np.array(out), hop


def band_energy(spec, freqs, f, rel=0.06):
    m = (freqs > f * (1 - rel)) & (freqs < f * (1 + rel))
    return spec[m].sum() if m.any() else 0.0


def octave_report(x_dry, fs, path):
    y, _ = mono(path)
    tr, hop = f0_track(x_dry, fs)
    F, n, _ = frames(y, 8192, hop)
    Fd, _, _ = frames(x_dry, 8192, hop)
    freqs = np.fft.rfftfreq(n, 1 / fs)
    rms_d = np.array([np.sqrt((f ** 2).mean()) for f in Fd])
    loud = rms_d > np.percentile(rms_d, 60)
    ratios, ratios_dry = [], []
    for i in range(min(len(F), len(tr))):
        f0, conf = tr[i]
        if conf < 0.6 or not loud[i] or f0 < 75: continue
        S = np.abs(np.fft.rfft(F[i])) ** 2; Sd = np.abs(np.fft.rfft(Fd[i])) ** 2
        ratios.append(10 * np.log10((band_energy(S, freqs, f0 / 4) + 1e-20) / (band_energy(S, freqs, f0) + 1e-20)))
        ratios_dry.append(10 * np.log10((band_energy(Sd, freqs, f0 / 4) + 1e-20) / (band_energy(Sd, freqs, f0) + 1e-20)))
    return dict(frames=len(ratios), sub2_vs_fundamental_dB=float(np.median(ratios)) if ratios else None,
                same_in_dry_dB=float(np.median(ratios_dry)) if ratios_dry else None)


def notch_track(path_in, path_out):                     # the deepest dip of |out/in| in 100..3000 Hz, frame by frame
    x, fs = mono(path_in); y, _ = mono(path_out)
    Fx, n, hop = frames(x, 4096, 512); Fy, _, _ = frames(y, 4096, 512)
    freqs = np.fft.rfftfreq(n, 1 / fs); m = (freqs > 100) & (freqs < 3000)
    k = np.ones(9) / 9
    track = []
    for a, b in zip(Fx, Fy):
        H = np.convolve(np.abs(np.fft.rfft(b)) ** 2, k, "same") / (np.convolve(np.abs(np.fft.rfft(a)) ** 2, k, "same") + 1e-20)
        track.append(freqs[m][np.argmin(H[m])])
    track = np.array(track); t = np.arange(len(track)) * hop / fs
    lt = np.log(track) - np.log(track).mean()
    ac = np.correlate(lt, lt, "full")[len(lt) - 1:]; ac /= ac[0]
    lo = int(0.1 * fs / hop)                            # periods from 0.1 s
    # first local maximum after the first zero crossing = the LFO period
    z = np.argmax(ac[lo:] < 0) + lo
    p = z + int(np.argmax(ac[z:z + int(10 * fs / hop)]))
    return dict(rate_Hz=float(fs / hop / p), notch_low_Hz=float(np.percentile(track, 5)), notch_high_Hz=float(np.percentile(track, 95))), (t, track)


if __name__ == "__main__":
    x, fs = mono(TAKE)
    rep = {}
    for b in ("10", "50", "90"):
        rep["bluebox blend %s%%" % b] = octave_report(x, fs, R("bluebox-blend%s.wav" % b))
    rep["phase90 speed 40% on white noise"], _ = notch_track(R("noise.wav"), R("phase90-noise.wav"))
    rep["phase90 speed 40% on his take"], _ = notch_track(TAKE, R("phase90-speed40.wav"))
    print(json.dumps(rep, indent=1))
