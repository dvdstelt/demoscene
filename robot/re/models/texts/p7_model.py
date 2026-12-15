"""Model of part 7 (0x6b3a4, the "orange" relief) and its set-up 0x6aff0 (the light map in [0xbbf8]).

  lightmap(mem)        0x6aff0: 256x256 light map (torus), bytes 6..63
  costab(mem)          0x6afb2: the 1024-entry table at 0x6b8c2 (12 cos, even values)
  logo_height(mem)     0x6b34a: the logo picture 0x4b24a / 4, three 4-neighbour blurs, columns 32..287 -> 256x200
  State                the callback 0x6b67e, stepped per refresh
  frame(...)           one pass of the main loop: palette, ramp, plasma, normals, render (248x200 at x = 36)
"""
import numpy as np

M32 = 0xffffffff


def s32(x):
    x &= M32
    return x - (1 << 32) if x & 0x80000000 else x


def ror(x, n):
    x &= M32
    return ((x >> n) | (x << (32 - n))) & M32


class SinTab:
    """0x6ae5c (= 0x61324, 0x6a626): the 256-entry word table 0x39e92 interpolated by the low byte"""
    def __init__(self, mem):
        self.t = np.frombuffer(mem.b(0x39e92, 512), '<i2').astype(np.int64)

    def __call__(self, a):
        i, f = (a >> 8) & 0xff, a & 0xff
        lo, hi = int(self.t[i]), int(self.t[(i + 1) & 0xff])
        return lo + (((hi - lo) * f) >> 8)


def curve():
    """the table 0x6d43e: min(255, (0x61c8c28 + 5 i (i-1) (i-2) (i-3) / 12) >> 22) >> 2, from forward differences"""
    ebx, edx, ebp, esi = 0x61c8c28, 0, 0, 0
    t = []
    for _ in range(256):
        v = min(255, (ebx & M32) >> 22)
        t.append(v >> 2)
        ebx = (ebx + edx) & M32; edx = (edx + ebp) & M32; ebp = (ebp + esi) & M32; esi += 10
    return np.array(t, np.uint8)


def lightmap(rnd=None, prev=None):
    """0x6aff0. Returns (the 256x256 map, the generator state after it, the bytes it writes into [0xbbf4] +
    0xfdfe..0xff4b). prev: the previous buffer's bytes (only to return what is written there)."""
    y = np.arange(256) * 2 - 256                               # ebp = -256, -254, ...
    x = np.arange(320) - 160                                   # edx = -160 .. 159
    q = x[None, :] ** 2 + ((y * y) >> 1)[:, None]
    n = np.ceil(np.sqrt(q.astype(np.float64))).astype(np.int64)
    n = np.where(q == 0, 1, n)                                 # the odd-number loop runs at least once
    # exact integer ceil(sqrt) (the float can be off by one near squares)
    n = np.where((n - 1) ** 2 >= q, n - 1, n)
    n = np.where(n * n < q, n + 1, n)
    n = np.maximum(n, 1)
    wide = (255 - n) & 0xff                                    # neg bl; add bl, 0ffh
    m = wide[:, 32:288].astype(np.uint8)                       # 0x6b064: columns 32..287
    m = curve()[m]
    flat = bytearray(m.reshape(-1).tobytes())
    spill = {}
    for _ in range(4):                                         # 0x6b0fc.. four times
        for p in range(0xff4c):
            s = (flat[(p + 0x202) & 0xffff] + flat[(p - 0x202) & 0xffff] + flat[(p + 0x1fe) & 0xffff] +
                 flat[(p - 0x1fe) & 0xffff]) & 0xff
            v = s >> 2
            if p + 0x202 >= 0x10000:
                spill[p] = v                                   # [edi - 0x202] is below the buffer: [0xbbf4] + p
            else:
                flat[p] = v
    if rnd is not None:
        for _ in range(256 * 320):
            rnd = ror((rnd + 0x9d) & M32, 11) ^ 0x9d
    return np.frombuffer(bytes(flat), np.uint8).reshape(256, 256), rnd, spill


