"""Helpers: load a snapshot and read code32 addresses from it, and the original image."""
import os, pickle, struct
import numpy as np
import unicorn  # noqa: F401  (the snapshots need it to unpickle)

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.normpath(os.path.join(HERE, '..', '..'))
IMG = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
LIN = 0x8fc0


def load(name):
    with open(os.path.join(RE, 'snaps', name), 'rb') as f:
        return pickle.load(f)


class Mem:
    def __init__(self, snap):
        self.m = snap['mem'] if isinstance(snap, dict) else snap
    def b(self, a, n):   # code32 address
        return bytes(self.m[LIN + a:LIN + a + n])
    def lb(self, a, n):  # linear address
        return bytes(self.m[a:a + n])
    def d(self, a):
        return struct.unpack('<I', self.b(a, 4))[0]
    def sd(self, a):
        return struct.unpack('<i', self.b(a, 4))[0]
    def w(self, a):
        return struct.unpack('<H', self.b(a, 2))[0]
    def c32(self, lin):  # linear -> code32
        return lin - LIN


def fimg(a, n):
    return IMG[0xec0 + a:0xec0 + a + n]


def fd(a):
    return struct.unpack('<I', fimg(a, 4))[0]
