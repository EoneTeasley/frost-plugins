# Split a song into drums / bass / other / vocals with Demucs (htdemucs), loading audio with librosa (ffmpeg here is x86).
import sys, numpy as np, librosa, torch, wave
from demucs.pretrained import get_model
from demucs.apply import apply_model
src, outdir = sys.argv[1], sys.argv[2]
y, sr = librosa.load(src, sr=44100, mono=False)
if y.ndim == 1: y = np.stack([y, y])
m = get_model("htdemucs"); m.eval()
wav = torch.tensor(y, dtype=torch.float32)
ref = wav.mean(0); wav = (wav - ref.mean()) / ref.std()
with torch.no_grad():
    out = apply_model(m, wav[None], device="cpu", split=True, overlap=0.25, progress=False)[0]
out = out * ref.std() + ref.mean()
for name, s in zip(m.sources, out):
    a = np.clip(s.numpy().T, -1, 1); pcm = (a * 32767).astype(np.int16)
    with wave.open(f"{outdir}/{name}.wav", "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100); w.writeframes(pcm.tobytes())
    print(name, float(np.abs(a).max()))
