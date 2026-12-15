"""Model of part 4 (0x61640, the greetings) and part 6 (0x6a942, the credits): the brown boiling texture with the
text of der piipo's font faded in through palette banks.

Both parts are the same code at other addresses (notes-texts.md); PART selects the addresses and the differences.
The model starts from the snapshot taken where main calls the part, runs the set-up exactly, then draws frame
after frame. Each drawn frame needs the callback state it saw (the random state for the warp and the two fades),
which follows from the callback count and the music position at each callback (from the capture's .probe log of
run_texts.py, or reconstructed from full.ticks).
"""
import numpy as np

import printer

M32 = 0xffffffff


def ror(x, n):
    return ((x >> n) | (x << (32 - n))) & M32


PARTS = {
    'p4': dict(entry=0x61640, rnd=0x5eeac, textfade=0x5eeb8, bgfade=0x5eedc, page=0x5eed8, rowtab=0x606e4,
               pal_src=0x60d07, dac=0x60a04, flag=0x60d05, page2=0x612bf, snap='part_61640.snap'),
    'p6': dict(entry=0x6a942, rnd=0x68240, textfade=0x6824c, bgfade=0x68270, page=0x6826c, rowtab=0x69a78,
               pal_src=0x6a09b, dac=0x69d98, flag=None, page2=None, snap='part_6a942.snap'),
}


class Mem:
    """a writable copy of the whole 16 MB memory, addressed by code32 offsets"""
    C32 = 0x8fc0

    def __init__(self, raw):
        self.a = np.frombuffer(bytearray(raw), np.uint8)

    def arr(self, addr, n):
        return self.a[self.C32 + addr:self.C32 + addr + n].copy()

    def b(self, addr, n):
        return bytes(self.a[self.C32 + addr:self.C32 + addr + n])

    def u32(self, addr):
        return int(self.a[self.C32 + addr:self.C32 + addr + 4].view('<u4')[0])

    def view(self, addr, n):
        return self.a[self.C32 + addr:self.C32 + addr + n]


def texture_setup(mem):
    """0x61640's set-up (also 0x6a942's): clear 0x40000 bytes from [0xbbe4], sparse 2x2 dots from the generator,
    then two in-place 4-neighbour blurs (0x61511) over the same 0x40000 bytes."""
    base = mem.u32(0xbbe4)
    v = mem.view(base - 0x200, 0x40000 + 0x400)                  # with the rows the blur reads around it
    o = 0x200
    v[o:o + 0x40000] = 0
    x = 0
    for p in range(0x40000):
        if (x & 7) == 0:
            c = ror(x, 16) & 0x3f
            v[o + p] = c; v[o + p + 1] = c
            v[o + p + 320] = c; v[o + p + 321] = c
        x = (((x ^ 0x5cc) >> 13 | (x ^ 0x5cc) << 19) & M32)
        x = (x + 0x9d) & M32
    for _ in range(2):
        blur_inplace(v, o, 0x40000)


def blur_inplace(v, o, n):
    """[p] = ([p-1] + [p+1] + [p-320] + [p+320]) >> 2 (8-bit sum), p ascending, in place (0x61511 / 0x6b323)"""
    b = bytearray(v.tobytes())
    for p in range(o, o + n):
        b[p] = ((b[p - 1] + b[p + 1] + b[p - 320] + b[p + 320]) & 0xff) >> 2
    v[:] = np.frombuffer(bytes(b), np.uint8)


def warp_offsets(x0):
    """the 16384 source offsets of one warp (0x61859..0x618b3) from the random state x0 = [rnd] at the draw"""
    xs = np.empty(16384, np.uint64)
    x = x0
    for i in range(16384):
        xs[i] = x
        x = ror((x + 0x9d) & M32, 9) ^ 0x9d
    dx = ((xs & 0x1f) * 3) >> 5
    dy = (((xs >> 16) & 0x1f) * 3) >> 5
    return (dx + dy * 320).astype(np.int64) - 0x141


