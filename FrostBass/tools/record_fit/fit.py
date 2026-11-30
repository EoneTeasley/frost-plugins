import soundfile as sf, numpy as np, csv, sys, subprocess, json, os, random
from scipy.signal import stft, resample_poly
from concurrent.futures import ThreadPoolExecutor
S=os.path.dirname(os.path.abspath(__file__)); N=os.path.expanduser('~/RiderProjects/FrostBass/reference/notes'); sr=48000
T0,T1=5.9,180.0
rec,r0=sf.read(os.path.expanduser('~/RiderProjects/FrostBass/reference/record-bass-stem.flac')); rec=rec.mean(axis=1) if rec.ndim>1 else rec
if r0!=sr: rec=resample_poly(rec,sr,r0)
rows=list(csv.DictReader(open(f'{N}/whole-song-roots.csv'))); st=np.array([float(r['start_time_s']) for r in rows])
iso=[t for i,t in enumerate(st[:-1]) if st[i+1]-t>0.4 and T0+0.5<t<T1-0.5]
edges=[30,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150]
W=[(0,0.03),(0.03,0.1),(0.1,0.2),(0.2,0.35)]
def feats(x):
    x=x[int(T0*sr):int(T1*sr)]
    f,t,Z=stft(x,sr,nperseg=8192); P=(np.abs(Z)**2).mean(axis=1)
    ref=P[(f>=40)&(f<250)].sum()
    bands=np.array([10*np.log10(P[(f>=lo)&(f<hi)].sum()/ref+1e-20) for lo,hi in zip(edges[:-1],edges[1:])])
    env=[];cen=[];hic=[]
    fr=np.fft.rfftfreq(8192,1/sr); m1=(fr>40)&(fr<4000); m2=(fr>250)&(fr<4000)
    for tt in iso:
        e=[];c=[];h=[]
        for w0,w1 in W:
            s0=int((tt-T0+w0)*sr); s1=int((tt-T0+w1)*sr); seg=x[s0:s1]; e.append(10*np.log10((seg**2).mean()+1e-20))
            F=np.abs(np.fft.rfft(seg*np.hanning(len(seg)),8192))**2; c.append((F[m1]*fr[m1]).sum()/F[m1].sum()); h.append((F[m2]*fr[m2]).sum()/F[m2].sum())
        env.append(np.array(e)-e[0]); cen.append(c); hic.append(h)
    return dict(bands=bands,env=np.median(env,axis=0),cen=np.median(cen,axis=0),hic=np.median(hic,axis=0))
R=feats(rec)
wb=np.array([1.0 if hi<=1250 else 0.4 for hi in edges[1:]])
def score(F):
    b=np.sqrt((wb*(F['bands']-R['bands'])**2).sum()/wb.sum())
    e=np.sqrt(((F['env'][1:]-R['env'][1:])**2).mean())
    c=np.sqrt((np.log2(F['cen']/R['cen'])**2).mean())*12   # semitones-ish
    h=np.sqrt((np.log2(F['hic']/R['hic'])**2).mean())*12
    return b+e+0.5*c+0.3*h, dict(bands=round(b,2),env=round(e,2),cen=round(c,2),hic=round(h,2))
def run(p,tag):
    out=f'{S}/c/{tag}.wav'
    args=[f'{S}/fitrender',N,out,str(T1)]+[f'{k}={v}' for k,v in p.items()]
    subprocess.run(args,check=True,capture_output=True)
    x,_=sf.read(out); F=feats(x); s,d=score(F); os.remove(out); return s,d,p,F
RANGES=dict(bright=(0.0,0.75),pluckAt=(0.08,0.5),ring=(2.5,10),subDb=(-20,6),under=(0.1,1.0),shutHz=(60,300),openHz=(250,2100),quack=(0.3,0.97),openMs=(5,200),shutMs=(60,500),drive=(0,0.7),squeeze=(0.1,1.0))
if __name__=='__main__':
    os.makedirs(f'{S}/c',exist_ok=True)
    mode=sys.argv[1]
    if mode=='record':
        print(json.dumps({k:np.round(v,1).tolist() for k,v in R.items()}))
    elif mode=='base':
        s,d,p,F=run({},'base'); print('current sound: score',round(s,2),d); print(json.dumps({k:np.round(v,1).tolist() for k,v in F.items()}))
    elif mode=='search':
        n=int(sys.argv[2]); seed=int(sys.argv[3]); random.seed(seed)
        best=json.loads(sys.argv[4]) if len(sys.argv)>4 else None; spread=float(sys.argv[5]) if len(sys.argv)>5 else 1.0
        cands=[]
        for i in range(n):
            if best is None: p={k:round(random.uniform(*r),3) for k,r in RANGES.items()}
            else:
                p={}
                for k,r in RANGES.items():
                    v=best[k]+random.gauss(0,spread*(r[1]-r[0])*0.15); p[k]=round(min(r[1],max(r[0],v)),3)
            if p['openHz']<p['shutHz']*1.3: p['openHz']=round(p['shutHz']*1.3,1)
            cands.append(p)
        with ThreadPoolExecutor(10) as ex: res=list(ex.map(lambda ip: run(ip[1],f'{seed}_{ip[0]}'),enumerate(cands)))
        res.sort(key=lambda r:r[0])
        for s,d,p,F in res[:5]: print(round(s,3),d,json.dumps(p))
