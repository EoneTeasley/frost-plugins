# The intro (no singing): the real song / the song with Soft on bass / the record's bass alone / Soft's three parts alone /
# Soft's octave line alone. Our bass replaces the record's split-out bass at the same LOUDNESS; "other" high-passed at
# 110 Hz in the swap (it carries some of the record's bass); a limiter to the song's own ceiling; every clip brought to the
# song's loudness; spoken labels; offline, nothing played.
import soundfile as sf, numpy as np, pyloudnorm as pyln, subprocess, tempfile, sys
from scipy.signal import resample_poly, butter, sosfiltfilt
S,T,out=sys.argv[1:4]; sr=48000; a,b=int(3.0*sr),int(29.2*sr); W=tempfile.mkdtemp(); M=pyln.Meter(sr)
def st(p):
    x,r=sf.read(p); x=x if x.ndim>1 else np.stack([x,x],1)
    return resample_poly(x,480,441,axis=0) if r==44100 else x
song=st(f'{T}/song.wav'); stem={k:st(f'{T}/stems/{k}.wav') for k in ('drums','vocals','other','bass')}
parts={p:st(f'{S}/proj-{p}.wav') for p in ('roots','secondary','main')}; L=min(len(song),*map(len,parts.values()))
song=song[:L]; stem={k:v[:L] for k,v in stem.items()}; parts={k:v[:L] for k,v in parts.items()}; ours=sum(parts.values())
win=lambda x:x[a:b]
g=10**((M.integrated_loudness(win(stem['bass']))-M.integrated_loudness(win(ours)))/20); print(f'Soft gain by loudness {20*np.log10(g):+.1f} dB')
other=sosfiltfilt(butter(2,110,'high',fs=sr,output='sos'),stem['other'],axis=0); ceil=np.abs(win(song)).max()
def limit(x):
    env=np.abs(x).max(1); gain=np.ones(len(x)); gc=1.0; at=np.exp(-1/(0.001*sr)); rl=np.exp(-1/(0.08*sr))
    for i,e in enumerate(env):
        t=min(1.0,ceil/e) if e>0 else 1.0
        gc=at*gc+(1-at)*t if t<gc else rl*gc+(1-rl)*t; gain[i]=gc
    return np.clip(x*gain[:,None],-ceil,ceil), 20*np.log10(gain.min())
swap,worst=limit(win(stem['drums']+stem['vocals']+other+g*ours)); print(f'swap limiter at most {worst:.1f} dB')
ours2=parts['roots']+parts['main']+10**(-12/20)*parts['secondary']   # the octave line 12 dB down: the record's octave notes sit 12 dB under their root
g2=10**((M.integrated_loudness(win(stem['bass']))-M.integrated_loudness(win(ours2)))/20)
swap2,worst2=limit(win(stem['drums']+stem['vocals']+other+g2*ours2)); print(f'swap 2 limiter at most {worst2:.1f} dB')
clips=[('the real song, the intro, no singing',win(song)),('the same intro, with Soft playing the bass, as it is now',swap),
       ('the same intro, with Soft, the octave line twelve decibels quieter',swap2),
       ('the record\'s bass on its own',win(stem['bass'])),('Soft\'s bass on its own, as it is now',win(ours)),('Soft\'s bass on its own, the octave line quieter',win(ours2))]
target=M.integrated_loudness(clips[0][1]); seq=[]; f=int(0.4*sr)
# the two song clips at the song's loudness; the three bass-only clips at ONE loudness, the loudest that keeps all three under -1 dBFS
room=min(M.integrated_loudness(x)+(-1-20*np.log10(np.abs(x).max())) for _,x in clips[3:]); solo=min(target,room); print(f'bass-only clips at {solo:.1f} LUFS')
for i,(lab,x) in enumerate(clips):
    x=x*10**(((target if i<3 else solo)-M.integrated_loudness(x))/20); x[:int(0.08*sr)]*=np.linspace(0,1,int(0.08*sr))[:,None]; x[-f:]*=np.linspace(1,0,f)[:,None]
    subprocess.run(['say','-o',f'{W}/l{i}.aiff',lab],check=True); l,lr=sf.read(f'{W}/l{i}.aiff'); l=l if l.ndim==1 else l.mean(1)
    l=resample_poly(l,sr,lr); l=l/np.abs(l).max()*10**(-12/20)
    seq+=[np.stack([l,l],1),np.zeros((int(0.5*sr),2)),x,np.zeros((sr,2))]
    print(f'{i+1} {lab}: peak {20*np.log10(np.abs(x).max()):.1f} dBFS, {M.integrated_loudness(x):.1f} LUFS, starts {sum(len(s) for s in seq[:-2])/sr:.1f} s')
y=np.concatenate(seq); pk=np.abs(y).max()
if pk>10**(-1/20): y*=10**(-1/20)/pk
sf.write(out,y,sr,subtype='FLOAT'); print(f'reel {len(y)/sr:.1f} s stereo, peak {20*np.log10(np.abs(y).max()):.1f} dBFS, full scale {(np.abs(y)>=1).sum()}')
