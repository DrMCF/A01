import json, numpy as np, soundfile as sf
D='/mnt/user-data/uploads/Downloads/A01/capture/captures/'
SR=48000
def parts(name):
    """yield (settings, events, mono audio) per part"""
    x,sr=sf.read(D+name+'.wav'); assert sr==SR
    m=x.mean(1) if x.ndim>1 else x
    meta=json.load(open(D+name+'.json')); pos=0; out=[]
    for p in meta:
        n=int(p['seconds']*SR); out.append((p['settings'],p['events'],m[pos:pos+n])); pos+=n+int(0.1*SR)
    return out
def f0(seg, lo=20, hi=5000):
    """autocorrelation f0 with parabolic interpolation"""
    seg=seg-seg.mean(); n=len(seg)
    c=np.fft.irfft(np.abs(np.fft.rfft(seg,2*n))**2)[:n]
    a,b=int(SR/hi),int(SR/lo); k=a+np.argmax(c[a:b])
    if 0<k<n-1:
        y0,y1,y2=c[k-1],c[k],c[k+1]; k=k+0.5*(y0-y2)/(y0-2*y1+y2)
    return SR/k
def db(x): return 20*np.log10(np.sqrt(np.mean(x**2))+1e-12)
