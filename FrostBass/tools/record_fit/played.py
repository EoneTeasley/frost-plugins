# What makes the record's bass sound PLAYED: measured per note on a file against the roots' note list.
#   played.py <file.wav|flac> [label]   prints: attack pitch (cents vs the note's own steady pitch, 5-60 ms),
#   note-to-note level spread (dB, same key), attack brightness spread, onset spread against the note list (ms),
#   and the attack's noise (energy 2-6 kHz in the first 15 ms against 15-60 ms).
import soundfile as sf, numpy as np, csv, sys, os
from scipy.signal import butter, sosfiltfilt, hilbert, resample_poly
N=os.path.expanduser('~/RiderProjects/FrostBass/reference/notes')
x,sr=sf.read(sys.argv[1]); x=x.mean(axis=1) if x.ndim>1 else x
if sr!=48000: x=resample_poly(x,48000,sr); sr=48000
rows=list(csv.DictReader(open(f'{N}/whole-song-roots.csv')))
notes=[(float(r['start_time_s']),float(r['end_time_s']),int(r['pitch_midi'])) for r in rows]
hz=lambda k:440*2**((k-69)/12)
def onset(t):   # the real strike near the listed time: where 80 Hz-2 kHz energy (2 ms smoothed) first passes half its peak within -40..+60 ms
    a=int((t-0.04)*sr); b=int((t+0.06)*sr); sos=butter(2,[80,2000],"band",fs=sr,output="sos")
    e=np.convolve(sosfiltfilt(sos,x[a-2000:b+2000])**2,np.ones(96)/96,"same")[2000:-2000]
    return (a+int(np.argmax(e>0.5*e.max())))/sr
res=dict(cents=[],lvl={},cen={},onset=[],noise=[])
for i,(t0,t1,k) in enumerate(notes):
    if t0<6 or t0>min(186,len(x)/sr-0.6): continue
    prev_end=notes[i-1][1] if i else 0
    if t0-prev_end<0.15: continue
    t=onset(t0); res['onset'].append((t-t0)*1000)
    f0=hz(k); seg=x[int(t*sr):int((t+0.36)*sr)]
    if len(seg)<int(0.3*sr): continue
    track=[]
    for h in (2,3,4,5):
        fc=f0*h; sos=butter(2,[fc*0.94,fc*1.06],'band',fs=sr,output='sos')
        z=hilbert(sosfiltfilt(sos,seg)); ph=np.unwrap(np.angle(z)); f=np.diff(ph)*sr/(2*np.pi)
        f=np.convolve(f,np.ones(240)/240,'same')/h; amp=np.abs(z)[1:]
        track.append((f,amp))
    def at(w0,w1):
        a=int(w0*sr); b=int(w1*sr); num=sum((f[a:b]*amp[a:b]).sum() for f,amp in track); den=sum(amp[a:b].sum() for f,amp in track); return num/den
    steady=at(0.15,0.3); early=at(0.008,0.04)
    res['cents'].append(1200*np.log2(early/steady))
    a=seg[:int(0.1*sr)]; L=10*np.log10((a**2).mean()+1e-20); res["lvl"].setdefault(k,[]).append((t,L))
    F=np.abs(np.fft.rfft(a*np.hanning(len(a))))**2; fr=np.fft.rfftfreq(len(a),1/sr); m=(fr>40)&(fr<3000)
    res["cen"].setdefault(k,[]).append((t,np.log2((F[m]*fr[m]).sum()/F[m].sum())*12))
    sos=butter(2,[2000,6000],'band',fs=sr,output='sos'); y=sosfiltfilt(sos,x[int((t-0.005)*sr):int((t+0.06)*sr)])
    n0=(y[:int(0.02*sr)]**2).mean(); n1=(y[int(0.02*sr):]**2).mean(); res['noise'].append(10*np.log10(n0/(n1+1e-20)+1e-20))
    for nm,(lo,hi) in (("rise_lo",(250,1000)),("rise_hi",(1000,2500))):   # the quack: the band's level 40-100 ms after the strike against 0-15 ms
        sos=butter(2,[lo,hi],"band",fs=sr,output="sos"); y=sosfiltfilt(sos,x[int((t-0.01)*sr):int((t+0.11)*sr)]); o=int(0.01*sr)
        res.setdefault(nm,[]).append(10*np.log10((y[o+int(0.04*sr):o+int(0.1*sr)]**2).mean()/((y[o:o+int(0.015*sr)]**2).mean()+1e-20)+1e-20))
def sd(d):   # note to note: consecutive strikes of the same key under 3 s apart (a section's overall level is not counted)
    diffs=[b-a for v in d.values() for (ta,a),(tb,b) in zip(v,v[1:]) if tb-ta<3]
    return np.std(diffs)/np.sqrt(2)
c=np.array(res['cents']); o=np.array(res['onset'])
print(f"{sys.argv[2] if len(sys.argv)>2 else sys.argv[1]}: {len(c)} notes | attack pitch {np.median(c):+.1f} cents (IQR {np.percentile(c,25):+.1f}..{np.percentile(c,75):+.1f}) | "
      f"level spread {sd(res['lvl']):.2f} dB | brightness spread {sd(res['cen']):.2f} st | onset spread {np.std(o):.1f} ms (median {np.median(o):+.1f}) | "
      f"attack noise 2-6k first 15ms vs after {np.median(res['noise']):+.1f} dB | quack rise 250-1k {np.median(res['rise_lo']):+.1f} dB, 1-2.5k {np.median(res['rise_hi']):+.1f} dB")
