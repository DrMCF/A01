import sys; sys.path.insert(0,'.')
from load import *
from scipy.optimize import least_squares
s,ev,a=parts('wave_saw')[0]
seg=a[int(0.4*SR):int(1.5*SR)]; w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
F3=130.81*2**(9/1200); A1=sp[(f>F3*0.9)&(f<F3*1.1)].max()
F=65.406*2**(9/1200)
def response(seg):
    w=np.hanning(len(seg)); sp=np.abs(np.fft.rfft(seg*w))*2/w.sum(); f=np.fft.rfftfreq(len(seg),1/SR)
    FR=[];H=[]
    for h in range(1,230):
        fh=h*F
        if fh>14000: break
        m=(f>fh-F*0.3)&(f<fh+F*0.3); FR.append(fh); H.append(20*np.log10(sp[m].max()/(A1/h)+1e-12))
    return np.array(FR),np.array(H)
def model(kind,fr,fc,q,order):
    x=fr/fc; s=1j*x
    if kind=='lp': h=1/(s*s+s/q+1)
    elif kind=='hp': h=s*s/(s*s+s/q+1)
    else: h=(s/q)/(s*s+s/q+1)
    return 20*np.log10(np.abs(h)**order+1e-12)
def fit(kind, FR, H, order):
    ok=H>-75   # ignore the noise floor
    if ok.sum()<4: return None
    def r(p): return (model(kind,FR[ok],np.exp(p[0]),np.exp(p[1]),order)+p[2]-H[ok])
    best=None
    for fc0 in [100,300,1000,3000,8000]:
        for q0 in [0.5,1,3,10]:
            try: s=least_squares(r,[np.log(fc0),np.log(q0),0],bounds=([np.log(10),np.log(0.1),-30],[np.log(40000),np.log(300),30]))
            except Exception: continue
            if best is None or s.cost<best.cost: best=s
    fc,q,g=np.exp(best.x[0]),np.exp(best.x[1]),best.x[2]
    rms=np.sqrt(np.mean(best.fun**2))
    return fc,q,g,rms
