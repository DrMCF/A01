"""Band-power fit of the unit's filter at every cutoff step (1/3-octave bands, 100 Hz - 18 kHz)."""
import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fmodel as M
from scipy.optimize import minimize
Z = np.load('/tmp/ff_v1.npz'); F0 = 65.406 * 2 ** (9 / 1200)
NH = Z['FF_t1_r000_hw'].shape[1]; f = np.arange(1, NH + 1) * F0
RAW = Z['FF_t1_r000_hw'][127] - 20 * np.log10(np.abs(M.resp(0, M.em_fc(0, 127, 0), M.em_q(0, 0), f, 0.022)))
RAWs = np.convolve(RAW + 20 * np.log10(np.arange(1, NH + 1)), np.ones(9) / 9, 'same') - 20 * np.log10(np.arange(1, NH + 1))   # smoothed raw saw
RAWs[:5] = RAW[:5]; RAWs[-5:] = RAW[-5:]
E = 100 * 2 ** (np.arange(0, 23) / 3); E = E[E < 18500]
BI = [np.where((f >= lo) & (f < hi))[0] for lo, hi in zip(E[:-1], E[1:])]
BI = [b for b in BI if len(b)]
def bands_db(level_db):
    p = 10 ** (np.asarray(level_db) / 10); return np.array([10 * np.log10(p[b].sum()) for b in BI])
def lp1(fl):
    if not fl: return 1.0
    w = 2 * np.pi * f / M.FS; g = np.tan(np.pi * fl / M.FS); z = np.exp(-1j * w); return g * (1 + z) / ((1 + g) + (g - 1) * z)
def chain(t, fc, q, L, fl=None):
    w = 2 * np.pi * f / M.FS; pre = np.exp(-1j * w) * (1 + 2 * M.PRE - 2 * M.PRE * np.cos(w))
    g = np.tan(np.pi * min(fc, 0.45 * M.FS) / (M.OS * M.FS)); k = 1 / q; z1 = np.exp(-1j * w / M.OS)
    D = (1 + g * k + g * g) + (2 * g * g - 2) * z1 + (1 - g * k + g * g) * z1 * z1
    lp = g * g * (1 + z1) ** 2 / D; bp = g * (1 - z1 * z1) / D; hp = (1 - z1) ** 2 / D
    y = (lp - L * lp1(fl) * hp) if t == 0 else (bp if t == 1 else hp)
    return pre * M.sincd(f) ** 3 * y
def model_bands(t, fc, q, L, fl=None):
    return bands_db(RAWs + 20 * np.log10(np.abs(chain(t, fc, q, L, fl)) + 1e-15))
def fit(t, hwb, x0, fl=None, fixq=None):
    m = hwb > hwb.max() - 60
    def err(p):
        q = fixq if fixq else np.exp(p[1]); L = p[2] if t == 0 else 0.0
        d = model_bands(t, np.exp(p[0]), q, L, fl)[m] - hwb[m]; return float(np.mean(d * d))
    r = minimize(err, x0, method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 6000})
    return np.sqrt(r.fun), r.x


def chain2(fc, q, A, B):
    """LP output with band-pass (A) and high-pass (B) admixture"""
    w = 2 * np.pi * f / M.FS; pre = np.exp(-1j * w) * (1 + 2 * M.PRE - 2 * M.PRE * np.cos(w))
    g = np.tan(np.pi * min(fc, 0.45 * M.FS) / (M.OS * M.FS)); k = 1 / q; z1 = np.exp(-1j * w / M.OS)
    D = (1 + g * k + g * g) + (2 * g * g - 2) * z1 + (1 - g * k + g * g) * z1 * z1
    lp = g * g * (1 + z1) ** 2 / D; bp = g * (1 - z1 * z1) / D; hp = (1 - z1) ** 2 / D
    return pre * M.sincd(f) ** 3 * (lp + A * bp + B * hp)
def model2(fc, q, A, B): return bands_db(RAWs + 20 * np.log10(np.abs(chain2(fc, q, A, B)) + 1e-15))
def fit2(hwb, x0, fixAB=None):
    m = hwb > hwb.max() - 60
    def err(p):
        A, B = (p[2], p[3]) if fixAB is None else fixAB
        if np.exp(p[1]) > 40 or np.exp(p[0]) > 30000: return 1e6
        d = model2(np.exp(p[0]), np.exp(p[1]), A, B)[m] - hwb[m]; return float(np.mean(d * d))
    r = minimize(err, x0, method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 8000})
    return np.sqrt(r.fun), r.x
def fit2_multi(hwb, fc0, q0=0.9, fixAB=None):
    best = None
    for s in ([1, -1] if fixAB is None else [1]):
        for x0 in ([np.log(fc0), np.log(q0), 0.2 * s, -0.03], [np.log(fc0 * 0.7), np.log(q0), 0.4 * s, -0.02], [np.log(fc0), np.log(q0 * 1.2), 0.05 * s, 0.03]):
            x0 = x0[:2] if fixAB is not None else x0
            e, x = fit2(hwb, np.array(x0, float), fixAB)
            if best is None or e < best[0]: best = (e, x)
    return best


def chain3(t, fc, q, L):
    """BP + L*HP (t=1) or HP + L*BP (t=2)"""
    w = 2 * np.pi * f / M.FS; pre = np.exp(-1j * w) * (1 + 2 * M.PRE - 2 * M.PRE * np.cos(w))
    g = np.tan(np.pi * min(fc, 0.45 * M.FS) / (M.OS * M.FS)); k = 1 / q; z1 = np.exp(-1j * w / M.OS)
    D = (1 + g * k + g * g) + (2 * g * g - 2) * z1 + (1 - g * k + g * g) * z1 * z1
    lp = g * g * (1 + z1) ** 2 / D; bp = g * (1 - z1 * z1) / D; hp = (1 - z1) ** 2 / D
    y = lp - L * hp if t == 0 else (bp + L * hp if t == 1 else hp + L * bp)
    return pre * M.sincd(f) ** 3 * y
def model3(t, fc, q, L): return bands_db(RAWs + 20 * np.log10(np.abs(chain3(t, fc, q, L)) + 1e-15))
