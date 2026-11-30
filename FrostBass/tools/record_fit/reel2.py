# A listening reel, made offline and never played: spoken label, the clip, a second of quiet, the next. Every clip is the
# same stretch of the song, brought to the first clip's loudness.
#   reel2.py <out.wav> <from_s> <to_s> "label|file[+file+file]" ...   (several files are summed: the three parts)
# The labels are spoken by macOS `say` into files (nothing is played aloud). Prints each clip's gain and the reel's peak,
# full-scale samples and loudness.
import soundfile as sf, numpy as np, pyloudnorm as pyln, sys, subprocess, tempfile, os
from scipy.signal import resample_poly
out=sys.argv[1]; a,b=float(sys.argv[2]),float(sys.argv[3]); sr=48000; T=tempfile.mkdtemp()
def mono(p):
    x,r=sf.read(p); x=x.mean(axis=1) if x.ndim>1 else x
    return resample_poly(x,sr,r) if r!=sr else x
m=pyln.Meter(sr); parts=[]; target=None; fade=int(0.01*sr)
for i,arg in enumerate(sys.argv[4:]):
    label,files=arg.split('|',1); x=sum(mono(f)[int(a*sr):int(b*sr)] for f in files.split('+'))
    L=m.integrated_loudness(x); target=L if target is None else target; g=10**((target-L)/20); x=x*g
    x[:fade]*=np.linspace(0,1,fade); x[-fade:]*=np.linspace(1,0,fade)
    subprocess.run(['say','-o',f'{T}/l{i}.aiff',label],check=True); l,lr=sf.read(f'{T}/l{i}.aiff'); l=l if l.ndim==1 else l.mean(axis=1)
    l=resample_poly(l,sr,lr) if lr!=sr else l; l=l/np.abs(l).max()*10**(-12/20)
    parts+=[l,np.zeros(int(0.5*sr)),x,np.zeros(int(1.0*sr))]
    print(f'{i+1} {label!r}: gain {20*np.log10(g):+5.1f} dB, peak after {20*np.log10(np.abs(x).max()):5.1f} dBFS')
y=np.concatenate(parts); pk=np.abs(y).max()
if pk>10**(-1/20): y*=10**(-1/20)/pk
sf.write(out,np.stack([y,y],1),sr,subtype='FLOAT')
print(f'reel {len(y)/sr:.1f} s, peak {20*np.log10(np.abs(y).max()):.1f} dBFS, true peak {20*np.log10(np.abs(resample_poly(y,4,1)).max()):.1f} dBTP, samples at full scale {(np.abs(y)>=1).sum()}, loudness {m.integrated_loudness(y):.1f} LUFS')
