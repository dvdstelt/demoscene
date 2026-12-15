"""Shared helpers of the tunnels models: snapshots, the capture, the text printer 0x3a304, mode X pages.

Addresses are code32 offsets; linear (emulator, snapshots) = 0x8fc0 + address.
"""
import os
import pickle
import struct
import sys

import numpy as np
import unicorn  # noqa: F401  (unpickling a snapshot needs it)

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, RE)
from sheet import open_frames  # noqa: E402

C32 = 0x8fc0


class Snap:
    def __init__(self, path):
        d = pickle.load(open(path, 'rb'))
        self.mem = np.frombuffer(d['mem'], np.uint8).copy()
        self.vga = d['vga']
        self.planes = np.array(self.vga['planes'], np.uint8).reshape(4, -1).copy()
        self.dac = bytes(self.vga['dac'])

    def b(self, a, n):
        return self.mem[C32 + a:C32 + a + n]

    def u8(self, a):
        return int(self.mem[C32 + a])

    def u16(self, a):
        return struct.unpack_from('<H', self.mem, C32 + a)[0]

    def u32(self, a):
        return struct.unpack_from('<I', self.mem, C32 + a)[0]

    def s32(self, a):
        return struct.unpack_from('<i', self.mem, C32 + a)[0]

    def lin(self, ptr, n):
        """bytes at a code32 pointer value (buffers from getmem are code32 near pointers too)"""
        return self.mem[C32 + ptr:C32 + ptr + n]


def s32(v):
    v &= 0xffffffff
    return v - (1 << 32) if v & 0x80000000 else v


def cos_table(c0, c1, n):
    """the parts' cosine recurrence: c[k] = ((c1 * c[k-1]) >> 23) - c[k-2] (imul, shrd 0x17, sub), 32-bit"""
    c = [s32(c0), s32(c1)]
    for k in range(2, n):
        c.append(s32(((c[1] * c[k - 1]) >> 23) - c[k - 2]))
    return c


class Capture:
    def __init__(self, path=os.path.join(RE, 'full.frames')):
        self.raw, self.W, self.H, self.rec, self.hdr, self.n = open_frames(path)

    def record(self, k):
        """(indices 240x320 uint8, dac 768 bytes)"""
        o = self.hdr + k * self.rec
        w, h = struct.unpack('<HH', bytes(self.raw[o:o + 4]))
        dac = bytes(self.raw[o + 8:o + 776])
        idx = np.asarray(self.raw[o + 776:o + 776 + self.W * self.H]).reshape(self.H, self.W)[:h, :w]
        return np.array(idx), dac


def read_ticks(path=os.path.join(RE, 'full.ticks')):
    """frame -> (time, order, row, start)"""
    out = {}
    for line in open(path):
        if line.startswith('#'):
            continue
        f = line.split()
        out[int(f[0])] = (float(f[1]), int(f[2]), int(f[3]), int(f[7], 16))
    return out


def page_image(planes, start, rows=240):
    """mode X picture of 320 x rows from a start address (80 bytes per row)"""
    xs = np.arange(320)
    ys = np.arange(rows)
    addr = (start + ys[:, None] * 80 + (xs[None, :] >> 2)) & 0xffff
    return planes[xs[None, :] & 3, addr]


class Printer:
    """the shared text printer 0x3a304: lays a string out in the 320 x 20 line buffer at 0xafa (font bytes ORed),
    centred if [0xaf0] != 0, then ORs the buffer into the four planes at [0xaec] + [0xbbb0] if [0xaf4] == 1"""

    def __init__(self, snap):
        self.font = snap.b(0x23fa, 20 * 0x6e0).reshape(20, 0x6e0)    # already shifted left by 6 (main 0x3a5c3)
        g = snap.b(0xbb3a, 0x80)
        self.glyphs = {}
        i = 0
        while g[2 * i]:
            self.glyphs[int(g[2 * i])] = (i, int(g[2 * i + 1]))
            i += 1

    def width(self, s):
        return sum(self.glyphs[c][1] if c in self.glyphs else 8 for c in s)

    def layout(self, s, centre=True):
        """s: the string's bytes (without the leading byte and the terminating 1); returns the 6400-byte buffer"""
        buf = np.zeros(6400 + 640, np.uint8)        # spare room after it; a string wider than 320 would spill
        x = (320 - self.width(s)) >> 1 if centre else 0
        assert x >= 0, s
        for c in s:
            if c in self.glyphs:
                gi, w = self.glyphs[c]
                for r in range(20):
                    buf[x + 320 * r:x + 320 * r + w] |= self.font[r, gi * 32:gi * 32 + w]
                x += w
            else:
                x += 8
        return buf[:6400]

    @staticmethod
    def blit(planes, buf, offset):
        """OR the line buffer into the planes: plane p byte i |= buf[4 i + p], i < 1600, from offset"""
        for p in range(4):
            planes[p, offset:offset + 1600] |= buf[p::4][:1600]


def cstring(snap, a):
    """bytes from a up to the terminator 1"""
    out = []
    while snap.u8(a) != 1:
        out.append(snap.u8(a))
        a += 1
    return bytes(out)
