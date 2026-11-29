import sys; sys.path.insert(0,'.')
from fitlp import *
import soundfile as sf, json
EMD='/tmp/rep/'; LAT=int(0.014*SR)
def parts_em(name):
    x,sr=sf.read(EMD+name+'.wav'); m=x if x.ndim==1 else x.mean(1)
    meta=json.load(open(HW+name+'.json')); pos=0; out=[]
    for p in meta:
        n=int(p['seconds']*SR); out.append((p['settings'],p['events'],m[pos:pos+n])); pos+=n+int(0.1*SR)
    return out
st,ev,a=parts_em('F_waves')[0]; seg=a[int(0.2*SR):int(0.6*SR)]; w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
A1e=sp[(f>65.4*0.9)&(f<65.4*1.1)].max()
def resp_em(seg, note=36, fmax=14000):
    F=440*2**((note-69)/12); w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
    FR=[];H=[]
    for h in range(1,400):
        fh=h*F
        if fh>fmax: break
        m=(f>fh-F*0.3)&(f<fh+F*0.3); FR.append(fh); H.append(20*np.log10(sp[m].max()/(A1e/h)+1e-12))
    return np.array(FR),np.array(H)
OCT=[65,130,260,520,1040,2080,4160,8320,12500]
def octbands(FR,H):
    return np.array([np.mean(H[(FR>=lo)&(FR<hi)]) if ((FR>=lo)&(FR<hi)).any() else np.nan for lo,hi in zip(OCT[:-1],OCT[1:])])
