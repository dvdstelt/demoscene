"""Statistics of the camera path over the part (callbacks 0..1658) and of the maps."""
import numpy as np
from setup_model import build
import model
from capture import ticks

tabs = build()
H = tabs['H']; C = tabs['C']
t = ticks(); base = t[5933]['irqs']
seq = np.load('frame_seq.npy')
st = model.State()
hs, ms, sp, vs = [], [], [], []
pos = []
for n in range(1, 1659):
    a = st.a
    T = (model.interp(a[2]) + model.interp(a[3]) + model.interp(a[4])) * 10
    ms.append(st.heading + T)
    st.callback(0)
    hs.append(st.heading); sp.append(st.speed); pos.append((st.px / 65536, st.py / 65536))
hs = np.array(hs); ms = np.array(ms); sp = np.array(sp); pos = np.array(pos)
deg = 360 / 65536
print('view heading deg: min %.1f max %.1f' % (hs.min() * deg, hs.max() * deg))
print('motion heading deg: min %.1f max %.1f' % (ms.min() * deg, ms.max() * deg))
print('ratio view/motion (where |motion|>2000):', np.median(hs[np.abs(ms) > 2000] / ms[np.abs(ms) > 2000]))
print('speed min %d max %d -> cells per callback %.3f..%.3f' % (sp.min(), sp.max(), sp.min() * 255 / 512 / 65536, sp.max() * 255 / 512 / 65536))
print('position start (228,228) end (%.1f, %.1f), path length %.1f cells' % (pos[-1][0], pos[-1][1], np.sum(np.hypot(*np.diff(pos, axis=0).T))))
# v over the drawn frames of the capture
st = model.State(); states = [st.copy()]
for n in range(1, 1660):
    st.callback(0); states.append(st.copy())
v = model.State().v; vals = []
for k, n in seq:
    s = states[n].copy(); s.v = v
    model.frame_setup(s, H); v = s.v; vals.append(v)
vals = np.array(vals)
print('v (eye filter) over drawn frames: min %d max %d; row0 = v>>2: %d..%d' % (vals.min(), vals.max(), vals.min() >> 2, vals.max() >> 2))
pal = model.PAL.reshape(256, 3)
black = np.where(pal.sum(1) == 0)[0]
print('black palette entries:', black.min(), '..', black.max(), len(black))
print('colour map: share of black indices %.2f%%, uses index 0: %d cells' % (100 * np.isin(C, black).mean(), (C == 0).sum()))
print('colour map index range', C.min(), C.max(), 'distinct', len(np.unique(C)))
print('which black index', np.unique(C[np.isin(C, black)]))
print('light range', tabs['light'].min(), tabs['light'].max(), 'flat light share', (tabs['light'] == 128).mean())
S = tabs['S']
print('shade row of identity (k~65536):', [r for r in range(128) if (S[r][:143] == np.arange(143)).mean() > 0.9])
print('rows mapping colour 70 ->', [int(S[r][70]) for r in range(0, 128, 8)])
