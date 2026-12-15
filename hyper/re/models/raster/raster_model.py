"""Model of Hyperventilation's polygon rasterizer (0x425d48 and the hand-written fillers at 0x43d0f8..0x444e00),
checked against the emulator: a dump of memory at a polygon-queue flush (plug_flushcap.py) is rasterized here
polygon by polygon in the flush's order, and the back buffer and z-buffer are compared with the emulator's
after the flush.

    python3 raster_model.py runs/fc432 [--mode chop24|near24|near64] [--diff out.png]

Arithmetic follows x87.py (24-bit mantissa, chop).  Fixed-point formats: screen x and y 16.16; texture u and v
16.16 texels (after the scale by texture width-0.2 and 65536); gouraud shades 16.16 with the integer part a
level 0..63 (64 = x1); the z-buffer value is a 32-bit integer of which (z >> 6) & 0xffff is stored and
compared, and (z >> 16) & 63 is the fog level.

Covered: fillers 1 (one texture), 4 (environment map as texture), 5 (texture averaged with environment map) and 7
(texture averaged with an environment map displaced by a bump map), with the shading variants plain / gouraud / fog / fog+gouraud, big (perspective, 16-pixel sub-spans) and small
(affine) polygons, true-colour, 8-bit and additive 8-bit textures."""
import struct
import argparse
import numpy as np
import x87
from x87 import add, sub, mul, div, fist
from memview import Mem

K16 = 1.0 / 65536.0
T_SHADE = 0x498a18                     # [level][c] = min(level * c / 64, 255), 64 rows (0x40e834)
T_FOG = (0x4b9718, 0x4bd718, 0x4c1718)  # R, G, B: [level][c], 64 rows (0x40d714)


def ceil16(a):
    """(a + 0xffff) & 0xffff0000 on a 32-bit register."""
    return ((a + 0xffff) & 0xffffffff) & 0xffff0000


def s32(a):
    a &= 0xffffffff
    return a - (1 << 32) if a & 0x80000000 else a


class Tex:
    def __init__(self, m, t):
        self.data = m.u32(t + 8) + m.u32(t + 0x1c)
        self.pal = m.u32(t + 0xc)
        masks = m.u32(t + 0x18)
        self.umask, self.vmask = masks & 0xff, (masks >> 8) & 0xff
        self.w = struct.unpack_from('<f', m.b, t + 0x20)[0]
        self.h = struct.unpack_from('<f', m.b, t + 0x24)[0]
        self.flags = m.u32(t + 0x28)

    def index(self, u, v):
        return (((u & 0xffffffff) >> 16) & self.umask) | ((((v & 0xffffffff) >> 16) & self.vmask) << 8)


