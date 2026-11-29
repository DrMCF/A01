import sys; sys.path.insert(0,'.')
from cmp2 import *
from scipy.optimize import least_squares
# reference saw amplitude at C2 (F_waves: wave 0, note 36 is part 0)
st,ev,a=parts('F_waves',HW)[0]
seg=a[int(0.2*SR):int(0.6*SR)]; w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
TUNE=2**(9/1200)
def F0(n): return 440*2**((n-69)/12)*TUNE
A1=sp[(f>F0(36)*0.9)&(f<F0(36)*1.1)].max()
def response(seg, note=36, fmax=14000):
    F=F0(note); w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
    FR=[];H=[]
    for h in range(1,400):
        fh=h*F
        if fh>fmax: break
        m=(f>fh-F*0.3)&(f<fh+F*0.3); FR.append(fh); H.append(20*np.log10(sp[m].max()/(A1/h)+1e-12))
    return np.array(FR),np.array(H)
def fit_fc(FR,H,kind='lp',q=None):
    ok=H>-60
    if ok.sum()<3: return None
    def mdl(p):
        fc=np.exp(p[0]); qq=q if q else np.exp(p[1]); s=1j*FR[ok]/fc
        h={'lp':1,'bp':s,'hp':s*s}[kind]/(s*s+s/qq+1); return 20*np.log10(np.abs(h)+1e-12)-H[ok]
    best=min((least_squares(mdl,[np.log(f0),np.log(1.0)]) for f0 in [100,300,1000,3000,8000]), key=lambda z:z.cost)
    return np.exp(best.x[0]), (q if q else np.exp(best.x[1])), np.sqrt(np.mean(best.fun**2))
