import fit, json, subprocess, soundfile as sf, numpy as np
p=json.load(open('best_full.json')); out=f'{fit.S}/c/bf.wav'; subprocess.run([f'{fit.S}/fitrender',fit.N,out,'180']+[f'{k}={v}' for k,v in p.items()],check=True)
x,_=sf.read(out); F=fit.feats(x); print('band (Hz)  record  fitted  diff')
for lo,hi,r,f in zip(fit.edges[:-1],fit.edges[1:],fit.R['bands'],F['bands']): print(f'{lo:5d}-{hi:<5d} {r:6.1f} {f:6.1f} {f-r:+5.1f}')
print('env',np.round(F['env'],1),'record',np.round(fit.R['env'],1)); print('centroid',np.round(F['cen']),'record',np.round(fit.R['cen'])); print('250-4k centre',np.round(F['hic']),'record',np.round(fit.R['hic']))
