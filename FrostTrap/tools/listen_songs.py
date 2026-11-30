"""make_listen.py -- for each record rhythm: an A/B file (the record's 8 bars, a second of silence, then Frost Trap playing the
new rhythm with its record kit, as the plugin does), the v2 loop cut from the record into FL's Record Loops, and the record
kit's one-shots into FL's Packs > Samples > Frost Trap Record Kits. Nothing is played."""
import json, os, subprocess, numpy as np, soundfile as sf, librosa
FT = os.path.expanduser("~/RiderProjects/FrostTrap"); FLS = os.path.expanduser("~/Music/FL Samples")
LISTEN = os.path.expanduser("~/Music/Frost Trap/Listen/2026-11-23 record, then Frost Trap")
LOOPS = f"{FLS}/Drum Loops/Frost Trap Record Loops"; KITS = f"{FLS}/Frost Trap Record Kits"
os.makedirs(LISTEN, exist_ok=True); os.makedirs(KITS, exist_ok=True)
songs = [("look-at-me", "Look At Me!", "Look At Me"), ("yung-bratz", "YuNg BrAtZ", "YuNg BrAtZ"), ("rip-roach", "RIP Roach", "RIP Roach"),
         ("lemonade", "Lemonade", "Lemonade"), ("right-thurr", "Right Thurr", "Right Thurr"), ("crank-that", "Crank That", "Crank That"),
         ("a-milli", "A Milli", "A Milli"), ("ice-cream-paint-job", "Ice Cream Paint Job", "Ice Cream Paint Job")]
LANE_NAMES = [("kick", "kick"), ("snare", "snare"), ("clap", "clap"), ("snap", "snap"), ("rim", "rim"), ("hat", "hat"), ("ohat", "open hat")]
SR = 48000
def fades(y, ms=4):
    n = int(SR * ms / 1000); y = y.copy(); y[:, :n] *= np.linspace(0, 1, n); y[:, -n:] *= np.linspace(1, 0, n); return y
def peak1(y): return y / (abs(y).max() + 1e-12) * 10 ** (-1 / 20)
def rms(y): return np.sqrt(np.mean(y ** 2) + 1e-12)
def mmss(t): return f"{int(t // 60)}m{int(t % 60):02d}s"
for i, (key, name, plain) in enumerate(songs, 1):
    d = json.load(open(f"rx/{key}.json")); bpm, t0, L = d["bpm"], d["t0"], d["bars"]; barlen = 240 / bpm
    r0 = d["repeats"][0]; a = t0 + (r0 - 1) * barlen; nb = 8
    dr, _ = librosa.load(f"rec/songs/out/{key}/stems/drums.wav", sr=SR, mono=False, offset=a, duration=nb * barlen)
    ba, _ = librosa.load(f"rec/songs/out/{key}/stems/bass.wav", sr=SR, mono=False, offset=a, duration=nb * barlen)
    rec = dr + ba
    tmp = f"ft_render/{key}.wav"
    subprocess.run([f"{FT}/traptool", "render", name, os.path.abspath(tmp), str(nb), str(bpm)], cwd=FT, check=True, capture_output=True)
    new, sr2 = sf.read(tmp); new = new.T; assert sr2 == SR
    rec = rec * (rms(new) / rms(rec))                          # the same loudness, so the ear compares the beat, not the level
    ab = np.concatenate([fades(rec), np.zeros((2, SR)), fades(new)], 1)
    ab = ab / max(1.0, abs(ab).max() / 10 ** (-1 / 20))
    out = f"{LISTEN}/{i} {plain} - record, then Frost Trap.wav"; sf.write(out, ab.T, SR, subtype="PCM_24")
    # the loop the rhythm is taken from, cut from the record (one loop), for FL
    sd = f"{LOOPS}/{i} {plain}"; os.makedirs(sd, exist_ok=True)
    for j, (stem, label) in enumerate(((dr, "drums"), (ba, "808 + bass")), 3):
        cut = stem[:, :int(L * barlen * SR)]
        if abs(cut).max() < 1e-4: continue
        sf.write(f"{sd}/{j} {plain} {label} - the loop Frost Trap plays now, from {mmss(a)}, {L} bars at {bpm:g} BPM.wav", peak1(fades(cut)).T, SR, subtype="PCM_24")
    # the record kit, one shot per drum and the 808 note
    kd = f"{KITS}/{i} {plain}"; os.makedirs(kd, exist_ok=True); kj = json.load(open(f"rx/{key}.kit/kit.json")); n = 0
    for f, label in LANE_NAMES:
        p = f"rx/{key}.kit/{f}.wav"
        if not os.path.exists(p): continue
        y, s0 = sf.read(p); y = librosa.resample(y.T, orig_sr=s0, target_sr=SR); n += 1
        sf.write(f"{kd}/{n} {plain} {label}.wav", peak1(fades(y, 2)).T, SR, subtype="PCM_24")
    y, s0 = sf.read(f"rx/{key}.kit/bass.wav"); y = librosa.resample(y.T, orig_sr=s0, target_sr=SR); n += 1
    note = librosa.midi_to_note(kj["bass_root"], unicode=False, cents=False)
    sf.write(f"{kd}/{n} {plain} 808 ({note}).wav", peak1(fades(y, 2)).T, SR, subtype="PCM_24")
    print(f"{i} {plain}: A/B {ab.shape[1] / SR:.1f} s; loop from {mmss(a)}; kit {n} sounds")