def warp(mem, src, dst, x0):
    """dst dword i = the unaligned dword at src + 4 i + off_i; reads past the end of src (src + 65536 = dst when
    src < dst) see the dwords already written in this pass, so those are redone after the first pass"""
    off = warp_offsets(x0)
    a = mem.a
    C = Mem.C32
    rd = C + src + 4 * np.arange(16384) + off
    g = a[rd[:, None] + np.arange(4)]
    a[C + dst:C + dst + 65536] = g.reshape(-1)
    late = rd + 3 >= C + dst
    late &= rd < C + dst + 65536
    if src < dst and late.any():
        idx = np.nonzero(late)[0]
        g2 = a[rd[idx][:, None] + np.arange(4)]
        for k, i in enumerate(idx):
            a[C + dst + 4 * i:C + dst + 4 * i + 4] = g2[k]


def combine(mem, new_addr):
    """0x618b5: acc = ((3 acc + new) >> 2) & 0x3f3f3f3f per dword; screen = acc | text"""
    acc_addr, text_addr = mem.u32(0xbbd4), mem.u32(0xbbd8)
    acc = mem.view(acc_addr, 64000).view('<u4')
    new = mem.view(new_addr, 64000).view('<u4')
    t = (acc.astype(np.uint64) * 3 + new) & M32
    t = ((t >> 2) & 0x3f3f3f3f).astype(np.uint32)
    acc[:] = t
    return (t | mem.view(text_addr, 64000).view('<u4')).view(np.uint8).reshape(200, 320).copy()


def palette(mem, P, bgfade, textfade):
    """the DAC bytes 0..767 as the main loop builds them (0x61759..0x61857), including its off-by-one byte"""
    src = mem.arr(P['pal_src'], 192).astype(np.int64)
    d = np.zeros(769, np.int64)                                  # d[0] = the start-index byte (0x60a04)
    d[0] = mem.a[Mem.C32 + P['dac']]
    d[1:] = mem.arr(P['dac'] + 1, 768)
    d[1:193] = (src * bgfade) >> 8 & 0xff
    for k, dst in ((1, 0xc0), (2, 0x180), (3, 0x240)):
        b = (0x15 * k * textfade) >> 8                            # sar
        s = d[0:192].copy()                                       # 0x60a04 + j, j = 0..191
        d[dst:dst + 192] = ((s * (0x40 - b) + 0x3f * b) & M32) >> 6 & 0xff
    return d[1:].astype(np.uint8)


class Part:
    def __init__(self, snapmem, part='p4'):
        self.P = PARTS[part]
        self.part = part
        self.mem = Mem(snapmem)
        m = self.mem
        texture_setup(m)
        acc = m.u32(0xbbd4)
        m.view(acc, 0x10000)[:] = 0
        self.src = m.u32(0xbbcc) - 0x8000                         # [rnd + 0x24]: the frame read
        self.dst = m.u32(0xbbd0) - 0x8000                         # [rnd + 0x28]: the frame written
        self.layout(m.u32(self.P['page']))
        self.flag = 0

    def layout(self, base):
        text, self.lines = printer.layout_page(self.mem, base)
        self.mem.view(self.mem.u32(0xbbd8), 64000)[:] = text.reshape(-1)

    def draw(self, x, bgfade, textfade, flag=None):
        """one pass of the main loop with the callback state (random state x, fades, page flag)"""
        P = self.P
        if P['flag'] is not None and flag == 2 and self.flag != 2:   # the main loop saw [flag] = 1 (set by the
            self.flag = 2                                               # callback at order 0x27): page 2
            self.layout(P['page2'])
        dac = palette(self.mem, P, bgfade, textfade)
        warp(self.mem, self.src, self.dst, x)
        img = combine(self.mem, self.dst)
        self.src, self.dst = self.dst, self.src
        return img, dac
