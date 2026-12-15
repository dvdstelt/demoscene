"""Load a snapshot (snaps/f<frame>.snap) and read memory from it.

In Python (run inside the toolbox, from hyper/re or anywhere below it):
  import snap; s = snap.load('snaps/f432.snap'); snap.rd32(s, 0x4809cc)
"""
import os
import pickle
import struct
import sys

import unicorn  # noqa: F401  (the pickled snapshot refers to unicorn's types)

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.normpath(os.path.join(HERE, '..', '..'))


def load(path):
    if not os.path.isabs(path):
        path = os.path.join(RE, path)
    with open(path, 'rb') as f:
        return pickle.load(f)


def rd(s, a, n):
    return bytes(s['mem'][a:a + n])


def rd32(s, a):
    return struct.unpack('<I', rd(s, a, 4))[0]


def rdf(s, a):
    return struct.unpack('<f', rd(s, a, 4))[0]
