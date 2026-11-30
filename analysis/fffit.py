"""Fit the unit's filter (fc, Q, LP leak) at every cutoff step of the FF_* captures."""
import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fmodel as M
from scipy.optimize import minimize
Z = np.load('/tmp/ff_v1.npz'); F0 = 65.406 * 2 ** (9 / 1200)
NH = Z['FF_t1_r000_hw'].shape[1]; f = np.arange(1, NH + 1) * F0
RAW = Z['FF_t1_r000_hw'][127] - 20 * np.log10(np.abs(M.resp(0, M.em_fc(0, 127, 0), M.em_q(0, 0), f, 0.022)))
BLEED = np.median([Z[k][0] for k in Z.files if k.endswith('_hw') and (k.startswith('FF_t1') or k.startswith('FF_t2'))], 0)
USE = f < 18000
W = 1.0 / f; W = W / W[USE].sum()
def model_db(t, fc, q, L):
    a = 10 ** (RAW / 20) * np.abs(M.resp(t, fc, q, f, L))
    return 10 * np.log10(a * a + 10 ** (BLEED / 10))
def fit(t, hw, x0):
    m = USE & (hw > hw.max() - 70)
    def err(p):
        fc = np.exp(p[0]); q = np.exp(p[1]); L = max(0.0, p[2]) if t == 0 else 0.0
        d = model_db(t, fc, q, L)[m] - hw[m]; return float(np.sum(W[m] * d * d) / W[m].sum())
    r = minimize(err, x0, method='Nelder-Mead', options={'xatol': 1e-4, 'fatol': 1e-5, 'maxiter': 3000})
    return np.exp(r.x[0]), np.exp(r.x[1]), (max(0, r.x[2]) if t == 0 else 0.0), np.sqrt(r.fun), r.x
def fit_run(run, t, r):
    hw = Z[run + '_hw']; out = []; x = None
    for k in range(1, 128):
        fc0 = M.em_fc(t, k, r); q0 = M.em_q(t, r)
        best = None
        for x0 in ([np.log(fc0), np.log(q0), 0.022], x if x is not None else [np.log(fc0), np.log(q0), 0.022]):
            res = fit(t, hw[k], np.array(x0, float))
            if best is None or res[3] < best[3]: best = res
        x = best[4]; out.append((k,) + best[:4])
    return np.array(out)
if __name__ == '__main__':
    run = sys.argv[1]; t = int(run[4]) - 1; r = int(run[-3:])
    o = fit_run(run, t, r); np.save(f'/tmp/fit_{run}.npy', o)
    for row in o[::int(sys.argv[2]) if len(sys.argv) > 2 else 1]:
        k, fc, q, L, e = row
        print(f'  c{int(k):3d}: fc {fc:8.1f} Hz (em {M.em_fc(t, k, r):8.1f})  Q {q:6.2f} (em {M.em_q(t, r):5.2f})  leak {L:.4f}  rms err {e:.2f} dB')
