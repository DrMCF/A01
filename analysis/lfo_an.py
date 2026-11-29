import sys; sys.path.insert(0,'.')
from cmp2 import *
from load import f0
LAT=int(0.014*SR); TUNE=2**(9/1200)
def track(a, Fn, hop=0.004, win=0.03):
    n=int(win*SR); h=int(hop*SR)
    pt=np.array([f0(a[i:i+n],Fn/3,Fn*3) if db(a[i:i+n])>-60 else np.nan for i in range(0,len(a)-n,h)])
    return 12*np.log2(pt/Fn), hop
def rate_depth(a,Fn):
    s,hop=track(a,Fn); s=s[~np.isnan(s)]
    if len(s)<10: return 0,0
    sp=np.abs(np.fft.rfft((s-s.mean())*np.hanning(len(s)),32*len(s))); fq=np.fft.rfftfreq(32*len(s),hop); m=fq>0.03
    return fq[m][np.argmax(sp[m])], (np.percentile(s,97)-np.percentile(s,3))/2
