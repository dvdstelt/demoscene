"""Facts for the notes: coefficient ranges, overflow, visible particles, morph timeline, events (from run1.plog)."""
import numpy as np

import part_model as P

st = P.Static()
ps = np.load('passes.npy')            # pal_frame, n, copy_frame, end_frame
n_all = np.arange(0, 3955)
c = P.ifs_coefficients(st, n_all)
names = 'abcdef'
for m in range(4):
    print('map %d:' % m, ' '.join('%s %4d..%4d' % (names[j], c[:, 6 * m + j].min(), c[:, 6 * m + j].max())
                                 for j in range(6)))
print('constant coefficients:', [(i, int(c[0, i])) for i in range(24) if st.speed[i] == 0])
print('periods (callbacks):', [(i, round(65536 / abs(int(st.speed[i])), 1)) for i in range(24) if st.speed[i]])
seq = P.map_sequence()
print('map counts:', np.bincount(seq).tolist(), 'first 40:', ''.join(map(str, seq[:40])))
# overflow check: largest magnitudes of raw IFS points and of the products
mx = 0
vis = []
for c0 in range(0, len(ps), 300):
    n = ps[c0:c0 + 300, 1]
    sx, sy, ok, d = P.project(st, n)
    X, Y = d['raw_x'], d['raw_y']
    mx = max(mx, int(np.abs(X).max()), int(np.abs(Y).max()))
    vis += ok.sum(1).tolist()
print('largest |raw IFS coordinate| over the part: %d' % mx)
vis = np.array(vis)
print('visible particles per frame: min %d max %d; at passes 0,500,...: %s' % (
    vis.min(), vis.max(), vis[::500].tolist()))
k1 = (st.sin16((st.k1phase0 + 0x14 * n_all) & 0xffff) >> 7) + 0x100
print('K1: start %d, min %d at n=%d, max %d at n=%d, end %d' % (k1[0], k1.min(), k1.argmin(), k1.max(), k1.argmax(),
                                                              k1[-1]))
