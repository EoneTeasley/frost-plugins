import fit, json, sys, subprocess, soundfile as sf, os
fit.T0,fit.T1=96.0,180.0
import numpy as np, csv
rows=list(csv.DictReader(open(f'{fit.N}/whole-song-roots.csv'))); st=np.array([float(r['start_time_s']) for r in rows])
fit.iso=[t for i,t in enumerate(st[:-1]) if st[i+1]-t>0.4 and fit.T0+0.5<t<fit.T1-0.5]
fit.R=fit.feats(fit.rec)
def go(p,tag):
    out=f'{fit.S}/c/{tag}.wav'; subprocess.run([f'{fit.S}/fitrender',fit.N,out,'180']+[f'{k}={v}' for k,v in p.items()],check=True)
    x,_=sf.read(out); F=fit.feats(x); s,d=fit.score(F); os.remove(out); return s,d,F
for name,p in [('current',{}),('fitted',json.load(open(sys.argv[1] if len(sys.argv)>1 else 'best_full.json')))]:
    s,d,F=go(p,'ho_'+name); print(f'second half of the song (96-180 s, not fitted on): {name} score {s:.2f} {d}')
    print('   env',np.round(F['env'],1),'record',np.round(fit.R['env'],1),' centroid',np.round(F['cen']),'record',np.round(fit.R['cen']))
