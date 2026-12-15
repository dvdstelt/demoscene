"""Model of the set-up 0x62fad (and 0x629dc, 0x62e44, 0x6268e, 0x62992): builds the projection table, the shade
table, the height map and the colour map from the file's palette (0x3970a), the 64x64 texture (0x38708, through
main's mirror into [0xbbdc]) and the random state [0x61c3c] (0x11247f in the file).

python3 setup_model.py   compares every table with snaps/part_5b4bc.snap (taken right after the set-up) and
                         snaps/part_63069.snap, and writes heights.png / colours.png / shade.png here.
"""
import struct
import sys
import numpy as np
from snaputil import fimg, fd, load, Mem

M32 = 0xffffffff


def ror32(x, n):
    return ((x >> n) | (x << (32 - n))) & M32


def texture256():
    """main 0x3a51a: the 64x64 texture at 0x38708 doubled and mirrored four ways into 256x256 ([0xbbdc])"""
    tex = np.frombuffer(fimg(0x38708, 4096), np.uint8).reshape(64, 64)
    v = np.arange(256)
    f = np.where(v < 128, v, 255 - v) >> 1
    return tex[f[:, None], f[None, :]]


def proj_table():
    """0x62fad: 511 x 256 dwords at [0xbbec]: T[c + 128][200 - e] = 80 * clamp((c - 20) * 70 / (2e) - 13, 0, 199)"""
    k = fd(0x61ef4)                     # 70, static
    T = np.zeros((511, 256), np.int64)
    for ci, c in enumerate(range(-128, 383)):
        for j, e in enumerate(range(200, -56, -1)):
            if e == 0:
                continue                # not written
            num = (c - 20) * k
            q = int(num / (2 * e))      # idiv truncates towards zero
            q -= 13
            q = 199 if q >= 199 else q
            q = 0 if q <= 0 else q
            T[ci, j] = q * 80
    return T


def palette():
    return np.frombuffer(fimg(0x3970a, 768), np.uint8).reshape(256, 3).astype(np.int64)


def shade_table(pal):
    """0x629dc: rows r = 0..127 of [0xbbe8]: S[r][c] = nearest palette entry to pal[c] * (808 r) / 65536
    (each channel clamped to 63; squared distance; ties go to the highest index)"""
    S = np.zeros((256, 256), np.uint8)
    for r in range(128):
        k = 0x328 * r
        tgt = np.minimum((pal * k) >> 16, 63)                      # 256 x 3
        d = ((pal[None, :, :] - tgt[:, None, :]) ** 2).sum(axis=2)  # target c, candidate j
        # minimum, ties to the last j: search reversed
        best = 255 - np.argmin(d[:, ::-1], axis=1)
        S[r] = best
    return S


class Terrain:
    """0x6268e: midpoint displacement on a 256x256 byte map that wraps in both directions"""
    def __init__(self, seed):
        self.m = bytearray(65536)
        self.s = seed
        self.calls = 0

    def rnd(self):
        self.s = ror32((self.s + 0x9d) & M32, 11) ^ 0x9d
        self.calls += 1
        return self.s

    def mid(self, a, b, size):
        d = (((self.rnd() & 0x1ff) + 0x88) * size) >> 9
        v = ((a + b) >> 1) + d
        return 1 if v <= 1 else 255 if v >= 255 else v

    def sub(self, x0, x1, y0, y1):
        """x0, x1 columns; y0, y1 rows times 256 (as the program keeps them)"""
        m = self.m
        size = x1 - x0
        h = size >> 1
        if h == 0:
            return
        xm = x0 + h
        ym = y0 + ((y1 - y0) >> 1)
        r0, r1, rm = (y0 >> 8) & 255, (y1 >> 8) & 255, (ym >> 8) & 255
        c0, c1, cm = x0 & 255, x1 & 255, xm & 255
        c00 = m[r0 * 256 + c0]; c10 = m[r0 * 256 + c1]; c11 = m[r1 * 256 + c1]; c01 = m[r1 * 256 + c0]
        if m[rm * 256 + c0] == 0: m[rm * 256 + c0] = self.mid(c00, c01, size)
        if m[rm * 256 + c1] == 0: m[rm * 256 + c1] = self.mid(c10, c11, size)
        if m[r0 * 256 + cm] == 0: m[r0 * 256 + cm] = self.mid(c00, c10, size)
        if m[r1 * 256 + cm] == 0: m[r1 * 256 + cm] = self.mid(c01, c11, size)
        m[rm * 256 + cm] = (c00 + c10 + c01 + c11) >> 2
        self.sub(x0, xm, y0, ym)
        self.sub(x0, xm, ym, y1)
        self.sub(xm, x1, ym, y1)
        self.sub(xm, x1, y0, ym)