def costab(mem):
    """0x6afb2: s[n] = ((s[n-1] * k) >> 23) - s[n-2] from s[0] = [0x6b8c2], s[1] = k = [0x6b8c6] (low 32 bits of
    the 64-bit product shifted), then v = (((s >> 20) * 0x62) >> 8) << 1"""
    s = [s32(mem.u32(0x6b8c2)), s32(mem.u32(0x6b8c6))]
    k = s[1]
    for _ in range(0x3fe):
        p = s[-1] * k
        s.append(s32((p >> 23) - s[-2]))
    out = []
    for v in s:
        v = (v >> 20) * 0x62
        v = s32(v) >> 8
        out.append(s32(v << 1))
    return np.array(out, np.int64)


def logo_height(mem):
    """0x6b34a with [0xbbcc..0xbbd8 + 0xffff] cleared before it: 256x200 bytes (0..63) for [0xbbd8]"""
    pic = np.frombuffer(mem.b(mem.u32(0xbbf4), 64000), np.uint8)
    buf = bytearray(0x10000 + 2 * 0x200)                       # [0xbbd0] with the zero rows before and after
    o = 0x200
    buf[o:o + 64000] = bytes(pic >> 2)                         # shr al, 2 over 0x10000 bytes (the rest is 0)
    for _ in range(3):
        for p in range(o, o + 0x10000):
            buf[p] = ((buf[p - 1] + buf[p + 1] + buf[p + 320] + buf[p - 320]) & 0xff) >> 2
    a = np.frombuffer(bytes(buf[o:o + 64000]), np.uint8).reshape(200, 320)
    return a[:, 32:288].copy()


class State:
    """the callback 0x6b67e. Values are those in memory after n callbacks (n = 0: the file's)."""
    def __init__(self, mem):
        r = mem.u32
        self.slope = r(0x6b8be)
        self.c2, self.c6, self.ca, self.ce, self.d2 = (r(a) for a in (0x6c8c2, 0x6c8c6, 0x6c8ca, 0x6c8ce, 0x6c8d2))
        self.p = [r(a) for a in (0x6c8d6, 0x6c8da, 0x6c8de, 0x6c8e2)]
        self.pal = {a: r(a) for a in (0x6cc1e, 0x6cc22, 0x6cc26, 0x6cc2a, 0x6cc2e, 0x6cc32)}
        self.ba = r(0x6b8ba)
        self.fade = s32(r(0x6cc36))
        self.cnt = r(0x6cc3a)
        self.vol = r(0x3d99c)
        self.sin = SinTab(mem)

    def step(self, order):
        S = self.sin
        self.slope = (((S(self.d2) >> 6) + 0x200) * 0x78) >> 8
        self.c2 = (self.c2 + 0x3f) & 0xffff
        self.c6 = (self.c6 + 0x48) & 0xffff
        self.ca = (self.ca + 0x32) & 0xffff
        self.ce = (self.ce + 0x32) & 0xffff
        self.d2 = (self.d2 + 0x1e) & 0xffff
        self.p = [(v + d) & 0xffff for v, d in zip(self.p, (-1, -2, 2, -1))]
        if order >= 0x3f:
            self.cnt += 1
            if self.cnt == 2:
                self.cnt = 0
                if self.fade > 0:
                    self.fade -= 1
                    self.vol = self.fade >> 3                  # shr: the music's master volume [0x3d99c]
        self.ba = (self.ba + 0xaa) & 0xffff
        for a, d in ((0x6cc1e, 0x88), (0x6cc26, 0x3b), (0x6cc22, 0x4a), (0x6cc2a, 0x63), (0x6cc32, 0x69),
                     (0x6cc2e, 0x73)):
            self.pal[a] = (self.pal[a] + d) & 0xffff
        if order < 0x3d and self.fade < 0x200:
            self.fade += 2


