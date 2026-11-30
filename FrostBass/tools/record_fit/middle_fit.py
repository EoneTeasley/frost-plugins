# 2026-11-25: which bell (after the engine) matches reel 11's zero-phase 250 Hz-1 kHz cut on version 4's three parts?
#   middle_fit.py <folder holding t08d-{roots,secondary,main}.wav>   (version 4 = render --sound changes/bare --thumb 0.8 --set drive=0)
# Fast: one FFT of version 4; every candidate bell applied as |H|^2 on that spectrum (a linear filter after everything).
import soundfile as sf, numpy as np, sys
from scipy.signal import butter, sosfreqz, freqz
S=sys.argv[1]; sr=48000
x=sum(sf.read(f'{S}/t08d-{p}.wav')[0][:,0][:int(188*sr)] for p in ('roots','secondary','main'))
P0=np.abs(np.fft.rfft(x))**2; f0r=np.fft.rfftfreq(len(x),1/sr); edges=np.geomspace(20,12000,1201); k=np.digitize(f0r,edges); P=np.bincount(k,P0,1202)[1:1201]; fr=np.sqrt(edges[:-1]*edges[1:])
_,B=sosfreqz(butter(2,[250,1000],'band',fs=sr,output='sos'),worN=fr,fs=sr); Href=(1-0.6*np.abs(B)**2)**2   # zero-phase: real gain
def Hbell(g,f0,Q):
    A=10**(g/40); w=2*np.pi*f0/sr; al=np.sin(w)/(2*Q)
    _,h=freqz([1+al*A,-2*np.cos(w),1-al*A],[1+al/A,-2*np.cos(w),1-al/A],worN=fr,fs=sr); return np.abs(h)**2
cent=31.5*2**(np.arange(0,22)/3); idx=[(fr>c/2**(1/6))&(fr<c*2**(1/6)) for c in cent]
th=lambda Q:np.array([10*np.log10((Q[m]).sum()+1e-20) for m in idx])
band=lambda Q,lo,hi:10*np.log10(Q[(fr>lo)&(fr<hi)].sum())
rel=lambda Q:band(Q,250,1000)-band(Q,40,250)
ref=P*Href; tr=th(ref); print(f'v4 {rel(P):+.2f} reel {rel(ref):+.2f}')
best=[]
for g in np.arange(-6,-14.1,-0.5):
    for Q in (0.5,0.6,0.7,0.8,0.9,1.0,1.1,1.25,1.4):
        for f0 in (420,450,480,500,530,560,600):
            y=P*Hbell(g,f0,Q); d=(th(y)-tr)[:20]; best.append((np.sqrt((d**2).mean()),np.abs(d).max(),g,Q,f0,rel(y)))
for r in sorted(best)[:8]: print('rms %.2f max %.1f  g %.1f Q %.2f f0 %d band %+.2f'%r)
for g,Q,f0 in ((-9,0.9,500),(-10,0.7,500),(-11,0.7,500)):
    y=P*Hbell(g,f0,Q); print(g,Q,f0,' '.join(f'{c:.0f}:{v:+.1f}' for c,v in zip(cent[:20],(th(y)-tr)[:20])))
print('reel cut by band', ' '.join(f'{c:.0f}:{v:+.1f}' for c,v in zip(cent[:20],(tr-th(P))[:20])))
