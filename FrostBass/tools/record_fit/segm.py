import soundfile as sf, numpy as np, sys
from scipy.signal import resample_poly, stft
S,B=sys.argv[1:3]; sr=48000; a,b=29.44,44.44
rec,r0=sf.read(B+'/reference/record-bass-stem.flac'); rec=rec if rec.ndim==1 else rec.mean(axis=1)
if r0!=sr: rec=resample_poly(rec,sr,r0)
def mono(p): x,_=sf.read(p); return x.mean(axis=1) if x.ndim>1 else x
segs={'record':rec[int(a*sr):int(b*sr)]}
for k in ['current','match','wah']: segs[k]=sum(mono(f'{S}/{k}-{p}.wav')[:int(185*sr)] for p in ['roots','sec','main'])[int(a*sr):int(b*sr)]
def prof(x):
    f,t,Z=stft(x,sr,nperseg=8192); P=(np.abs(Z)**2).mean(axis=1); ref=P[(f>=40)&(f<250)].sum()
    lo=10*np.log10(P[(f>=30)&(f<63)].sum()/ref); mid=10*np.log10(P[(f>=250)&(f<1000)].sum()/ref); hi=10*np.log10(P[(f>=1000)&(f<4000)].sum()/ref)
    m=(f>40)&(f<4000); c=(P[m]*f[m]).sum()/P[m].sum(); return lo,mid,hi,c
R=prof(segs['record'])
print('clip      30-63 Hz  250-1k  1k-4k (dB re 40-250 Hz, minus the record)   centre (Hz)')
for k,x in segs.items():
    p=prof(x); print(f'{k:8s} {p[0]-R[0]:+8.1f} {p[1]-R[1]:+8.1f} {p[2]-R[2]:+7.1f}   {p[3]:8.0f}')
