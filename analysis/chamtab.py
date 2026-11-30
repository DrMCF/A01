import numpy as np
RX = np.array([0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127.])
DAMP = np.array([0.963, 0.932, 0.855, 0.804, 0.727, 0.688, 0.613, 0.552, 0.482, 0.432, 0.406, 0.396, 0.368, 0.368, 0.327, 0.235, 0.017])
def damping(r): return float(np.interp(r, RX, DAMP))
def fc_of(c, fs=48000.): return fs / np.pi * np.arcsin(min(1.0, (c / 127.) / 2))
