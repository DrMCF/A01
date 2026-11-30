"""Exact frequency response of the engine's filter chain (pre-emphasis -> linear-interp x4 -> TPT SVF at 4x -> 4-average)."""
import numpy as np, re
FS = 48000.0; OS = 4; PRE = 0.2
def _tables(path='/tmp/tt/eng_pre_cham.cpp'):
    s = open(path).read()
    cx = [float(v) for v in re.search(r'kCutX\[kCutPts\] = \{([^}]*)\}', s).group(1).replace('f', '').split(',')]
    blk = s[s.index('kCutHz[3][9][kCutPts] = {'):]; blk = blk[:blk.index('};')]
    rows = [[float(v) for v in r.replace('f', '').split(',') if v.strip()] for r in re.findall(r'\{\s*([0-9.,\sf-]+)\}', blk)]
    hz = np.array(rows).reshape(3, 9, len(cx))
    qb = s[s.index('kQ[3][9] = {'):]; qb = qb[:qb.index('};')]
    q = np.array([[float(v) for v in r.replace('f', '').split(',') if v.strip()] for r in re.findall(r'\{\s*([0-9.,\sf-]+)\}', qb)])
    return np.array(cx), np.array([0, 16, 32, 48, 64, 80, 96, 112, 127.]), hz, q
CX, RX, HZ, Q = _tables()
def em_fc(t, c, r):
    k = min(7, max(0, np.searchsorted(RX, r, side='left') - 1)) if r > 0 else 0
    while k < 7 and r > RX[k + 1]: k += 1
    u = (r - RX[k]) / (RX[k + 1] - RX[k]); a = np.interp(c, CX, HZ[t, k]); b = np.interp(c, CX, HZ[t, k + 1]); return a + u * (b - a)
def em_q(t, r): return np.interp(r, RX, Q[t])
def sincd(f): x = np.pi * f / (OS * FS); return np.sin(OS * x) / (OS * np.sin(x))
def resp(t, fc, q, f, leak=0.0):
    """complex response at frequencies f (Hz) for type t (0 LP, 1 BP, 2 HP)"""
    f = np.asarray(f, float); w = 2 * np.pi * f / FS
    pre = np.exp(-1j * w) * (1 + 2 * PRE - 2 * PRE * np.cos(w))
    g = np.tan(np.pi * min(fc, 0.45 * FS) / (OS * FS)); k = 1.0 / q
    z1 = np.exp(-1j * w / OS)
    D = (1 + g * k + g * g) + (2 * g * g - 2) * z1 + (1 - g * k + g * g) * z1 * z1
    lp = g * g * (1 + z1) ** 2 / D; bp = g * (1 - z1 * z1) / D; hp = (1 - z1) ** 2 / D
    y = lp - leak * hp if t == 0 else (bp if t == 1 else hp)
    return pre * sincd(f) ** 3 * y
