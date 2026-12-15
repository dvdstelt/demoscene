"""Find which callback count each of the first drawn frames uses (brute force over candidates)."""
import sys
import numpy as np
from capture import record, ticks
from setup_model import build
import model

tabs = build()
tabs['C'] = np.asarray(tabs['C']); tabs['H'] = np.asarray(tabs['H'])
t = ticks()
states = [model.State()]
for n in range(400):
    s = states[-1].copy(); s.callback(t[5933 + n]['order']); states.append(s)

v = model.State().v
prev = None
K0 = int(sys.argv[1]) if len(sys.argv) > 1 else 5933
K1 = int(sys.argv[2]) if len(sys.argv) > 2 else 5990
for k in range(K0, K1):
    r = t[k]
    if r['start'] == prev:
        continue
    prev = r['start']
    idx, dac = record(k)
    win = idx[20:220]
    found = []
    for n in range(max(0, r['irqs'] - 5718 - 4), r['irqs'] - 5718 + 2):
        st = states[n].copy(); st.v = v
        img = model.render(st, tabs)
        ok = (img[1:] == win[1:]).all()
        d = (img[1:] != win[1:]).sum()
        found.append((n, d, st.v))
    best = min(found, key=lambda f: f[1])
    v = best[2]
    print(k, hex(r['start']), 'irqs-5718 =', r['irqs'] - 5718, 'best n', best[0], 'diff', best[1],
          'others', [(f[0], f[1]) for f in found], 'row0 0, band nonzero', (win[0] != 0).sum(), (idx[:20] != 0).sum() + (idx[220:] != 0).sum())
