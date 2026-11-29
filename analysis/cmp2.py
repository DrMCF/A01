import sys, json, numpy as np, soundfile as sf
SR=48000
HW='/mnt/user-data/uploads/Downloads/A01/capture/captures/'; EM='/tmp/rep/'
def parts(name, src):
    x,sr=sf.read(src+name+'.wav'); m=x.mean(1) if x.ndim>1 else x
    meta=json.load(open(HW+name+'.json')); pos=0; out=[]
    for p in meta:
        n=int(p['seconds']*SR); out.append((p['settings'],p['events'],m[pos:pos+n])); pos+=n+int(0.1*SR)
    return out
def db(x): return 20*np.log10(np.sqrt(np.mean(x**2))+1e-12)
def bands(seg, edges=(0,250,500,1000,2000,4000,8000,16000,24000)):
    sp=np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/SR)
    tot=sp.sum()+1e-20
    return np.array([10*np.log10(sp[(f>=a)&(f<b)].sum()/tot+1e-12) for a,b in zip(edges[:-1],edges[1:])])
def centroid(seg):
    sp=np.abs(np.fft.rfft(seg*np.hanning(len(seg))))**2; f=np.fft.rfftfreq(len(seg),1/SR); return (sp*f).sum()/(sp.sum()+1e-20)
