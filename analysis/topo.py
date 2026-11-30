import sys; sys.path.insert(0, '/home/claude/a01/analysis')
import numpy as np, fmodel as M, fffit2 as F
from scipy.optimize import minimize
f = F.f
def tpt(t, fc, q, fs, os_, pre):
    w = 2 * np.pi * f / M.FS; z1 = np.exp(-1j * 2 * np.pi * f / (fs * os_))
    g = np.tan(np.pi * min(fc, 0.49 * fs * os_) / (fs * os_)); k = 1 / q
    D = (1 + g * k + g * g) + (2 * g * g - 2) * z1 + (1 - g * k + g * g) * z1 * z1
    y = [g * g * (1 + z1) ** 2 / D, g * (1 - z1 * z1) / D, (1 - z1) ** 2 / D][t]
    corr = (np.exp(-1j * w) * (1 + 2 * M.PRE - 2 * M.PRE * np.cos(w)) * M.sincd(f) ** 3) if pre else 1.0
    return y * corr
def chamberlin(t, fc, q, fs):
    # lp += F*bp; hp = x - lp - Q1*bp; bp += F*hp   (F = 2 sin(pi fc/fs), Q1 = 1/q)
    Fc = 2 * np.sin(np.pi * min(fc, fs / 6) / fs); Q1 = 1 / q; z = np.exp(-1j * 2 * np.pi * f / fs); zi = 1 / z
    # state-space solve per frequency: unknowns LP, BP (steady-state phasors), X = 1
    # lp[n] = lp[n-1] + F*bp[n-1];  hp[n] = x[n] - lp[n] - Q1*bp[n-1];  bp[n] = bp[n-1] + F*hp[n]
    # => LP(1 - zi) = F*BP*zi ; HP = 1 - LP - Q1*BP*zi ; BP(1 - zi) = F*HP
    LPc = F_ = None
    a = (1 - zi); LP_over_BP = Fc * zi / a
    # BP*a = F*(1 - LP - Q1*BP*zi) -> BP*(a + F*LP_over_BP + F*Q1*zi) = F
    BP = Fc / (a + Fc * LP_over_BP + Fc * Q1 * zi); LP = LP_over_BP * BP; HP = 1 - LP - Q1 * BP * zi
    return [LP, BP, HP][t]
def bands(resp): return F.bands_db(F.RAWs + 20 * np.log10(np.abs(resp) + 1e-15))
def fitk(t, hb, fn, x0):
    m = hb > hb.max() - 60
    def err(p):
        fc, q = np.exp(p[0]), np.exp(p[1])
        if fc > 23000 or not (0.1 < q < 40): return 1e6
        d = bands(fn(t, fc, q))[m] - hb[m]; return float(np.mean(d * d))
    best = None
    for s in x0:
        r = minimize(err, s, method='Nelder-Mead', options={'xatol': 1e-5, 'fatol': 1e-7, 'maxiter': 4000})
        if best is None or r.fun < best[0]: best = (r.fun, r.x)
    return np.sqrt(best[0]), best[1]
designs = {
    'TPT 4x (now)': lambda t, fc, q: tpt(t, fc, q, M.FS, 4, True),
    'TPT 1x 48k': lambda t, fc, q: tpt(t, fc, q, M.FS, 1, False),
    'TPT 1x 44.1k': lambda t, fc, q: tpt(t, fc, q, 44100., 1, False),
    'Chamberlin 48k': lambda t, fc, q: chamberlin(t, fc, q, 48000.),
    'Chamberlin 96k': lambda t, fc, q: chamberlin(t, fc, q, 96000.),
    'Chamberlin 32k': lambda t, fc, q: chamberlin(t, fc, q, 32000.),
}
if __name__ == '__main__':
    runs = sys.argv[1:]
    for name, fn in designs.items():
        row = []
        for run in runs:
            t = int(run[4]) - 1; o = np.load(f'/tmp/fit3_{run}.npy'); hw = F.Z[run + '_hw']; e = []
            for k in range(6, 128, 10):
                _, fc, q, L, _ = o[k - 2]
                ee, x = fitk(t, F.bands_db(hw[k]), fn, [np.array([np.log(fc), np.log(min(q, 20))]), np.array([np.log(fc * 1.2), np.log(min(q, 20) * 1.3)])])
                e.append(ee)
            row.append(np.mean(e))
        print(f'{name:16s} ' + ' '.join(f'{x:5.2f}' for x in row) + f'   mean {np.mean(row):.2f}', flush=True)
