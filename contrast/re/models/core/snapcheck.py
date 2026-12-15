"""Check core findings against the snapshots: the tables 0x107ac builds (cos, sqrt, sin) and GIF pictures decoded
by the program (compared with gif.py's port), the arena pointers, the MIDAS timer state.

usage (inside the toolbox): python3 snapcheck.py ../../snaps/f3398.snap
"""
import math
import os
import pickle
import struct
import sys

import numpy as np
import unicorn  # noqa: F401  (the pickle holds unicorn contexts)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files  # noqa: E402
import gif  # noqa: E402


def main():
    snap = pickle.load(open(sys.argv[1], 'rb'))
    mem = snap['mem']

    def r32(a): return struct.unpack_from('<I', mem, a)[0]
    def s32(a): return struct.unpack_from('<i', mem, a)[0]

    # tables
    cos_t = np.frombuffer(mem[0x3ae0c:0x3ae0c + 16384], '<i4')
    sqrt_t = np.frombuffer(mem[0x3ee0c:0x3ee0c + 8192], '<i2')
    sin_t = np.frombuffer(mem[0x40e0c:0x40e0c + 16384], '<i4')
    i = np.arange(4096)
    x = 2 * i * math.pi / 4096
    for name, tab, ref in (('0x3ae0c', cos_t, np.trunc(np.cos(x) * 32768)), ('0x40e0c', sin_t, np.trunc(np.sin(x) * 32768)),
                           ('0x3ee0c', sqrt_t, np.trunc(np.sqrt(i)))):
        print('%s: %s; matches trunc: %s; round would differ at %d entries' % (
            name, tab[:6].tolist(), bool((tab == ref).all()), int((tab != np.round(np.sqrt(i) if name == '0x3ee0c' else
                                                                    (np.cos(x) if name == '0x3ae0c' else np.sin(x)) * 32768)).sum())))
    # globals
    for a, n in ((0x44e18, 'arena'), (0x44e40, 'arena cursor'), (0x44e38, 'back buffer'), (0x44e44, 'scrSync'),
                 (0x44e4c, 'screen size'), (0x44e20, 'counter'), (0x44e2c, 'counter 2'), (0x44e14, 'part copy of counter 2'),
                 (0x44e51, 'scan code byte'), (0x44e30, 'module'), (0x69768, 'gmp handle (parts)'),
                 (0x698dc, 'gmp handle (player)')):
        print('%-24s [%#x] = %#x (%d)' % (n, a, r32(a), s32(a)))
    print('scan code', mem[0x44e51])
    # timer state
    for a, n in ((0x377fe, 'playCount'), (0x37802, 'P'), (0x3784a, 'playing'), (0x3785a, 'scrCount'),
                 (0x3785e, 'S'), (0x37862, 'Rm'), (0x37866, 'preVR'), (0x3786a, 'immVR'), (0x3786e, 'inVR'),
                 (0x37872, 'sync on'), (0x3787a, 'tempo flag'), (0x3787e, 'mode'), (0x377fa, 'system count')):
        print('%-14s [%#x] = %d (%#x)' % (n, a, s32(a), r32(a)))
    h = r32(0x698dc)
    info = r32(h + 0x48)
    print('handle', hex(h), 'info', hex(info), 'pos', s32(info), 'pat', s32(info + 4), 'row', s32(info + 8),
          '+0xc', s32(info + 0xc), '+0x10', s32(info + 0x10), 'sync +0x14', s32(info + 0x14), 'handle+0x50',
          s32(h + 0x50))
    # decoded pictures still in memory
    d = open(files.BIN, 'rb').read()
    ent = {n: (o, s) for n, o, s in files.entries(d)}
    for name, pix, pal in (('textdeb5.gif', 0x4c794, 0x4c7c0), ('oxygene.gif', 0x4c7a4, None),
                           ('bump2.gif', 0x4c794, 0x4c7e8), ('oxbab.gif', 0x4c830, None), ('bumpecla.gif', 0x4c820, None)):
        ok, px, p8, w, hh = gif.load(d, ent[name][0])
        a = r32(pix)
        m = mem[a:a + w * hh]
        res = 'pixels same' if m == px else 'pixels differ (%d bytes)' % sum(x != y for x, y in zip(m, px))
        if pal:
            b = r32(pal)
            res += ', palette ' + ('same' if mem[b:b + 768] == p8 else 'differs')
        print('%-13s at %#x: %s' % (name, a, res))


if __name__ == '__main__':
    main()
