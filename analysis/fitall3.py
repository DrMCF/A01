import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fmodel as M, fffit2 as F
from scipy.optimize import minimize
def fit_step(t, hb, x0):
    m = hb > hb.max() - 60
    def err(p):
        fc, q = np.exp(p[0]), np.exp(p[1])
        if fc > 23000 or q > 40 or q < 0.1: return 1e6
        L = abs(p[2]) if t < 2 else 0.0
        d = F.model3(t, fc, q, L)[m] - hb[m]; return float(np.mean(d * d))
    r = minimize(err, x0, method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 5000})
    return np.sqrt(r.fun), r.x
for run in sys.argv[1:]:
    t = int(run[4]) - 1; r = int(run[-3:]); hw = F.Z[run + '_hw']; o2 = np.load(f'/tmp/fit2_{run}.npy'); out = []; prev = None
    for k in range(2, 128):
        hb = F.bands_db(hw[k]); _, fc0, q0, L0, _ = o2[k - 2]
        L0 = abs(L0) if t == 0 else 1.2e-4 * fc0
        starts = [[np.log(fc0), np.log(q0), L0]] + ([prev] if prev is not None else [])
        best = None
        for s in starts:
            e, x = fit_step(t, hb, np.array(s if t < 2 else s[:2], float))
            if best is None or e < best[0]: best = (e, x)
        x = best[1]; prev = [x[0], x[1], abs(x[2]) if t < 2 else 0.0]
        out.append([k, np.exp(x[0]), np.exp(x[1]), prev[2], best[0]])
    np.save(f'/tmp/fit3_{run}.npy', np.array(out)); print(run, 'mean err', round(np.mean([o[4] for o in out]), 2), flush=True)
