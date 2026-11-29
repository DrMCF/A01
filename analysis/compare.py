import sys, json, numpy as np, soundfile as sf
sys.path.insert(0,'.')
import load
from load import SR, db, f0
HW='/mnt/user-data/uploads/Downloads/A01/capture/captures/'; EM='/tmp/rep/'
def parts(name, src):
    x,sr=sf.read(src+name+'.wav'); m=x.mean(1) if x.ndim>1 else x
    meta=json.load(open(HW+name+'.json')); pos=0; out=[]
    for p in meta:
        n=int(p['seconds']*SR); out.append((p['settings'],m[pos:pos+n])); pos+=n+int(0.1*SR)
    return out
LAT={'hw':0.014,'em':0.0}   # hardware MIDI->audio latency
SRC={'hw':HW,'em':EM}
def A1(src):
    st,a=parts('wave_saw',SRC[src])[0]; seg=a[int(0.4*SR):int(1.5*SR)]; w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
    F3=130.81*(2**(9/1200) if src=='hw' else 1); return sp[(f>F3*0.9)&(f<F3*1.1)].max()
def resp(seg, A, F):
    w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
    bands=[65,130,260,520,1000,2000,4000,8000]; out=[]
    for b in bands:
        h=max(1,round(b/F)); fh=h*F; m=(f>fh-F*0.3)&(f<fh+F*0.3); out.append(20*np.log10(sp[m].max()/(A/h)+1e-12))
    return np.array(out)
res={}
a1={k:A1(k) for k in SRC}
print('FILTER (mean |dB difference| over 65 Hz-8 kHz bands, ignoring levels below -50 dB):')
for ft in (1,2,3):
    for r in (0,64,127):
        name=f'filter_t{ft}_r{r}'; diffs=[]
        H={k:[resp(a[int(0.25*SR):int(0.6*SR)], a1[k], 65.406*(2**(9/1200) if k=='hw' else 1)) for st,a in parts(name,SRC[k])] for k in SRC}
        for h,e in zip(H['hw'],H['em']):
            m=(h>-50)|(e>-50); diffs.append(np.mean(np.abs(h[m]-e[m])) if m.any() else 0)
        print(f'  type{ft} reso{r:3d}: per cutoff '+' '.join(f'{d:4.1f}' for d in diffs)+f'   mean {np.mean(diffs):.1f} dB')
