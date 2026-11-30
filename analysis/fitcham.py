import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fffit2 as F, topo as T
from scipy.optimize import minimize
def resp(t, fc, q, L=0.0, fs=48000.):
    y = T.chamberlin(t, fc, q, fs)
    if t == 0 and L: y = y - L * T.chamberlin(2, fc, q, fs)
    return y
def fitk(t, hb, starts, withL):
    m = hb > hb.max() - 60
    def err(p):
        fc, q = np.exp(p[0]), np.exp(p[1])
        if fc > 15900 or not (0.1 < q < 60): return 1e6
        L = abs(p[2]) if withL else 0.0
        d = T.bands(resp(t, fc, q, L))[m] - hb[m]; return float(np.mean(d * d))
    best = None
    for s in starts:
        r = minimize(err, np.array(s[:3] if withL else s[:2], float), method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 5000})
        if best is None or r.fun < best[0]: best = (r.fun, r.x)
    return np.sqrt(best[0]), best[1]
for run in sys.argv[1:]:
    t = int(run[4]) - 1; hw = F.Z[run + '_hw']; o3 = np.load(f'/tmp/fit3_{run}.npy'); out = []; prev = None
    for k in range(2, 128):
        _, fc0, q0, _, _ = o3[k - 2]; hb = F.bands_db(hw[k])
        starts = [[np.log(min(fc0, 15000)), np.log(min(q0, 30)), 0.02]] + ([prev] if prev is not None else [])
        e0, x0 = fitk(t, hb, starts, False)
        if t == 0:
            e1, x1 = fitk(t, hb, [list(x0) + [0.02], list(x0) + [0.005]], True)
        else: e1, x1 = e0, np.append(x0, 0.0)
        prev = [x0[0], x0[1], 0.02]
        out.append([k, np.exp(x0[0]), np.exp(x0[1]), e0, np.exp(x1[0]), np.exp(x1[1]), abs(x1[2]), e1])
    o = np.array(out); np.save(f'/tmp/fitC_{run}.npy', o)
    print(f'{run}: err {o[:,3].mean():.2f} (with LP leak {o[:,7].mean():.2f})  Q at c8/24/48/72/96/120: ' + ' '.join(f'{o[k-2,2]:.2f}' for k in (8, 24, 48, 72, 96, 120)), flush=True)
