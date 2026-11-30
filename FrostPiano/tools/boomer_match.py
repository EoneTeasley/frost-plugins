"""Boomer match: a render of the game's notes against the game sample, by measured spectrum and decay.
   bmatch.py <game.wav> <render.wav> [--quiet]   (both 48 kHz; the game's notes: C1 0.0, C#1 .25, D#1 .5, F1 .75, E1 1.0 held)"""
import numpy as np, soundfile as sf, sys
from scipy.signal import stft
STRIKES=[0.0,0.25,0.5,0.75,1.0]; END=4.85; E1=41.0
def load(p):
    x,sr=sf.read(p); assert sr==48000,(p,sr)
    m=x.mean(1) if x.ndim>1 else x
    corr=np.corrcoef(x[:,0],x[:,1])[0,1] if x.ndim>1 else 1.0
    return m[:int(END*48000)],corr
THIRDS=[40*2**(i/3) for i in range(25)]   # 40 Hz .. 10 kHz
def thirds(m,a=0,b=END):
    seg=m[int(a*48000):int(b*48000)]
    P=abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/48000)
    o=np.array([10*np.log10(P[(f>=c/2**(1/6))&(f<c*2**(1/6))].sum()+1e-30) for c in THIRDS])
    return o-10*np.log10((10**(o/10)).sum())
def env(m,lo,hi,hop=0.02):
    f,t,Z=stft(m,48000,nperseg=4096,noverlap=4096-int(hop*48000))
    k=(f>=lo)&(f<hi); return t,10*np.log10((abs(Z[k])**2).sum(0)+1e-20)
def slope(t,d,a,b):
    k=(t>=a)&(t<=b); return np.polyfit(t[k],d[k],1)[0]
def partials(m,a,b,f0=E1,B=9.2e-5,top=24):
    seg=m[int(a*48000):int(b*48000)]; N=1<<20
    S=abs(np.fft.rfft(seg*np.hanning(len(seg)),N)); f=np.fft.rfftfreq(N,1/48000)
    out=[]
    for n in range(1,top+1):
        g=n*f0*np.sqrt(1+B*n*n); k=(f>g*0.99)&(f<g*1.01)
        i=np.argmax(S[k]); out.append((f[k][i],20*np.log10(S[k][i]+1e-12)))
    hz=np.array([h for h,_ in out]); db=np.array([d for _,d in out]); return hz,db-db.max()
def fitB(hz):
    from scipy.optimize import least_squares
    n=np.arange(1,len(hz)+1); r=least_squares(lambda p: hz-n*p[0]*np.sqrt(1+p[1]*n*n),[E1,1e-4]); return r.x
def centroid(m,at,ms=60):
    seg=m[int(at*48000):int((at+ms/1000)*48000)]; P=abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/48000)
    return (P*f).sum()/P.sum()
def partial_slopes(m,f0=E1,B=9.2e-5,a=1.3,b=4.7,ns=range(1,21)):
    f,t,Z=stft(m,48000,nperseg=16384,noverlap=16384-960); A=abs(Z)
    out=[]
    for n in ns:
        g=n*f0*np.sqrt(1+B*n*n); k=(f>g*0.993)&(f<g*1.007)
        d=20*np.log10(A[k].max(0)+1e-12); kk=(t>=a)&(t<=b); out.append(np.polyfit(t[kk],d[kk],1)[0])
    return np.array(out)
def report(game,ren,quiet=False):
    g,cg=load(game); r,cr=load(ren)
    res={}
    tg,tr=thirds(g),thirds(r); d=tr-tg; w=(np.array(THIRDS)>=50)&(np.array(THIRDS)<=8000)
    res['tone_avg']=np.abs(d[w]).mean(); res['tone_worst']=np.abs(d[w]).max()
    # each strike's own quarter second
    sd=[]
    for i,a in enumerate(STRIKES[:4]):
        sd.append(np.abs((thirds(r,a,a+0.25)-thirds(g,a,a+0.25))[w]).mean())
    res['strikes_avg']=np.mean(sd)
    # decay after the last strike, by band
    bands=[(30,120),(120,400),(400,1200),(1200,4000),(4000,10000)]
    dec=[]
    for lo,hi in bands:
        t1,e1=env(g,lo,hi); t2,e2=env(r,lo,hi); dec.append((slope(t1,e1,1.3,4.7),slope(t2,e2,1.3,4.7)))
    res['decay']=dec
    # level of each band against the whole, after 1.3 s (the held E1)
    hz1,p1=partials(g,1.3,3.0); hz2,p2=partials(r,1.3,3.0)
    res['partials_avg']=np.abs(p2[:16]-p1[:16]).mean()
    res['B']=(fitB(hz1)[1],fitB(hz2)[1])
    res['cent']=[(centroid(g,a),centroid(r,a)) for a in STRIKES]
    sg_,sr_=partial_slopes(g),partial_slopes(r)
    res['pslope']=(sg_,sr_)
    # broadband: how far it falls from the E1 strike to 4.5 s
    t1,e1=env(g,30,12000); t2,e2=env(r,30,12000)
    def drop(t,e): return e[(t>1.0)&(t<1.3)].max()-e[(t>4.3)&(t<4.6)].mean()
    res['drop']=(drop(t1,e1),drop(t2,e2))
    res['corr']=(cg,cr)
    if not quiet:
        print('third-octave Hz :'+''.join(f'{c:6.0f}' for c in THIRDS))
        print('game dB         :'+''.join(f'{v:6.1f}' for v in tg))
        print('render dB       :'+''.join(f'{v:6.1f}' for v in tr))
        print('render - game   :'+''.join(f'{v:6.1f}' for v in d))
        print(f"TONE (50 Hz-8 kHz, whole 4.85 s): average {res['tone_avg']:.1f} dB, worst {res['tone_worst']:.1f} dB")
        print(f"EACH STRIKE'S quarter second (C1 C#1 D#1 F1): average {res['strikes_avg']:.1f} dB  ({' '.join(f'{x:.1f}' for x in sd)})")
        print('DECAY of the held E1, 1.3-4.7 s, dB/s   game / render')
        for (lo,hi),(a,b) in zip(bands,dec): print(f'   {lo:5d}-{hi:5d} Hz  {a:6.1f} / {b:6.1f}')
        print(f"   whole sound falls from the E1 strike to 4.5 s: game {res['drop'][0]:.1f} dB, render {res['drop'][1]:.1f} dB")
        print(f"E1's PARTIALS 1-16 (1.3-3.0 s), level vs its loudest: mean difference {res['partials_avg']:.1f} dB")
        print('   game  :'+''.join(f'{v:6.1f}' for v in p1[:16])); print('   render:'+''.join(f'{v:6.1f}' for v in p2[:16]))
        print('   partial slopes dB/s game  :'+''.join(f'{v:6.1f}' for v in sg_)); print('   partial slopes dB/s render:'+''.join(f'{v:6.1f}' for v in sr_))
        print(f"STIFFNESS B on E1 (f_n = n f1 sqrt(1+B n^2)): game {res['B'][0]:.2e}, render {res['B'][1]:.2e}")
        print('BRIGHTNESS of each strike (centroid, first 60 ms, Hz) game / render: '+'  '.join(f'{a:.0f}/{b:.0f}' for a,b in res['cent']))
        print(f"LEFT/RIGHT alike (1 = mono): game {cg:.3f}, render {cr:.3f}")
    return res
if __name__=='__main__': report(sys.argv[1],sys.argv[2],'--quiet' in sys.argv)
