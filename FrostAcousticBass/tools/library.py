# His FL library's copy of the comparison (Packs > Samples > 7 Songs > Violent Femmes - Acoustic Bass): the record's solo
# and the three sounds playing its notes, ALL AT ONE LOUDNESS (BS.1770 LUFS, tools/loud.py), then ONE gain for the four
# so the loudest peak of them is -1 dBFS (so the takes are as loud as each other and as the record, and nothing clips).
# Not trimmed: each take starts where the record starts, so the four dropped at one spot in FL line up note for note.
# 5 ms fades at each end; 48 kHz stereo 24-bit. The full songs go in "Full songs", each at peak -1 dBFS at its own rate. Nothing plays.
#   library.py <dest folder> <record.wav> <femmes.wav> <thumb.wav> <pick.wav> <reel.wav> [<song name> <song.wav>]...
import os, sys, numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from loud import lufs
dest, rec, fem, thu, pic, reel, *songs = sys.argv[1:]
def read(p):
    x, sr = sf.read(p, always_2d=True); assert sr == 48000, (p, sr)
    return np.repeat(x, 2, axis=1) if x.shape[1] == 1 else x[:, :2]
def fade(x, ms=5):
    n = int(48 * ms); w = np.ones(len(x)); w[:n] = np.linspace(0, 1, n); w[-n:] = np.linspace(1, 0, n); return x * w[:, None]
four = [('1 Please Do Not Go - bass solo (the record, 2-20).wav', read(rec))]
r = lufs(four[0][1], 48000)
for name, p in (('2 Frost Acoustic Bass - Femmes - same notes.wav', fem), ('3 Frost Acoustic Bass - Femmes Thumb - same notes.wav', thu),
                ('4 Frost Acoustic Bass - Femmes Pick - same notes.wav', pic)):
    x = read(p); four.append((name, x * 10 ** ((r - lufs(x, 48000)) / 20)))
g = 10 ** (-1 / 20) / max(np.max(np.abs(x)) for _, x in four)
for name, x in four:
    y = fade(x * g); sf.write(os.path.join(dest, name), y, 48000, subtype='PCM_24')
    print(f'{lufs(y, 48000):7.2f} LUFS  peak {20 * np.log10(np.max(np.abs(y))):6.2f} dBFS  {name}')
y = read(reel); sf.write(os.path.join(dest, '5 Record vs plugin - listening reel.wav'), fade(y), 48000, subtype='PCM_24')
print(f'{lufs(y, 48000):7.2f} LUFS  peak {20 * np.log10(np.max(np.abs(y))):6.2f} dBFS  5 (as tools/reel.py made it)')
if songs:
    os.makedirs(os.path.join(dest, 'Full songs'), exist_ok=True)
    for name, p in zip(songs[0::2], songs[1::2]):
        x, sr = sf.read(p, always_2d=True); n = int(sr * 0.005)   # the song's own rate (the downloads are 44.1 kHz)
        y = x * 10 ** (-1 / 20) / np.max(np.abs(x)); w = np.ones(len(y)); w[:n] = np.linspace(0, 1, n); w[-n:] = np.linspace(1, 0, n); y *= w[:, None]
        sf.write(os.path.join(dest, 'Full songs', name + '.wav'), y, sr, subtype='PCM_24')
        print(f'{lufs(y, sr):7.2f} LUFS  peak {20 * np.log10(np.max(np.abs(y))):6.2f} dBFS  {len(y) / sr:6.1f} s at {sr} Hz  Full songs/{name}.wav')
