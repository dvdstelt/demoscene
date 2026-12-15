import sys
import numpy as np
from capture import record, ticks
from setup_model import build
import model
tabs = build()
t = ticks()
states = [model.State()]
for n in range(60):
    s = states[-1].copy(); s.callback(t[5933 + n]['order']); states.append(s)
# v sequence: frames n = 0.. in order with drops as found
v = model.State().v
drawn = [0,1,2,3,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23]
recs = [5936,5937,5938,5939,5941,5942,5943,5944,5945,5946,5947,5948,5949,5950,5951,5952,5953,5954,5955,5956,5957,5958,5959]
for n, k in zip(drawn, recs):
    st = states[n].copy(); st.v = v
    img = model.render(st, tabs); v = st.v
    idx, dac = record(k)
    win = idx[20:220]
    d = (img[1:] != win[1:])
    if d.any():
        ys, xs = np.nonzero(d)
        print(k, n, d.sum(), 'rows', ys.min()+1, ys.max()+1, 'cols', xs.min(), xs.max(), 'cols set', sorted(set(xs % 4)))
        # does the record equal a different-n render in those columns?
        for n2 in range(max(0,n-3), n+3):
            st2 = states[n2].copy(); st2.v = v
            img2 = model.render(st2, tabs)
            print('   n2', n2, 'diff in bad area', (img2[1:][d] != win[1:][d]).sum())
