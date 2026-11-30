import soundfile as sf, numpy as np, csv, sys, glob, os
from scipy.signal import resample_poly
D,T=sys.argv[1:3]; sr=48000; N='~/RiderProjects/FrostBass/reference/notes'
def mono(p):
    x,r=sf.read(p); x=x.mean(1) if x.ndim>1 else x; return resample_poly(x,480,441) if r==44100 else x
notes=[(float(r['start_time_s']),float(r['end_time_s']),int(r['pitch_midi'])) for r in csv.DictReader(open(f'{N}/whole-song-roots.csv'))]
use=[n for n in notes if n[1]-n[0]>=0.3]; hz=lambda k:440*2**((k-69)/12)
def tone(x,f,a,b):
    seg=x[int(a*sr):int(b*sr)]; w=np.hanning(len(seg)); t=np.arange(len(seg))/sr; return np.abs((seg*w*np.exp(-2j*np.pi*f*t)).sum())/w.sum()+1e-12
def prof(x): return [np.median([20*np.log10(tone(x,n*hz(k),a+0.03,a+0.3)/tone(x,hz(k),a+0.03,a+0.3)) for a,b,k in use]) for n in (2,3,4)]
print(f'{len(use)} root notes of 0.3 s or more; harmonics 2/3/4 against the written note, dB (median)')
srcs=[('record bass stem',mono(f'{T}/stems/bass.wav'))]+[(os.path.basename(p)[:-4],mono(p)) for p in sorted(glob.glob(f'{D}/*.wav'))]
for lab,x in srcs: print('%-20s %+6.1f %+6.1f %+6.1f'%(lab,*prof(x)))
