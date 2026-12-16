"""Find the srand() seed of a run: step Watcom's rand() LCG backwards from the seed word in a snapshot until it
reaches a time() value of the capture's date (13 June 1998).

usage: python3 seed.py snaps/f432.snap
"""
import calendar
import pickle
import struct
import sys

import unicorn  # noqa: F401  (the snapshot's pickle refers to unicorn objects)

A, C = 0x41c64e6d, 0x3039
AINV = pow(A, -1, 1 << 32)
snap = pickle.load(open(sys.argv[1], 'rb'))
s = struct.unpack_from('<I', snap['mem'], 0x4557f4)[0]
day = calendar.timegm((1998, 6, 13, 0, 0, 0))
for n in range(100000):
    if day - 86400 <= s <= day + 2 * 86400:
        print('seed %d (%#x) = 1998-06-13 + %d s (UTC), %d calls of rand() before this snapshot' % (s, s, s - day, n))
        break
    s = ((s - C) * AINV) & 0xffffffff
else:
    print('not found')
