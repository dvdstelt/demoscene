"""Check the tables the 3D parts build against a snapshot taken in their frame loop.

usage: python3 check_tables.py SNAP   (part 3 or 5: sine table, envelope tables, palette fade table;
                                        part 7: feedback block table and fade table)
"""
import os
import pickle
import struct
import sys

import numpy as np
import unicorn  # noqa: F401

import post

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files  # noqa: E402

snap = pickle.load(open(sys.argv[1], 'rb'))
mem = snap['mem']


def rd32(a): return struct.unpack_from('<I', mem, a)[0]
def arr(a, n, dt): return np.frombuffer(mem[a:a + n * np.dtype(dt).itemsize], dt)


def fade(frm, to):
    """0x10f64(from, to, table): 64 palettes, entry i = (from * 256 + i * (to - from) * 4) >> 8 (NULL = black)"""
    frm = np.zeros(768, np.int64) if frm is None else np.asarray(frm, np.int64)
    to = np.zeros(768, np.int64) if to is None else np.asarray(to, np.int64)
    i = np.arange(64)[:, None]
    return ((frm[None, :] * 256 + i * (to - frm)[None, :] * 4) >> 8).astype(np.uint8)


if rd32(0x6291c) and rd32(0x62a5c):
    s = arr(rd32(0x6291c), 1024, '<i2')
    print('sine table [0x6291c]:', 'identical' if (s == post.sine_table()).all() else
          'DIFFERENT at %s' % np.nonzero(s != post.sine_table())[0][:10])
    ty = arr(rd32(0x62a5c), 200, 'u1')
    tx = arr(rd32(0x62908), 320, 'u1')
    print('tab_y:', (ty == post.tab_y()).all(), ' tab_x:', (tx == post.tab_x()).all())
pal = arr(rd32(0x4c7e8), 768, 'u1')
tab = arr(rd32(0x4c7b0), 64 * 768, 'u1').reshape(64, 768)
f = fade(None, pal)
print('fade table [0x4c7b0] (black -> palette):', 'identical' if (tab == f).all() else 'different %d' % (tab != f).sum())
print('  entry 62 vs palette: max diff', int((pal.astype(int) - tab[62]).max()), ' entry 63:',
      int((pal.astype(int) - tab[63]).max()))
if rd32(0x628f0) and rd32(0x628e8):                 # part 7 only
    b = arr(rd32(0x6290c), 320, '<i4')
    print('feedback blocks [0x6290c]:', (b == post.feedback_blocks()).all())
    t = arr(rd32(0x628e8), 32768, '<u2')
    print('fade table [0x628e8]:', (t == post.fade_table()).all())
