"""Check the part 7 tables of p7_model.py against memory:
  - the light map [0xbbf8] (0x6aff0) against snaps/part_6b3a4.snap, from snaps/part_6aff0.snap's state, and the
    generator state [0x6c8ee] after 0x6aff0 against snaps/part_61640.snap, and the bytes 0x6aff0 writes below the
    buffer ([0xbbf4] + 0xfdfe..0xff4b)
  - the table 0x6b8c2 (0x6afb2) and the logo height [0xbbd8] (0x6b34a) against runs/f12200.snap (taken in part 7 by
    run_texts.py --snap-at 12200 --snap 'models/texts/runs/{tag}.snap')
"""
import os
import pickle
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import snap  # noqa: E402
import p7_model as P  # noqa: E402

s0 = snap.Mem(snap.load('part_6aff0.snap'))
s7 = snap.Mem(snap.load('part_6b3a4.snap'))
lm, rnd, spill = P.lightmap(s0.u32(0x6c8ee))
ref = s7.arr(s7.u32(0xbbf8), 65536).reshape(256, 256)
print('light map equal to the snapshot:', bool((ref == lm).all()), '(values %d..%d)' % (lm.min(), lm.max()))
print('[0x6c8ee] after 0x6aff0: model %08x, snapshot %08x' % (rnd, snap.Mem(snap.load('part_61640.snap')).u32(0x6c8ee)))
b4 = s7.arr(s7.u32(0xbbf4), 65536)
print('bytes written below the buffer equal:', all(b4[k] == v for k, v in spill.items()),
      '(%d bytes, [0xbbf4] + 0x%x..0x%x)' % (len(spill), min(spill), max(spill)))
path = os.path.join(HERE, 'runs', 'f12200.snap')
if os.path.exists(path):
    m = snap.Mem(pickle.load(open(path, 'rb')))
    T = P.costab(s7)
    ref = np.frombuffer(m.b(0x6b8c2, 4096), '<i4')
    print('table 0x6b8c2 equal:', bool((ref == T).all()), '(values %d..%d)' % (T.min(), T.max()))
    lh = P.logo_height(s7)
    ref = m.arr(m.u32(0xbbd8), 51200).reshape(200, 256)
    print('logo height [0xbbd8] equal:', bool((ref == lh).all()), '(values 0..%d)' % lh.max())
else:
    print('f12200.snap missing: run run_texts.py --load snaps/part_6b3a4.snap --out models/texts/runs/p7run --frames 12201 '
          '--snap-at 12200 --snap "models/texts/runs/{tag}.snap"')
