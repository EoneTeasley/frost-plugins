import soundfile as sf, numpy as np, pyloudnorm as pyln, sys
from scipy.signal import resample_poly
S=sys.argv[1]; B=sys.argv[2]; sr=48000; a,b=29.44,44.44
rec,r0=sf.read(B+'/reference/record-bass-stem.flac'); rec=rec if rec.ndim==1 else rec.mean(axis=1)
if r0!=sr: rec=resample_poly(rec,sr,r0)
def mono(p): x,_=sf.read(p); return x.mean(axis=1) if x.ndim>1 else x
segs=[('record',rec[int(a*sr):int(b*sr)])]
for k in ['current','match','wah']:
    x=sum(mono(f'{S}/{k}-{p}.wav')[:int(185*sr)] for p in ['roots','sec','main']); segs.append((k,x[int(a*sr):int(b*sr)]))
m=pyln.Meter(sr); target=m.integrated_loudness(segs[0][1])
out=[]; fade=int(0.01*sr)
for i,(k,x) in enumerate(segs):
    g=10**((target-m.integrated_loudness(x))/20); x=x*g; x[:fade]*=np.linspace(0,1,fade); x[-fade:]*=np.linspace(1,0,fade)
    l,lr=sf.read(f'{S}/l{i}.aiff'); l=l if l.ndim==1 else l.mean(axis=1); l=resample_poly(l,sr,lr) if lr!=sr else l; l=l/np.abs(l).max()*10**(-12/20)
    out+= [l, np.zeros(int(0.5*sr)), x, np.zeros(int(1.0*sr))]
    print(f'{i+1} {k:8s} gain {20*np.log10(g):+5.1f} dB, peak after {20*np.log10(np.abs(x).max()):5.1f} dBFS')
y=np.concatenate(out); pk=np.abs(y).max()
if pk>10**(-1/20): y*=10**(-1/20)/pk
sf.write(f'{S}/reel.wav',np.stack([y,y],1),sr,subtype='FLOAT')
print(f'reel {len(y)/sr:.1f} s, peak {20*np.log10(np.abs(y).max()):.1f} dBFS, samples at full scale {(np.abs(y)>=1).sum()}, loudness {m.integrated_loudness(y):.1f} LUFS')
