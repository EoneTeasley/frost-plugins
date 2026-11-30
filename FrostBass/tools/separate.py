# Split a song into Demucs's four stems (htdemucs), reading and writing with soundfile (no torchaudio I/O).
# (kept here 2026-11-27: the copy in a session scratchpad was cleared with it)
#   uv run -q --python 3.11 --with demucs --with soundfile --with torch --with "setuptools<81" python -I tools/separate.py song.wav stems/ mps
import sys, os, numpy as np, soundfile as sf, torch
from demucs.pretrained import get_model
from demucs.apply import apply_model
src, out, dev = sys.argv[1], sys.argv[2], (sys.argv[3] if len(sys.argv) > 3 else 'cpu')
m = get_model('htdemucs'); m.eval()
x, sr = sf.read(src, always_2d=True); assert sr == m.samplerate, sr
w = torch.tensor(x.T, dtype=torch.float32); ref = w.mean(0); w = (w - ref.mean()) / ref.std()
with torch.no_grad(): s = apply_model(m, w[None], device=dev, split=True, overlap=0.25, progress=False)[0]
s = s * ref.std() + ref.mean(); os.makedirs(out, exist_ok=True)
for name, y in zip(m.sources, s): sf.write(f'{out}/{name}.wav', y.numpy().T, sr, subtype='FLOAT')
print('stems:', m.sources)
