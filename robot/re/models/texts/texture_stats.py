"""Statistics of the brown texture of parts 4 / 6 (p4_model.py): the set-up's dots and blur, and how the warp moves
the picture over time (cross-correlation of the shown texture with the first frame), with a warp state per
callback (the remake's schedule: one draw per refresh) and the fades at full.

usage: texture_stats.py [N]
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import snap  # noqa: E402
import p4_model  # noqa: E402
from callbacks46 import ror  # noqa: E402

N = int(sys.argv[1]) if len(sys.argv) > 1 else 1200
s = snap.load('part_61640.snap')
part = p4_model.Part(s['mem'], 'p4')
m = part.mem
base = m.u32(0xbbe4)
region = m.arr(base, 0x40000)
A = m.arr(part.src, 64000).reshape(200, 320).astype(np.float64)
print('set-up texture (frame A, 320x200): mean %.2f std %.2f min %d max %d' % (A.mean(), A.std(), A.min(), A.max()))
h = np.bincount(A.astype(int).reshape(-1), minlength=64)
print('histogram by 8:', [int(h[i:i + 8].sum()) for i in range(0, 64, 8)])
# autocorrelation length
f = np.fft.fft2(A - A.mean())
ac = np.real(np.fft.ifft2(f * np.conj(f)))
ac /= ac[0, 0]
print('autocorrelation at dx = 1..8:', np.round(ac[0, 1:9], 2))
print('autocorrelation at dy = 1..8:', np.round(ac[1:9, 0], 2))
x = 0
first = None
for k in range(1, N + 1):
    x = ror((x + 0x9d) & 0xffffffff, 13) ^ 0x13e4c
    img, _ = part.draw(x, 256, 0)
    t = (img & 0x3f).astype(np.float64)
    if first is None:
        first = t
    if k in (60, 300, 600, 1200, N):
        a0 = first[40:160, 40:280] - first[40:160, 40:280].mean()
        best = None
        for dy in range(-20, 41):
            for dx in range(-20, 41):
                if 40 + dy < 0 or 160 + dy > 200:
                    continue
                b = t[40 + dy:160 + dy, 40 + dx:280 + dx]
                c = (a0 * (b - b.mean())).sum() / (np.sqrt((a0 * a0).sum() * ((b - b.mean()) ** 2).sum()) + 1e-9)
                if best is None or c > best[0]:
                    best = (c, dx, dy)
        print('after %4d draws: shown texture mean %.2f std %.2f; best match with the first frame at dx %+d dy %+d '
              '(correlation %.2f)' % (k, t.mean(), t.std(), best[1], best[2], best[0]))
