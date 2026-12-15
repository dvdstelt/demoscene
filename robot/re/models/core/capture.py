"""Readers for the capture full.* (and runs of run_core.py): records, DAC, ticks, event logs."""
import os
import struct
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))


class Frames:
    def __init__(self, path=os.path.join(RE, 'full.frames')):
        self.raw = np.memmap(path, dtype=np.uint8, mode='r')
        assert bytes(self.raw[:8]) == b'ROBOTFR1'
        self.W, self.H, self.rec, self.hdr, _, _ = struct.unpack('<IIIIII', bytes(self.raw[8:32]))
        self.n = (len(self.raw) - self.hdr) // self.rec

    def header(self, k):
        o = self.hdr + k * self.rec
        return struct.unpack('<HHHH', bytes(self.raw[o:o + 8]))

    def dac(self, k):
        o = self.hdr + k * self.rec
        return np.asarray(self.raw[o + 8:o + 776]).reshape(256, 3)

    def idx(self, k, full=False):
        """(h, w) indices of record k (the visible area; full=True: the whole 320x240 record)"""
        o = self.hdr + k * self.rec
        a = np.asarray(self.raw[o + 776:o + 776 + self.W * self.H]).reshape(self.H, self.W)
        if full:
            return a
        w, h, _, _ = self.header(k)
        return a[:h, :w]

    def block(self, k0, k1):
        """records k0..k1-1 as an array (n, H, W) of indices (a view)"""
        a = self.raw[self.hdr:self.hdr + self.n * self.rec].reshape(self.n, self.rec)
        return a[k0:k1, 776:].reshape(k1 - k0, self.H, self.W)


def ticks(path=os.path.join(RE, 'full.ticks')):
    """list of dicts per record"""
    out = []
    for line in open(path):
        if line.startswith('#'):
            continue
        f = line.split()
        out.append(dict(frame=int(f[0]), t=float(f[1]), order=int(f[2]), row=int(f[3]), count=int(f[4]),
                        mtick=int(f[5]), part=f[6], start=int(f[7], 16), flips=int(f[8]), irqs=int(f[9]),
                        mode=f[10], eip=f[11]))
    return out


def events(path):
    """list of tuples (kind, frame, line, t, part, cbn, order, row, rowword, pattern, countdown, mtick, extra)"""
    out = []
    for line in open(path):
        if line.startswith('#'):
            continue
        f = line.rstrip('\n').split(' ', 12)
        out.append((f[0], int(f[1]), float(f[2]), float(f[3]), f[4], int(f[5]), int(f[6]), int(f[7]), int(f[8]),
                    int(f[9]), int(f[10]), int(f[11]), f[12] if len(f) > 12 else ''))
    return out
