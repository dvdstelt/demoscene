"""Compare two .frames files record by record over a range of counter values: a synthetic run of a part (started
with --call from another part's snapshot) against the reference capture. The pictures of a part depend only on its
counter (and on the frame rate), so equal frame rates must give equal records.

usage: python3 same_frames.py A.frames A_FRAME0 A_R0 B.frames B_FRAME0 B_R0 C_FIRST C_LAST
  R0: the record whose counter is 0 (counter c is record R0 + c); FRAME0: the first record in the file.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import open_frames, indexed  # noqa: E402

a, af0, ar0, b, bf0, br0, c0, c1 = sys.argv[1:9]
af0, ar0, bf0, br0, c0, c1 = (int(x) for x in (af0, ar0, bf0, br0, c0, c1))
ra, na = open_frames(a)
rb, nb = open_frames(b)
same = diff = 0
first_diff = None
for c in range(c0, c1 + 1):
    ka, kb = ar0 + c - af0, br0 + c - bf0
    if not (0 <= ka < na and 0 <= kb < nb):
        break
    pa, da = indexed(ra, ka)
    pb, db = indexed(rb, kb)
    if (pa == pb).all() and (da == db).all():
        same += 1
    else:
        diff += 1
        if first_diff is None:
            first_diff = (c, int((pa != pb).sum()), bool((da == db).all()))
print('counter %d..%d: %d records identical, %d different%s' % (
    c0, c, same, diff, '' if first_diff is None else ' (first at counter %d: %d pixels, palette %s)' % (
        first_diff[0], first_diff[1], 'same' if first_diff[2] else 'different')))
