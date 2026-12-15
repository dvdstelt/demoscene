"""Model of the voxel part 0x63069: the retrace callback 0x631b4, the per-frame camera set-up 0x62b07 and the column
caster 0x62d35, with the set-up's tables from setup_model.py.

    import model; st = model.State(); st.callback(order)   # one retrace callback
    img = model.render(st, tabs)                             # 200 x 320 window (rows 20..219 of the page), row 0 = None
"""
import numpy as np
from snaputil import fimg, fd

M32 = 0xffffffff
SIN = np.frombuffer(fimg(0x39e92, 512), '<i2').astype(np.int64)   # 256 words, round(32767 sin(2 pi i / 256))
PAL = np.frombuffer(fimg(0x3970a, 768), np.uint8).astype(np.int64)


def s32(x):
    x &= M32
    return x - (1 << 32) if x & 0x80000000 else x


def interp(a):
    """0x62535: sine of a 16-bit angle (65536 = one turn), linear between the 256 table entries, result about
    256 sin(2 pi a / 65536)"""
    i = (a >> 8) & 255
    f = a & 255
    t0 = int(SIN[i])
    t1 = int(SIN[(i + 1) & 255])
    return (t0 + (((t1 - t0) * f) >> 8)) >> 7


class State:
    """the variables the callback steps, initial values from the file (none is changed before the part)"""
    def __init__(self):
        self.a = [fd(0x61c48 + 4 * i) for i in range(5)]     # five angles, 0
        self.heading = fd(0x61eec)                           # 0
        self.tx, self.ty = fd(0x61eb0), fd(0x61eb4)          # target 120.0, 121.0 (16.16)
        self.px, self.py = fd(0x61ebc), fd(0x61ec0)          # camera 228.0, 228.0 (16.16)
        self.fade = fd(0x61c44)                              # 0 .. 0x200
        self.speed = 0
        self.h0 = fd(0x61ee8)                                # 0
        self.v = fd(0x61c68)                                 # eye height filter 0x370 (per drawn frame)
        self.n = 0

    def copy(self):
        o = State.__new__(State)
        o.__dict__ = dict(self.__dict__)
        o.a = list(self.a)
        return o

    def callback(self, order):
        a = self.a
        speed = s32((interp(a[0]) + interp(a[1]) + 0xaa5) * 0x35)
        self.speed = speed
        turn = (interp(a[2]) + interp(a[3]) + interp(a[4])) * 10
        self.heading = s32(self.heading + turn)
        self.tx = s32(self.tx + (s32(interp(self.heading) * speed) >> 9))
        self.ty = s32(self.ty - (s32(interp(self.heading + 0x4064) * speed) >> 9))
        self.py = s32(s32(self.py * 31) + self.ty) >> 5
        self.px = s32(s32(self.px * 31) + self.tx) >> 5
        self.heading = s32(s32(self.heading * 3) + self.h0) >> 2
        for i, d in enumerate((0x71, 0x3b, 0x35, 0x11f, 0x86)):
            a[i] = s32(a[i] + d)
        if order < 0x22 and self.fade < 0x200:
            self.fade += 4
        if order >= 0x22 and self.fade > 0:
            self.fade -= 4
        self.n += 1


def palette(fade):
    """the DAC the main loop writes at the start of every frame"""
    return np.minimum((PAL * fade) >> 9, 63).astype(np.uint8)


def frame_setup(st, H):
    """0x62b07: updates the eye height filter st.v (per drawn frame) and returns (row0, x, y, step0x, step0y, dsx, dsy)"""
    s = interp(st.heading)
    c = interp(st.heading + 0x4000)
    cell = ((st.py >> 16) & 255) * 256 + ((st.px >> 16) & 255)
    t = 0x100 - int(H[cell])
    t = 0 if t <= 0 else 255 if t >= 255 else t
    t <<= 2
    if t >= st.v:
        st.v = (st.v * 15 + t) >> 4
    else:
        st.v = (st.v * 31 + t) >> 5
    row0 = st.v >> 2

    def rot(x, y):
        return s32(s32(s32(x * c) - s32(s * y)) >> 1) + st.px, s32(s32(s32(y * c) + s32(s * x)) >> 1) + st.py

    p1 = rot(0xde00, 0xc700)
    p2 = rot(-0xde00, 0xc700)

    def idiv(a, b):
        q = abs(a) // abs(b)
        return q if (a >= 0) == (b > 0) else -q
    s0x = idiv(s32(st.px - p1[0]), 199)
    s0y = idiv(s32(st.py - p1[1]), 199)
    dsx = idiv(s32(idiv(s32(st.px - p2[0]), 199) - s0x), 160)
    dsy = idiv(s32(idiv(s32(st.py - p2[1]), 199) - s0y), 160)
    return row0, st.px, st.py, s0x, s0y, dsx, dsy


def render(st, tabs, setup=None):
    """0x62d35 twice: 160 rays (ray i fills screen columns 2i, 2i+1), 199 samples each; returns the 200 x 320 window
    as int16 with -1 where the part does not write (window row 0)"""
    H, C, T = tabs['H'], tabs['C'], tabs['T']
    row0, x, y, s0x, s0y, dsx, dsy = setup or frame_setup(st, H)
    i = np.arange(160, dtype=np.int64)
    k = np.arange(199, dtype=np.int64)
    stx = (s0x + i * dsx)[:, None]
    sty = (s0y + i * dsy)[:, None]
    X = (x + k[None, :] * stx) & M32
    Y = (y + k[None, :] * sty) & M32
    cell = ((Y >> 16) & 255) * 256 + ((X >> 16) & 255)
    h = H[cell].astype(np.int64)
    col = C[cell]
    r = T[row0 + h, 199 - k[None, :]] // 80                        # window row of the sample's top, d = k + 1
    m = np.minimum.accumulate(r, axis=1)                             # y buffer after each sample
    out = np.full((200, 160), -1, np.int16)
    for ri in range(160):
        mm = m[ri]
        # row yy (1..199) gets the colour of the first sample with r < yy, i.e. the first k with m[k] < yy
        neg = -mm                                                    # increasing
        yy = np.arange(1, 200)
        kk = np.searchsorted(neg, -yy, side='right')                 # first k with -m[k] > -yy
        vals = np.where(kk < 199, col[ri][np.minimum(kk, 198)], 0)
        out[1:, ri] = vals
    return np.repeat(out, 2, axis=1)