def smooth(m, after=0):
    """0x62992, in place in memory order: m[i] = (m[i] + 2 m[i+1] + m[i-1] + m[i-256]) * 51 >> 8, indices mod 65536;
    for i = 0xffff the first m[i+1] is the byte after the map (`after`, 0 here)"""
    for i in range(65536):
        b1 = m[i + 1] if i < 0xffff else after
        s = m[i] + b1 + m[(i - 1) & 0xffff] + m[(i + 1) & 0xffff] + m[(i - 256) & 0xffff]
        m[i] = ((s * 51) >> 8) & 0xff


def build(seed=None):
    if seed is None:
        seed = fd(0x61c3c)
    pal = palette()
    S = shade_table(pal)
    t = Terrain(seed)
    t.sub(0, 0x100, 0, 0x10000)
    raw = bytes(t.m)
    m = bytearray(min(v, 200) for v in t.m)
    smooth(m)
    smooth(m)
    H = np.array([(((v * v) >> 8) ** 2 >> 7) & 0xff for v in m], np.uint8)
    Hi = H.astype(np.int64)
    light = np.clip(2 * (Hi - np.roll(Hi, -0x402)) + 0x80, 0, 255)
    tex = texture256().ravel()
    C = S[(light >> 1), tex]
    return dict(pal=pal, S=S, raw=raw, H=H, light=light.astype(np.uint8), C=C.astype(np.uint8), seed_end=t.s,
                calls=t.calls, T=proj_table(), tex=tex)


def main():
    r = build()
    for nm in ('part_5b4bc.snap', 'part_63069.snap'):
        mem = Mem(load(nm))
        H = np.frombuffer(mem.b(mem.d(0xbbe0), 65536), np.uint8)
        C = np.frombuffer(mem.b(mem.d(0xbbe4), 65536), np.uint8)
        S = np.frombuffer(mem.b(mem.d(0xbbe8), 65536), np.uint8).reshape(256, 256)
        T = np.frombuffer(mem.b(mem.d(0xbbec), 511 * 256 * 4), np.int32).reshape(511, 256)
        print(nm)
        print('  height map [0xbbe0]: %d of 65536 differ' % (H != r['H']).sum())
        print('  colour map [0xbbe4]: %d of 65536 differ' % (C != r['C']).sum())
        print('  shade table rows 0..127 [0xbbe8]: %d of 32768 differ' % (S[:128] != r['S'][:128]).sum())
        mask = np.ones((511, 256), bool); mask[:, 200] = False
        print('  projection table [0xbbec]: %d of %d differ' % ((T != r['T'])[mask].sum(), mask.sum()))
        print('  random state [0x61c3c] %08x, model %08x (%d calls)' % (mem.d(0x61c3c), r['seed_end'], r['calls']))
    from PIL import Image
    pal8 = (r['pal'] * 255 // 63).astype(np.uint8)
    Image.fromarray(r['H'].reshape(256, 256)).save('heights.png')
    Image.fromarray(np.frombuffer(r['raw'], np.uint8).reshape(256, 256)).save('heights_raw.png')
    Image.fromarray(pal8[r['C'].reshape(256, 256)]).save('colours.png')
    Image.fromarray(pal8[r['S'][:128]]).resize((512, 256), Image.NEAREST).save('shade.png')
    print('raw: min %d max %d, zeros %d, 255s %d' % (min(r['raw']), max(r['raw']), r['raw'].count(0), r['raw'].count(255)))
    print('H: min %d max %d mean %.1f' % (r['H'].min(), r['H'].max(), r['H'].mean()))


if __name__ == '__main__':
    main()
