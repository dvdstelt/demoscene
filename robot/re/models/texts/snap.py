"""helpers: load a snapshot (needs unicorn importable for unpickling), read code32 memory, read the file image"""
import os, pickle, struct
import numpy as np
import unicorn  # noqa: F401  (the pickles reference unicorn types)

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
IMG = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
C32 = 0x8fc0


def load(name):
    with open(os.path.join(RE, 'snaps', name), 'rb') as f:
        return pickle.load(f)


class Mem:
    def __init__(self, snap):
        self.m = snap['mem'] if isinstance(snap, dict) else snap
        self.a = np.frombuffer(bytes(self.m), np.uint8) if not isinstance(self.m, np.ndarray) else self.m

    def b(self, addr, n):            # code32 address
        return bytes(self.a[C32 + addr:C32 + addr + n])

    def u32(self, addr):
        return struct.unpack('<I', self.b(addr, 4))[0]

    def i32(self, addr):
        return struct.unpack('<i', self.b(addr, 4))[0]

    def arr(self, addr, n):
        return self.a[C32 + addr:C32 + addr + n].copy()


def fb(addr, n):                     # bytes from the file
    return IMG[0xec0 + addr:0xec0 + addr + n]
