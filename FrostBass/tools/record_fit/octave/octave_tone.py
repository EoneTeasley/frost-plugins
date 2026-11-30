import soundfile as sf, numpy as np, csv, sys, glob, os
from scipy.signal import resample_poly
S,T=sys.argv[1:3]; sr=48000; N='~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x,r=sf.read(p); x=x.mean(1) if x.ndim>1 else x; return resample_poly(x,480,441) if r==44100 else x
rd=lambda f:[(float(r['start_time_s']),float(r['end_time_s']),int(r['pitch_midi'])) for r in csv.DictReader(open(f'{N}/whole-song-{f}.csv'))]
sec=rd('secondary'); oth=rd('roots')+rd('main'); hz=lambda k:440*2**((k-69)/12)
def tone(x,f,a,b):
    seg=x[int(a*sr):int(b*sr)]; w=np.hanning(len(seg)); t=np.arange(len(seg))/sr; return np.abs((seg*w*np.exp(-2j*np.pi*f*t)).sum())/w.sum()+1e-12
use=[(a,b,k) for a,b,k in sec if b-a>=0.12 and not any(oa<min(b,a+0.17) and ob>a+0.03 and (k-ok in (0,12,19,24) or ok-k in (12,19,24)) for oa,ob,ok in oth)]
def h(x,n): return np.median([20*np.log10(tone(x,n*hz(k),a+0.03,min(b,a+0.17))/tone(x,hz(k),a+0.03,min(b,a+0.17))) for a,b,k in use])
st=mono(f'{T}/stems/bass.wav'); bo=st+mono(f'{T}/stems/other.wav')[:len(st)]
print(f'{len(use)} octave notes clear of the other parts (nothing of theirs on its pitch, an octave or twelfth above or below)')
print(f'{"":34s} 2nd harm  3rd harm  (each against the note\'s own pitch, dB, median)')
for lab,x in [('record, bass stem',st),('record, bass + other',bo)]+[(os.path.basename(p)[:-4],mono(p)) for p in sorted(glob.glob(f'{S}/*.wav'))]:
    print(f'{lab:34s} {h(x,2):+8.1f}  {h(x,3):+8.1f}')
