# The octave line in the intro: at each octave note, how strong its own pitch (and its 2nd harmonic) is against the root
# note sounding under it (the roots' pitch), in the record's split-out bass and in Soft's three parts. Offline.
import soundfile as sf, numpy as np, csv, sys
from scipy.signal import resample_poly
S,T=sys.argv[1:3]; sr=48000; N='~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x,r=sf.read(p); x=x.mean(1) if x.ndim>1 else x; return resample_poly(x,480,441) if r==44100 else x
rec=mono(f'{T}/stems/bass.wav'); ours=sum(mono(f'{S}/proj-{p}.wav')[:len(rec)] for p in ('roots','secondary','main'))
rd=lambda f:[(float(r['start_time_s']),float(r['end_time_s']),int(r['pitch_midi']),int(r['velocity'])) for r in csv.DictReader(open(f'{N}/whole-song-{f}.csv'))]
roots=rd('roots'); sec=rd('secondary'); hz=lambda k:440*2**((k-69)/12)
def tone(x,f,a,b):
    seg=x[int(a*sr):int(b*sr)]; n=len(seg); w=np.hanning(n); t=np.arange(n)/sr
    return np.abs((seg*w*np.exp(-2j*np.pi*f*t)).sum())/w.sum()
rows=[]
for a,b,k,v in sec:
    if a<5.9 or a>29.2 or b-a<0.12: continue
    before=[r for r in roots if r[1]<=a+0.02 and r[1]>a-0.1]    # the root note that just ended
    if not before: continue
    ra,rb,rk,_=before[-1]
    if k-rk not in (12,24): continue
    d=[20*np.log10(tone(x,hz(k),a+0.03,min(b,a+0.17))/tone(x,hz(rk),ra+0.03,min(rb,ra+0.17))) for x in (rec,ours)]
    h=[20*np.log10(tone(x,2*hz(k),a+0.03,min(b,a+0.17))/tone(x,hz(k),a+0.03,min(b,a+0.17))) for x in (rec,ours)]
    rows.append((a,k,rk,*d,*h))
r=np.array([x[3:] for x in rows])
print(f'{len(rows)} octave notes right after their root in the intro (5.9-29.2 s)')
print(f'octave pitch against the root pitch just before, dB: record median {np.median(r[:,0]):+.1f} (IQR {np.percentile(r[:,0],25):+.1f}..{np.percentile(r[:,0],75):+.1f}), Soft {np.median(r[:,1]):+.1f} (IQR {np.percentile(r[:,1],25):+.1f}..{np.percentile(r[:,1],75):+.1f})')
print(f'octave note\'s 2nd harmonic against its own pitch, dB: record {np.median(r[:,2]):+.1f}, Soft {np.median(r[:,3]):+.1f}')
for x in rows[:8]: print('  %.2f s key %d over %d: record %+.1f, Soft %+.1f'%x[:5])
