"""Full filter test analysis: harmonic levels of a held C2 saw at every cutoff step (FF_* captures)."""
import sys, json, numpy as np, soundfile as sf
SR = 48000; LAT = 0.014; TUNE = 2 ** (9 / 1200); F0 = 65.406
HWD = '/mnt/user-data/uploads/Downloads/A01/capture/captures/'
def step_times(name):
    d = json.load(open(HWD + name + '.json'))[0]
    t = {0: 0.05}
    for tt, m in d['events']:
        if m[0] == 0xF0: t[m[12]] = tt
    return t, d
def harmonics(seg, f0):
    n = len(seg); w = np.blackman(n); S = np.abs(np.fft.rfft(seg * w)) * 2 / w.sum(); f = np.fft.rfftfreq(n, 1 / SR)
    hs = np.arange(1, int(21000 / f0) + 1); bw = 0.4 * f0
    return np.array([20 * np.log10(S[(f > h * f0 - bw) & (f < h * f0 + bw)].max() + 1e-12) for h in hs])
def measure(path, name, hw, t0=0.15, t1=0.33):
    x, sr = sf.read(path); x = x if x.ndim == 1 else x[:, 0]
    st, _ = step_times(name); lat = LAT if hw else 0.0; f0 = F0 * (TUNE if hw else 1.0)
    H = np.zeros((128, int(21000 / F0)))
    for k in range(128):
        a = x[int((st[k] + lat + t0) * SR):int((st[k] + lat + t1) * SR)]
        h = harmonics(a, f0)[:H.shape[1]]; H[k, :] = -240.0; H[k, :len(h)] = h
    return H
if __name__ == '__main__':
    import glob, os
    out = {}
    for p in sorted(glob.glob(HWD + 'FF_t*.wav')):
        name = os.path.basename(p)[:-4]
        em = sys.argv[1] + name + '.wav'
        out[name + '_hw'] = measure(p, name, True); out[name + '_em'] = measure(em, name, False)
    np.savez_compressed(sys.argv[2], **out); print('saved', len(out) // 2, 'runs')
