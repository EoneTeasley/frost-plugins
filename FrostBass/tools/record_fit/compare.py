# Third-octave shape of three-part mixes against the record, each level-matched at 40-250 Hz, over 5.9-180 s.
#   compare.py <dir> name...   (reads <dir>/<name>-roots|sec|main.wav). Under 250 Hz it is read against the bass split out
#   of the record (reference/record-bass-stem.flac: the split is good down there); above, against the record with its
#   other instruments (record-bass-plus-other.flac), since the split is known to lose the bass's 250 Hz-2.5 kHz strike.
import soundfile as sf, numpy as np, sys, os
from scipy.signal import stft, resample_poly
B=os.path.expanduser('~/RiderProjects/FrostBass/reference'); sr=48000; T0,T1=5.9,180
edges=[30,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500]
def mono(p):
    x,r=sf.read(p); x=x.mean(axis=1) if x.ndim>1 else x
    return resample_poly(x,sr,r) if r!=sr else x
def bands(x):
    x=x[int(T0*sr):int(T1*sr)]; f,t,Z=stft(x,sr,nperseg=8192); P=(np.abs(Z)**2).mean(axis=1); ref=P[(f>=40)&(f<250)].sum()
    return np.array([10*np.log10(P[(f>=lo)&(f<hi)].sum()/ref+1e-20) for lo,hi in zip(edges[:-1],edges[1:])])
stem=bands(mono(f'{B}/record-bass-stem.flac')); full=bands(mono(f'{B}/record-bass-plus-other.flac'))
ref=np.where(np.array(edges[1:])<=250,stem,full)
mixes={n:bands(sum(mono(f'{sys.argv[1]}/{n}-{p}.wav')[:int(T1*sr)] for p in ['roots','sec','main'])) for n in sys.argv[2:]}
print('band (Hz)     record '+' '.join(f'{n:>12s}' for n in mixes))
for i,(lo,hi) in enumerate(zip(edges[:-1],edges[1:])): print(f'{lo:5d}-{hi:<5d} {ref[i]:6.1f}   '+' '.join(f'{m[i]-ref[i]:+12.1f}' for m in mixes.values()))
for n,m in mixes.items(): lo=np.array(edges[1:])<=63; print(f'{n}: under 63 Hz {np.mean(m[lo]-ref[lo]):+.1f} dB, 63-250 {np.mean((m-ref)[(np.array(edges[1:])>63)&(np.array(edges[1:])<=250)]):+.1f}, 250-2.5k {np.mean((m-ref)[np.array(edges[1:])>250]):+.1f}')