def palette(st, pal):
    """0x6b42c..0x6b57b: three channel gains from the state, colour = clamp(pal * gain >> 10, 0, 63)"""
    S = st.sin
    P = st.pal
    g = []
    for a, b in ((0x6cc1e, 0x6cc2a), (0x6cc22, 0x6cc2e), (0x6cc26, 0x6cc32)):
        g.append(((S(P[a]) + S(P[b])) >> 8) + 0x100 + 0xe2)
    c = (S(st.ba) >> 6) + 0x400
    out = []
    for v in g:
        v = ((v + c) * 0x15) >> 4
        v = s32(v * st.fade) >> 9
        out.append(v)
    p = pal.astype(np.int64).reshape(256, 3)
    d = np.clip((p * np.array(out)[None, :]) >> 10, 0, 63)
    return d.astype(np.uint8).reshape(-1), out


def plasma(st, T, logo, slope, mem_t8=None):
    """0x6b205 first half: h (216 x 256 bytes) = 4 phase-modulated cosines + ramp[logo]. Rows in parallel."""
    ramp = ((np.arange(256) * slope) >> 8) & 0xff              # 0x6b597: [edi] = ah of i * slope
    T8 = (T & 0xff).astype(np.int64)
    rows = np.arange(216)
    b = st.p[0] + 5 * rows
    d = st.p[1] - 6 * rows
    p = st.p[2] - 8 * rows
    s = st.p[3] + 4 * rows
    lg = np.zeros((216, 256), np.int64)
    lg[:200] = ramp[logo]
    h = np.zeros((216, 256), np.int64)
    for x in range(256):
        if x == 0:
            # the first pixel of a row reads the table with the unmasked row-start phases (outside the table for
            # most rows); column 0 is never shown, so the model uses the masked phases
            bb, dd, pp, ss = b & 0x3ff, d & 0x3ff, p & 0x3ff, s & 0x3ff
        else:
            bb, dd, pp, ss = b, d, p, s
        h[:, x] = (T8[bb] + T8[dd] + T8[pp] + T8[ss] + lg[:, x]) & 0xff
        b = (bb + 7) & 0x3ff
        d = dd - 5
        p = (pp - 6) & 0x3ff
        s = ss + 8
        d = d + T[p]
        s = s + T[b]
        p = p - T[b]
        p &= 0x3ff; b &= 0x3ff; d &= 0x3ff; s &= 0x3ff
    return h.astype(np.uint8)


def normals(h):
    """0x6b2be: per pixel (gx, gy) = (h[x-2] - h[x+2], h[y-2] - h[y+2]) as packed dword subtractions (a borrow
    runs from each byte into the next of the same dword), for h rows 8..207; returns gx, gy as uint8 200x256"""
    flat = h.reshape(-1).astype(np.int64)
    base = 0x800 + 4 * np.arange(0x3200)

    def dw(o):
        q = base + o
        return flat[q] | (flat[q + 1] << 8) | (flat[q + 2] << 16) | (flat[q + 3] << 24)
    gx = (dw(-2) - dw(2)) & M32
    gy = (dw(-0x200) - dw(0x200)) & M32
    bx = np.stack([(gx >> (8 * k)) & 0xff for k in range(4)], 1).reshape(-1)
    by = np.stack([(gy >> (8 * k)) & 0xff for k in range(4)], 1).reshape(-1)
    return bx.reshape(200, 256), by.reshape(200, 256)


def render(st, gx, gy, lm):
    """0x6b5b9..0x6b64b: screen (200 x 248 at x = 36) = lm[(base + 256 r + c + gx + 256 gy) & 0xffff]"""
    S = st.sin
    ebx = ((S(st.c6) >> 10) + 0x30) << 8
    ax = ((S(st.c2) >> 12) + ebx) & 0xffff
    base = (ax + 8) & 0xffff
    r = np.arange(200)[:, None]
    c = np.arange(248)[None, :]
    idx = (base + 256 * r + c + gx[:, 4:252] + 256 * gy[:, 4:252]) & 0xffff
    return lm.reshape(-1)[idx]
