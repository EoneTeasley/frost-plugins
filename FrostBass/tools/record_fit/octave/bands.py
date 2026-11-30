# energy per octave band in verse 1 (29.2-52.7 s), dB of the total 28-880 Hz: the record's stems against our versions
import soundfile as sf, numpy as np, sys
from scipy.signal import resample_poly
T=sys.argv[1]; sr=48000; a,b=int(29.2*sr),int(52.7*sr)
def mono(p):
    x,r=sf.read(p); x=x.mean(1) if x.ndim>1 else x; return (resample_poly(x,480,441) if r==44100 else x)[a:b]
def bands(x):
    X=np.abs(np.fft.rfft(x*np.hanning(len(x))))**2; f=np.fft.rfftfreq(len(x),1/sr); e=[X[(f>=lo)&(f<2*lo)].sum() for lo in (27.5,55,110,220,440)]
    return 10*np.log10(np.array(e)/sum(e))
print('%-34s'%'' + ''.join('%9s'%s for s in ('28-55','55-110','110-220','220-440','440-880')))
srcs=[('record bass stem',mono(f'{T}/stems/bass.wav')),('record bass+other',mono(f'{T}/stems/bass.wav')+mono(f'{T}/stems/other.wav'))]
for lab,spec in [(l,s) for l,s in zip(sys.argv[2::2],sys.argv[3::2])]:
    d,o,m=spec.split(':'); x=sum(mono(f'{d}/proj-{p}.wav')*10**(float(g)/20) for p,g in (('roots',0),('secondary',o),('main',m))); srcs.append((lab,x))
for lab,x in srcs: print('%-34s'%lab+''.join('%+9.1f'%v for v in bands(x)))
