"""Read a raw memory dump (plug_flushcap.py's .mem) like the program's memory."""
import struct
import numpy as np


class Mem:
    def __init__(self, path):
        self.b = open(path, 'rb').read()

    def rd(self, a, n): return self.b[a:a + n]
    def u8(self, a): return self.b[a]
    def u32(self, a): return struct.unpack_from('<I', self.b, a)[0]
    def i32(self, a): return struct.unpack_from('<i', self.b, a)[0]
    def f32(self, a): return struct.unpack_from('<f', self.b, a)[0]
    def f32raw(self, a): return np.frombuffer(self.b, np.float32, 1, a)[0]

    def queue(self):
        """The polygons of the queue in draw order (flush mode 7: the opaque buckets 0..4999, then the
        transparent buckets), each bucket's chain followed through polygon+0x2c."""
        out = []
        for base in (self.u32(0x4987fc), self.u32(0x498800)):
            for i in range(5000):
                p = self.u32(base + 4 * i)
                while p:
                    out.append(p)
                    p = self.u32(p + 0x2c)
        return out
