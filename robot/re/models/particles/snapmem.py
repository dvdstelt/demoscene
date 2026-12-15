"""Load a snapshot's memory (cached as .npy next to this script) and read code32 addresses from it."""
import os
import pickle
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
LIN = 0x8fc0          # linear = 0x8fc0 + code32 address


def load(name='part_5b4bc'):
    cache = os.path.join(HERE, name + '.mem.npy')
    if os.path.exists(cache):
        return np.load(cache, mmap_mode='r')
    import unicorn  # noqa: F401  (unpickling needs it)
    d = pickle.load(open(os.path.join(RE, 'snaps', name + '.snap'), 'rb'))
    mem = np.frombuffer(bytes(d['mem']), np.uint8)
    np.save(cache, mem)
    return mem


class Mem:
    def __init__(self, name='part_5b4bc'):
        self.m = load(name)

    def b(self, a, n):
        return bytes(self.m[LIN + a:LIN + a + n])

    def u8(self, a): return int(self.m[LIN + a])
    def u16(self, a): return struct.unpack('<H', self.b(a, 2))[0]
    def s16(self, a): return struct.unpack('<h', self.b(a, 2))[0]
    def u32(self, a): return struct.unpack('<I', self.b(a, 4))[0]
    def s32(self, a): return struct.unpack('<i', self.b(a, 4))[0]
    def arr(self, a, n, dt=np.uint8): return np.frombuffer(self.b(a, n * np.dtype(dt).itemsize), dt).copy()


def binfile():
    return open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()


def fu8(img, a): return img[0xec0 + a]
def fu32(img, a): return struct.unpack_from('<I', img, 0xec0 + a)[0]