class Raster:
    def __init__(self, m):
        self.m = m
        self.fbaddr = m.u32(0x56ab9c)
        self.zbaddr = m.u32(0x4988e8)
        self.fb = np.frombuffer(m.b, np.uint32, 320 * 200, self.fbaddr).reshape(200, 320).copy()
        self.zb = np.frombuffer(m.b, np.uint16, 320 * 200, self.zbaddr).reshape(200, 320).copy()
        self.stats = {}

    def f32(self, a):
        return float(struct.unpack_from('<f', self.m.b, a)[0])

    def count(self, k):
        self.stats[k] = self.stats.get(k, 0) + 1

    # ---- 0x425d48: set-up common to all fillers
    def polygon(self, p):
        m = self.m
        b0, b1, b3 = m.u8(p), m.u8(p + 1), m.u8(p + 3)
        V = [m.u32(p + 4), m.u32(p + 8), m.u32(p + 0xc)]
        idx = [0, 1, 2]
        if b0 & 1:                                   # winding flag: vertex slots 0 and 2 swapped
            V = [V[2], V[1], V[0]]
            idx = [2, 1, 0]
        self.V = V
        xf = [self.f32(v + 0x1c) for v in V]
        yf = [self.f32(v + 0x20) for v in V]
        self.X = [fist(x * 65536.0) for x in xf]
        self.Y = [fist(y * 65536.0) for y in yf]
        ade8 = sub(xf[0], xf[2])
        adec = sub(yf[1], yf[2])
        adf0 = sub(xf[1], xf[2])
        adf4 = sub(yf[0], yf[2])
        det = sub(mul(ade8, adec), mul(adf0, adf4))
        if det == 0.0:
            return
        self.abec, self.abf0, self.abf4 = adec, adf4, div(1.0, det)
        big = (max(self.X) - min(self.X) > 0x1e0000) or (max(self.Y) - min(self.Y) > 0x1e0000)
        abac = 0
        if b1 & 8:
            abac = 4 if b1 & 0x80 else 6
        mat = m.u32(p + 0x30)
        if m.u8(mat + 0x1c) & 0x80:                 # 0x4260b8: the previous frame mapped by the polygon's uv
            eng = m.u32(0x4988b8)
            self.prev = m.u32(eng + 0x3c + 4 * (m.u32(eng + 0x50) ^ 1))
            ku, kv = self.f32(0x4525b1), self.f32(0x4525b5)     # 317.5 * 65536, 197.5 * 65536
            iz = [self.f32(v + 0x24) for v in V]
            uv = [(self.f32(p + 0x10 + 8 * idx[i]), self.f32(p + 0x14 + 8 * idx[i])) for i in range(3)]
            self.sets = [([mul(mul(uv[i][0], ku), iz[i]) for i in range(3)],
                          [mul(mul(uv[i][1], kv), iz[i]) for i in range(3)], None)]
            self.aba8, self.shade = 0, 'feedback'
            self.count('persp-feedback')
            self.fill(True)
            return
        filler = b1 & 7
        aba4 = ((b3 & 3) | m.u8(0x4988d4)) & 15
        offu, offv = self.f32(0x498a0c), self.f32(0x498a10)
        iz = [self.f32(v + 0x24) for v in V]
        if filler in (1, 4):
            t = Tex(m, m.u32(mat + (0x24 if filler == 1 else 0x2c)))
            if filler == 1:
                uv = [(self.f32(p + 0x10 + 8 * idx[i]), self.f32(p + 0x14 + 8 * idx[i])) for i in range(3)]
            else:
                uv = [(self.f32(v + 0x28), self.f32(v + 0x2c)) for v in V]
            U = [mul(mul(add(uv[i][0], offu), t.w), 65536.0) for i in range(3)]
            Vt = [mul(mul(add(uv[i][1], offv), t.h), 65536.0) for i in range(3)]
            if big:
                U = [mul(U[i], iz[i]) for i in range(3)]
                Vt = [mul(Vt[i], iz[i]) for i in range(3)]
            self.sets = [(U, Vt, t)]
            self.aba8 = t.flags | abac
            shade = {0: 'tex', 1: 'tex', 2: 'tex', 3: 'gour', 4: 'fog', 5: 'fog', 6: 'fog', 7: 'foggour',
                     11: 'gour', 15: 'foggour'}.get(aba4)
        elif filler in (5, 7):
            t1 = Tex(m, m.u32(mat + 0x24))
            t2 = Tex(m, m.u32(mat + 0x2c))
            if filler == 7:                          # 0x426910: bump map mat+0x28, (du, dv) byte pairs
                tb = m.u32(mat + 0x28)
                self.bump = m.u32(tb + 8) + m.u32(tb + 0x1c)
                self.maskB = m.u32(m.u32(mat + 0x2c) + 0x18)
            self.sets = []
            for t, src in ((t1, 'poly'), (t2, 'env')):
                U, Vt = [], []
                for i in range(3):
                    if src == 'poly':
                        u, v = self.f32(p + 0x10 + 8 * idx[i]), self.f32(p + 0x14 + 8 * idx[i])
                    else:
                        u, v = self.f32(V[i] + 0x28), self.f32(V[i] + 0x2c)
                    U.append(mul(mul(mul(add(u, offu), t.w), 65536.0), iz[i]))
                    Vt.append(mul(mul(mul(add(v, offv), t.h), 65536.0), iz[i]))
                self.sets.append((U, Vt, t))
            self.aba8 = t1.flags | abac
            big, shade = True, ('avg' if filler == 5 else 'bump')
            if self.aba8 and filler == 5:           # 0x44177c draws nothing for these; 0x44224c does not check
                self.count('avg-skipped')
                return
        else:
            self.count('filler%d' % filler)
            return
        if shade is None:
            self.count('aba4_%d' % aba4)
            return
        self.shade = shade
        self.count(('persp-' if big else 'affine-') + shade)
        self.fill(big)

    # ---- 0x43603c: rows
    def rows(self):
        Y = self.Y
        if Y[0] < Y[1]:
            top, mn, mx = 0, Y[0], Y[1]
        else:
            top, mn, mx = 1, Y[1], Y[0]
        if mn >= Y[2]:
            top, mn = 2, Y[2]
        elif mx <= Y[2]:
            mx = Y[2]
        y0 = ((mn + 0xffff) & 0xffffffff) >> 16
        y1 = ((mx + 0xffff) & 0xffffffff) >> 16
        self.ada0 = self.ad9c = top
        return y0, y1 - y0

    # ---- 0x44424c: right edge, x only
    def right(self):
        esi = self.ada0
        edi = esi - 1 if esi > 0 else 2
        self.ada0 = edi
        n = s32(ceil16(self.Y[edi]) - ceil16(self.Y[esi]))
        if n <= 0:
            return n
        ve, vs = self.V[edi], self.V[esi]
        k = div(65536.0, sub(self.f32(ve + 0x20), self.f32(vs + 0x20)))
        pp = mul(float(s32(ceil16(self.Y[esi]) - self.Y[esi])), K16)
        slope = mul(k, sub(self.f32(ve + 0x1c), self.f32(vs + 0x1c)))
        self.dXR = fist(slope)
        self.XR = s32(self.X[esi] + fist(mul(slope, pp)))
        return n

    # ---- 0x444b78 / 0x444d20 (perspective: float u/z, v/z, 1/z) and 0x444698 (affine: 16.16 u, v):
    # left edge with all attributes; gouraud shades and z are integers in both
    def left(self, persp):
        esi = self.ad9c
        edi = esi + 1 if esi < 2 else 0
        self.ad9c = edi
        n = s32(ceil16(self.Y[edi]) - ceil16(self.Y[esi]))
        if n <= 0:
            return n
        ve, vs = self.V[edi], self.V[esi]
        r = div(1.0, sub(self.f32(ve + 0x20), self.f32(vs + 0x20)))
        pp = mul(float(s32(ceil16(self.Y[esi]) - self.Y[esi])), K16)
        dxdy16 = mul(mul(sub(self.f32(ve + 0x1c), self.f32(vs + 0x1c)), r), 65536.0)
        self.dXL = fist(dxdy16)
        self.XL = s32(self.X[esi] + fist(mul(dxdy16, pp)))

        def walk(a, f):
            d = mul(sub(a[edi], a[esi]), r)
            s = add(mul(d, pp), a[esi])
            return (s, d) if f else (fist(s), fist(d))
        z = [self.f32(v + 0x3c) for v in self.V]
        self.ZL, self.dZL = walk(z, False)
        self.L = []
        for U, Vt, t in self.sets:
            self.L.append([walk(U, persp), walk(Vt, persp)])
        if persp:
            self.WL = walk([self.f32(v + 0x24) for v in self.V], True)
        self.GL = [walk([self.f32(v + o) for v in self.V], False) for o in (0x30, 0x34, 0x38)]
        return n

    # ---- 0x4360a2 / 0x436182 / 0x436205 / 0x436241 / 0x43630a: d/dx from the plane equation
    def ddx(self, a):
        return mul(sub(mul(sub(a[0], a[2]), self.abec), mul(sub(a[1], a[2]), self.abf0)), self.abf4)

    # ---- 0x443e00 / 0x4441bd: one 16-pixel block of the feedback filler.  The texel is a linear pixel index
    # into the previous frame (320 per row), stepped with carry chains; the v carry is applied one pixel late.
    def feedback_block(self, y, x, z, dz, n, a, b):
        m = self.m
        u0, v0 = a
        du, dv = s32(b[0] - u0), s32(b[1] - v0)
        stride0 = (dv >> 20) * 320 + (du >> 20)
        usf, vsf = (du << 12) & 0xffffffff, (dv << 12) & 0xffffffff
        ufrac, vfrac = (u0 << 16) & 0xffffffff, (v0 << 16) & 0xffffffff
        idx = ((v0 >> 16) * 320 + (u0 >> 16)) & 0xffff
        c = (vfrac + vsf) >> 32
        for _ in range(n):
            z16 = ((z & 0xffffffff) >> 6) & 0xffff
            if z16 < self.zb[y, x]:
                self.zb[y, x] = z16
                self.fb[y, x] = m.u32(self.prev + 0x100 + 4 * idx)
            ufrac += usf
            cu, ufrac = ufrac >> 32, ufrac & 0xffffffff
            idx = (idx + stride0 + (320 if c else 0) + cu) & 0xffff
            vfrac += vsf
            c, vfrac = vfrac >> 32, vfrac & 0xffffffff
            z += dz
            x += 1
        return x, z

    # ---- one pixel of each inner loop
    def pixel(self, y, x, zacc, tc, g):
        z16 = ((zacc & 0xffffffff) >> 6) & 0xffff
        if z16 >= self.zb[y, x]:
            return False
        m, sh, a8 = self.m, self.shade, self.aba8
        if sh == 'avg':
            (u1, v1), (u2, v2) = tc
            t1, t2 = self.sets[0][2], self.sets[1][2]
            c1 = m.u32(t1.pal + 4 * m.u8(t1.data + t1.index(u1, v1)))
            c2 = m.u32(t2.pal + 4 * m.u8(t2.data + t2.index(u2, v2)))
            self.zb[y, x] = z16
            self.fb[y, x] = ((c1 & 0xfefefe) + (c2 & 0xfefefe)) >> 1
            return True
        if sh == 'bump':                             # 0x44224c
            (u1, v1), (u2, v2) = tc
            t1, t2 = self.sets[0][2], self.sets[1][2]
            i1 = t1.index(u1, v1)
            c1 = m.u32(t1.pal + 4 * m.u8(t1.data + i1))
            du, dv = m.u8(self.bump + 2 * i1), m.u8(self.bump + 2 * i1 + 1)
            ub = ((((u2 & 0xffffffff) >> 16) + du) & 0xff)
            vb = ((((v2 & 0xffffffff) >> 16) + dv) & 0xff)
            i2 = ((vb << 8) | ub) & self.maskB
            c2 = m.u32(t2.pal + 4 * m.u8(t2.data + i2))
            self.zb[y, x] = z16
            self.fb[y, x] = ((c1 & 0xfefefe) + (c2 & 0xfefefe)) >> 1
            return True
        t = self.sets[0][2]
        u, v = tc[0]
        i = t.index(u, v)
        if sh == 'tex':
            if a8 & 1:
                c = m.u32(t.data + 4 * i)
            else:
                ti = m.u8(t.data + i)
                if a8 & 4:                           # additive: index 0 transparent, no z write
                    if ti:
                        c = m.u32(t.pal + 4 * ti)
                        d = int(self.fb[y, x])
                        o = 0x00000000 if ((d >> 16) & 0xff) + ((c >> 16) & 0xff) > 255 else 0xff000000
                        for s in (0, 8, 16):            # the carry out of red clears the 0xff top byte
                            o |= min(((d >> s) & 0xff) + ((c >> s) & 0xff), 255) << s
                        self.fb[y, x] = o
                    return True
                c = m.u32(t.pal + 4 * ti)
            self.zb[y, x] = z16
            self.fb[y, x] = c
            return True
        # gouraud / fog variants test aba8 == 0 for the 8-bit path; anything else reads 32-bit texels
        if a8:
            base, ch = t.data + 4 * i, None
        else:
            base = t.pal + 4 * m.u8(t.data + i)
        rgb = [m.u8(base + 2), m.u8(base + 1), m.u8(base)]
        if sh in ('gour', 'foggour'):
            rgb = [m.u8(T_SHADE + ((((g[k] & 0xffffffff) >> 16) & 0xff) << 8) + rgb[k]) for k in range(3)]
        if sh in ('fog', 'foggour'):
            lev = z16 >> 10
            rgb = [m.u8(T_FOG[k] + (lev << 8) + rgb[k]) for k in range(3)]
        if sh == 'gour':
            top = ((zacc & 0xffffffff) >> 22) & 0xff
        elif sh == 'fog':
            top = ((zacc & 0xffffffff) >> 16) & 0xff
        else:
            top = 0
        self.zb[y, x] = z16
        self.fb[y, x] = (top << 24) | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2]
        return True

    def fill(self, persp):
        y, rows = self.rows()
        if rows <= 0:
            return
        while True:
            n = self.right()
            if n > 0:
                break
        rc = n >> 16
        while True:
            n = self.left(persp)
            if n > 0:
                break
        lc = n >> 16
        dz = fist(self.ddx([self.f32(v + 0x3c) for v in self.V]))
        dg = [fist(self.ddx([self.f32(v + o) for v in self.V])) for o in (0x30, 0x34, 0x38)]
        dset = [(self.ddx(U), self.ddx(Vt)) for U, Vt, t in self.sets]
        if persp:
            dw = self.ddx([self.f32(v + 0x24) for v in self.V])
            d16 = [(mul(du, 16.0), mul(dv, 16.0)) for du, dv in dset]
            dw16 = mul(dw, 16.0)
        else:
            dint = [(fist(du), fist(dv)) for du, dv in dset]
        while True:
            xs, xe = ceil16(self.XL), ceil16(self.XR)
            cnt = s32(xe - xs)
            if cnt > 0:
                pp = mul(float(s32(xs - self.XL)), K16)
                x = xs >> 16
                cnt >>= 16
                z = self.ZL
                g = [self.GL[k][0] for k in range(3)]
                bsave = g[2]
                if persp:
                    UV = [[add(mul(du, pp), L[0][0]), add(mul(dv, pp), L[1][0])] for (du, dv), L in zip(dset, self.L)]
                    W = add(mul(dw, pp), self.WL[0])
                    r = div(1.0, W)
                    t0 = [(fist(mul(a, r)), fist(mul(b, r))) for a, b in UV]
                    UV = [[add(a, d16[k][0]), add(b, d16[k][1])] for k, (a, b) in enumerate(UV)]
                    W = add(W, dw16)
                    r = div(1.0, W)
                    while True:
                        t1 = [(fist(mul(a, r)), fist(mul(b, r))) for a, b in UV]
                        UV = [[add(a, d16[k][0]), add(b, d16[k][1])] for k, (a, b) in enumerate(UV)]
                        W = add(W, dw16)
                        r = div(1.0, W)
                        if self.shade == 'feedback':
                            x, z = self.feedback_block(y, x, z, dz, min(cnt, 16), t0[0], t1[0])
                            t0 = t1
                            cnt -= 16
                            if cnt <= 0:
                                break
                            continue
                        st = [((b1[0] - a1[0]) >> 4, (b1[1] - a1[1]) >> 4) for a1, b1 in zip(t0, t1)]
                        tc = [list(a) for a in t0]
                        # 0x43d0f8 / 0x43dc8e keep the blue shade in a register that is saved only when a
                        # pixel is drawn, and reload it at every sub-span: it restarts from the value of the
                        # last drawn pixel (one step behind, more after pixels that failed the z test)
                        g[2] = bsave
                        for _ in range(min(cnt, 16)):
                            if self.pixel(y, x, z, tc, g):
                                bsave = g[2]
                            for k in range(len(tc)):
                                tc[k][0] += st[k][0]
                                tc[k][1] += st[k][1]
                            z += dz
                            g = [g[k] + dg[k] for k in range(3)]
                            x += 1
                        t0 = t1
                        cnt -= 16
                        if cnt <= 0:
                            break
                else:
                    tc = [[s32(L[0][0] + fist(mul(du, pp))), s32(L[1][0] + fist(mul(dv, pp)))]
                          for (du, dv), L in zip(dset, self.L)]
                    for _ in range(cnt):
                        self.pixel(y, x, z, tc, g)
                        for k in range(len(tc)):
                            tc[k][0] += dint[k][0]
                            tc[k][1] += dint[k][1]
                        z += dz
                        g = [g[k] + dg[k] for k in range(3)]
                        x += 1
            # both fillers step the edges' x once per row (the perspective ones before drawing the span)
            self.XL = s32(self.XL + self.dXL)
            self.XR = s32(self.XR + self.dXR)
            rows -= 1
            if rows == 0:
                return
            y += 1
            self.L = [[(add(a[0], a[1]) if persp else s32(a[0] + a[1]), a[1]) for a in L] for L in self.L]
            if persp:
                self.WL = (add(self.WL[0], self.WL[1]), self.WL[1])
            self.GL = [(s32(a + d), d) for a, d in self.GL]
            self.ZL = s32(self.ZL + self.dZL)
            lc -= 1
            if lc == 0:
                lc = (self.left(persp) & 0xffffffff) >> 16
            rc -= 1
            if rc == 0:
                rc = (self.right() & 0xffffffff) >> 16


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cap')
    ap.add_argument('--mode', default='chop24')
    ap.add_argument('--diff')
    a = ap.parse_args()
    x87.MODE = a.mode
    m = Mem(a.cap + '.mem')
    R = Raster(m)
    fb0 = R.fb.copy()
    for p in m.queue():
        R.polygon(p)
    after = open(a.cap + '.after', 'rb').read()
    fb1 = np.frombuffer(after, np.uint32, 64000, 0).reshape(200, 320)
    zb1 = np.frombuffer(after, np.uint16, 64000, 0x3e800).reshape(200, 320)
    changed = ((fb1 ^ fb0) & 0xffffff != 0).sum()
    d24 = ((R.fb ^ fb1) & 0xffffff) != 0
    d32 = (R.fb != fb1)
    dzb = (R.zb != zb1)
    print('stats', R.stats)
    print('pixels changed by the flush %d; model differs at %d pixels (%d counting the top byte), z-buffer at %d'
          % (changed, d24.sum(), d32.sum(), dzb.sum()))
    if a.diff:
        from PIL import Image

        def rgb(b):
            return np.stack([(b >> 16) & 255, (b >> 8) & 255, b & 255], -1).astype(np.uint8)
        img = np.concatenate([rgb(fb1), rgb(R.fb), (np.stack([d24, dzb, d32], -1) * 255).astype(np.uint8)], 1)
        Image.fromarray(img).resize((960 * 2, 400)).save(a.diff)


if __name__ == '__main__':
    main()
