"""Helpers: load a snapshot and read the writer's state from it."""
import os, sys, pickle, struct
HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..')
sys.path.insert(0, RE)
import unicorn  # noqa: needed to unpickle

def load(frame):
    with open(os.path.join(RE, 'snaps', f'f{frame}.snap'), 'rb') as f:
        return pickle.load(f)

class Mem:
    def __init__(self, snap): self.m = snap['mem']
    def rd(self, a, n): return bytes(self.m[a:a + n])
    def u32(self, a): return struct.unpack('<I', self.rd(a, 4))[0]
    def i32(self, a): return struct.unpack('<i', self.rd(a, 4))[0]
    def f32(self, a): return struct.unpack('<f', self.rd(a, 4))[0]
