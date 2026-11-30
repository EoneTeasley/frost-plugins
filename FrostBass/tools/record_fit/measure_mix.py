import soundfile as sf, numpy as np, csv, sys
from scipy.signal import resample_poly
import pyloudnorm as pyln
S=sys.argv[1]; N=sys.argv[2]
parts={'roots':'whole-song-roots.csv','sec':'whole-song-secondary.csv','main':'whole-song-main.csv'}
aud={k:sf.read(f'{S}/{k}.wav')[0] for k in parts}
n=min(len(a) for a in aud.values()); sr=48000
mix=sum(a[:n] for a in aud.values())
sf.write(f'{S}/mix.wav',mix,sr,subtype='FLOAT')
def stats(name,x):
    pk=np.abs(x).max(); tp=np.abs(resample_poly(x,4,1,axis=0)).max()
    rms=np.sqrt((x**2).mean()); lufs=pyln.Meter(sr).integrated_loudness(x)
    clip=int((np.abs(x)>=1.0).sum()); dc=x.mean(axis=0)
    print(f'{name:6s} peak {20*np.log10(pk):6.1f} dBFS  true-peak {20*np.log10(tp):6.1f} dBTP  rms {20*np.log10(rms):6.1f}  {lufs:6.1f} LUFS  crest {20*np.log10(pk/rms):5.1f} dB  samples>=0dB {clip}  DC {np.abs(dc).max():.1e}  NaN {int(np.isnan(x).sum())}')
for k,a in aud.items(): stats(k,a[:n])
stats('mix',mix)
# timing: for each note start, find envelope onset (first sample after start-20ms where abs exceeds 25% of the local 60 ms peak)
def onsets(x,times,shift=0.0):
    m=np.abs(x).max(axis=1) if x.ndim>1 else np.abs(x)
    d=[]
    for t in times:
        t=t+shift; a=int((t-0.03)*sr); b=int((t+0.06)*sr)
        if a<0 or b>len(m): continue
        seg=m[a:b]; pre=m[max(0,a-int(0.05*sr)):a]
        thr=0.5*seg.max()
        idx=np.argmax(seg>thr)
        d.append((a+idx)/sr-t)
    return np.array(d)
for k,fn in parts.items():
    rows=list(csv.DictReader(open(f'{N}/{fn}')))
    t=np.array([float(r['start_time_s']) for r in rows])
    # isolated strikes only: previous note ended >=80 ms before
    e=np.array([float(r['end_time_s']) for r in rows])
    iso=t[1:][(t[1:]-e[:-1])>=0.08]
    d=onsets(aud[k],iso)*1000
    dc=onsets(aud[k],iso,shift=0.030)*1000  # control: notes read 30 ms late must show about -30 ms
    print(f'{k:6s} {len(iso)} isolated strikes: onset after note time median {np.median(d):5.1f} ms, 90% within {np.percentile(np.abs(d-np.median(d)),90):4.1f} ms of it; control (+30 ms) median {np.median(dc):5.1f} ms')
# clicks: biggest sample-to-sample jump relative to peak, and its time
for k,a in list(aud.items())+[('mix',mix)]:
    x=a[:n].max(axis=1) if a.ndim>1 else a[:n]
    j=np.abs(np.diff(x)); i=int(j.argmax())
    print(f'{k:6s} largest one-sample step {j[i]:.3f} ({20*np.log10(j[i]/np.abs(x).max()):.1f} dB of peak) at {i/sr:.3f} s; 99.99th pct {np.percentile(j,99.99):.3f}')
