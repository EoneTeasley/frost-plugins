import runpy, sys, numpy as np
sys.argv=['x',sys.argv[1],sys.argv[2]]
src=open('octread.py').read().split("rows=[]")[0]
g={}; exec(src,g)
import soundfile as sf
from scipy.signal import resample_poly
mono=g['mono']; S,T=sys.argv[1:3]; parts={p:mono(f'{S}/proj-{p}.wav') for p in ('roots','secondary','main')}; L=min(map(len,parts.values()))
roots,sec,hz,tone=g['roots'],g['sec'],g['hz'],g['tone']
for db in (0,-3,-6,-8,-10,-12):
    x=parts['roots'][:L]+parts['main'][:L]+10**(db/20)*parts['secondary'][:L]; d=[]
    for a,b,k,v in sec:
        if a<5.9 or a>29.2 or b-a<0.12: continue
        bf=[r for r in roots if r[1]<=a+0.02 and r[1]>a-0.1]
        if not bf: continue
        ra,rb,rk,_=bf[-1]
        if k-rk not in (12,24): continue
        d.append(20*np.log10(tone(x,hz(k),a+0.03,min(b,a+0.17))/tone(x,hz(rk),ra+0.03,min(rb,ra+0.17))))
    print(f'octave line {db:+d} dB: octave pitch against the root just before, median {np.median(d):+.1f} dB')
