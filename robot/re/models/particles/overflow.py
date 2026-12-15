"""Where the 32-bit arithmetic of the chaos game and the projection wraps (per drawn frame)."""
import numpy as np

import part_model as P

st = P.Static()
ps = np.load('passes.npy')
seq = P.map_sequence()
LIM = 1 << 31
res = []
for c0 in range(0, len(ps), 400):
    n = ps[c0:c0 + 400, 1].astype(np.int64)
    c = P.ifs_coefficients(st, n)
    x = np.zeros(len(n), np.int64)
    y = np.zeros(len(n), np.int64)
    wraps = np.zeros(len(n), np.int64)
    big = np.zeros(len(n), np.int64)
    for i in range(P.NPART):
        k = 6 * seq[i]
        a, b, cc, d, e, f = (c[:, k + j] for j in range(6))
        p1, p2, p3, p4 = a * x, b * y, cc * x, d * y
        s1 = P.w32(p1) + P.w32(p2)
        s2 = P.w32(p3) + P.w32(p4)
        o = (np.abs(p1) >= LIM) | (np.abs(p2) >= LIM) | (np.abs(p3) >= LIM) | (np.abs(p4) >= LIM) | \
            (np.abs(s1) >= LIM) | (np.abs(s2) >= LIM)
        wraps += o
        x = P.w32(P.w32(P.w32(s1) >> 8) + e)
        y = P.w32(P.w32(P.w32(s2) >> 8) + f)
        big += (np.abs(x) > 4000) | (np.abs(y) > 4000)
    for j in range(len(n)):
        res.append((int(ps[c0 + j, 0]), int(n[j]), int(wraps[j]), int(big[j])))
res = np.array(res)
np.save('overflow.npy', res)
w = res[:, 2] > 0
print('frames with any wrap in the chaos game: %d of %d' % (w.sum(), len(res)))
# runs of frames with wraps
runs, start = [], None
for i in range(len(res)):
    if w[i] and start is None:
        start = i
    if not w[i] and start is not None:
        runs.append((res[start, 0], res[i - 1, 0], int(res[start:i, 2].max())))
        start = None
if start is not None:
    runs.append((res[start, 0], res[-1, 0], int(res[start:, 2].max())))
print('record ranges with wraps (first record, last record, most wrapping steps in a frame):', runs[:40])
