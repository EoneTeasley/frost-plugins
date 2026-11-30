"""A listening reel, made offline (never played): spoken label, clip, a gap; every clip and label at one loudness.
   reel.py out.wav label1 clip1.wav [label2 clip2.wav ...]   (labels spoken with macOS `say -o`, to files only)"""
import sys, subprocess, os, numpy as np, soundfile as sf, pyloudnorm as pyln
from scipy.signal import resample_poly
SR=48000; TARGET=-20.0; meter=pyln.Meter(SR)
def load(p):
    x,sr=sf.read(p,always_2d=True)
    if sr!=SR: x=resample_poly(x,SR,sr,axis=0)
    if x.shape[1]==1: x=np.repeat(x,2,1)
    return x[:,:2]
def norm(x):
    l=meter.integrated_loudness(x); return x*10**((TARGET-l)/20), l
out=[]; gap=np.zeros((int(0.6*SR),2)); args=sys.argv[2:]; info=[]
for i in range(0,len(args),2):
    lab,clip=args[i],args[i+1]
    aiff=f'/tmp/reel-label-{os.getpid()}-{i}.aiff'
    subprocess.run(['say','-o',aiff,lab],check=True)
    s,_=norm(load(aiff)); os.remove(aiff)
    c,l=norm(load(clip)); n=int(0.004*SR); ramp=np.linspace(0,1,n)[:,None]; c[:n]*=ramp; c[-n:]*=ramp[::-1]
    out+= [s,gap,c,gap,gap]; info.append((lab,clip,l))
y=np.concatenate(out); pk=np.abs(y).max()
if pk>0.89: y*=0.89/pk
sf.write(sys.argv[1],y,SR,subtype='PCM_24')
print(f'{sys.argv[1]}: {len(y)/SR:.1f} s, {meter.integrated_loudness(y):.1f} LUFS, peak {20*np.log10(np.abs(y).max()):.1f} dBFS')
for lab,clip,l in info: print(f'   {l:6.1f} LUFS before levelling  {lab}')
