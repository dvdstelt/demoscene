"""Check that the capture's picture changes exactly at the loop tops of a scene log (the copy to VGA memory at the
top of each iteration shows the frame drawn in the iteration before).

usage: python3 show_check.py FRAMES PART LOG [LOG ...]
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import open_frames, indexed  # noqa: E402
import looplog  # noqa: E402

raw, n = open_frames(sys.argv[1])
part = int(sys.argv[2])
ev = [e for e in looplog.read(sys.argv[3:]) if e['part'] == part]
tops = sorted({e['frame'] for e in ev if e['kind'] == 'top'})
first, last = tops[0], min(tops[-1], n - 1)
changes = set()
prev = indexed(raw, first - 1)[0]
for r in range(first, last + 1):
    px = indexed(raw, r)[0]
    if (px != prev).any():
        changes.add(r)
    prev = px
ts = {t for t in tops if t <= last}
print('part %d records %d..%d: %d loop tops, %d picture changes; changes not at a top: %s; tops without a change: %d %s'
      % (part, first, last, len(ts), len(changes), sorted(changes - ts)[:10], len(ts - changes), sorted(ts - changes)[:10]))
