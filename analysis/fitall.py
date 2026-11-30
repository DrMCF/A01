import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fmodel as M, fffit2 as F
from scipy.optimize import minimize
def fit_step(t, hb, x0):
    m = hb > hb.max() - 60
    def err(p):
        fc, q = np.exp(p[0]), np.exp(p[1])
        if fc > 23000 or q > 40 or q < 0.1: return 1e6
        L = p[2] if t == 0 else 0.0
        d = F.model_bands(t, fc, q, L)[m] - hb[m]; return float(np.mean(d * d))
    r = minimize(err, x0, method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 4000})
    return np.sqrt(r.fun), r.x
runs = sys.argv[1:]
for run in runs:
    t = int(run[4]) - 1; r = int(run[-3:]); hw = F.Z[run + '_hw']; out = []; prev = None
    for k in range(2, 128):
        hb = F.bands_db(hw[k]); starts = [[np.log(M.em_fc(t, k, r)), np.log(M.em_q(t, r)), 0.03]]
        if prev is not None: starts.append(list(prev))
        best = None
        for s in starts:
            e, x = fit_step(t, hb, np.array(s[:3] if t == 0 else s[:2], float))
            if best is None or e < best[0]: best = (e, x)
        prev = list(best[1]) + ([0.03] if t != 0 else [])
        out.append([k, np.exp(best[1][0]), np.exp(best[1][1]), best[1][2] if t == 0 else 0.0, best[0]])
    np.save(f'/tmp/fit2_{run}.npy', np.array(out)); print(run, 'done, mean err', round(np.mean([o[4] for o in out]), 2), flush=True)
