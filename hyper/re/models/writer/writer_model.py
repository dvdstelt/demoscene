"""Python model of the writer's per-frame draw 0x405a48 (and everything it calls), for checking notes-writer.md.

Given the memory at the entry of 0x405a48 (a reader function) and the frame buffer, `Writer(rd).run(fb)` returns the
frame buffer after the call and the memory writes the call makes (alpha bytes, sprite positions, counters, the rand()
seed). check_writer.py runs it inside the emulator on every call and compares.

The FPU runs with control word 0x1c7f (24-bit precision, rounding toward zero): every arithmetic result is chopped to
a float32 (f32c) and every fistp truncates (int()).
"""
import struct

import numpy as np

TABLE = 0x454dec          # 43 sprites of 36 bytes: name, mask name, x, y, flags, alpha, mode, free, jitter
BITMAPS = 0x47b0c0        # beBITMAP *pic[43]
ALPHA = 0x47b218          # uint8 alpha[43]
TASKS = 0x47b2b0          # task *task[43]
HEAD, TAIL = 0x47b35c, 0x47b360
G = dict(flash_count=0x47b060, flash_colour=0x47b064, flash_mode=0x47b068, noise_rem=0x47b06c,
         noise_tot=0x47b070, gl_rem=0x47b074, gl_tot=0x47b078, gl_mod=0x47b07c, shx_rem=0x47b080,
         shx_tot=0x47b084, shx_amp=0x47b088, shy_rem=0x47b08c, shy_tot=0x47b090, shy_amp=0x47b094,
         flash_dur=0x454de4, noise_level=0x454de8)
SEED = 0x4557f4
DT, DTSEC = 0x498948, 0x498944
M64 = 0x498a18            # uint8 [a * 256 + v] = a * v >> 6 for a < 64 (row 64 on: another table)
RECIP = 0x4b9218          # float 1/n
SCRATCH = 0x4981c8        # pointer to the scratch buffer the glitch blurs into
FB_W, FB_H = 320, 240


def f32c(x):
    """Round a double toward zero to float32 precision (the FPU's 24-bit precision with RC = chop)."""
    if x == 0 or x != x:
        return float(x)
    b = struct.unpack('<Q', struct.pack('<d', x))[0]
    b &= ~((1 << 29) - 1)
    return struct.unpack('<d', struct.pack('<Q', b))[0]


def fist(x):
    return int(x)              # fistp with RC = chop


def m256(a, v):
    """The 256 x 256 table at 0x4a9218: a * v >> 8 (checked against the snapshot by tables.py)."""
    return (a * v) >> 8


class Writer:
    def __init__(self, rd):
        self.rd = rd
        self.w = {}                # memory writes: addr -> bytes
        self.seed = self.u32(SEED)
        self.rand_calls = 0
        self.log = []

    # memory with an overlay of this call's writes
    def mem(self, a, n):
        b = bytearray(self.rd(a, n))
        for k, v in self.w.items():
            if a - len(v) < k < a + n:
                for j, x in enumerate(v):
                    if a <= k + j < a + n:
                        b[k + j - a] = x
        return bytes(b)

    def u32(self, a): return struct.unpack('<I', self.mem(a, 4))[0]
    def i32(self, a): return struct.unpack('<i', self.mem(a, 4))[0]
    def f32(self, a): return struct.unpack('<f', self.mem(a, 4))[0]
    def u8(self, a): return self.mem(a, 1)[0]
    def wi32(self, a, v): self.w[a] = struct.pack('<i', v)
    def wf32(self, a, v): self.w[a] = struct.pack('<f', v)
    def wu8(self, a, v): self.w[a] = bytes([v & 0xff])

    def rand(self):
        self.seed = (self.seed * 0x41c64e6d + 0x3039) & 0xffffffff
        self.rand_calls += 1
        return (self.seed >> 16) & 0x7fff

    def bitmap(self, p):
        w, h, n, fmt, bpp, data, pal = struct.unpack('<7I', self.mem(p, 28))
        return dict(w=w, h=h, n=n, fmt=fmt, bpp=bpp, data=data, pal=pal)

    # ---------------------------------------------------------------- 0x405a48
    def run(self, fb):
        fb = fb.copy()
        dt = self.i32(DT)
        t = self.u32(TAIL)
        while t:
            cnt = (self.i32(t + 0x10) + dt) & 0xffffffff
            self.w[t + 0x10] = struct.pack('<I', cnt)
            fn = self.u32(t + 0x20)
            i = self.i32(t + 0xc)
            if fn:
                self.log.append((i, fn))
                {0x405bf8: self.sprite, 0x405f64: self.photo, 0x405fa8: self.fade_in,
                 0x406070: self.fade_out}[fn](fb, i, t)
            t = self.u32(t + 4)
        g = {k: self.i32(a) for k, a in G.items() if k not in ('noise_level',)}
        self.wi32(G['flash_count'], g['flash_count'] + dt)
        for k in ('shx_rem', 'shy_rem', 'gl_rem', 'noise_rem'):
            self.wi32(G[k], g[k] - dt)
        cnt, dur = g['flash_count'] + dt, g['flash_dur']
        f = 1.0 if cnt > dur else f32c(cnt / dur)
        a = fist(f32c(f * 255.5))
        mode, colour = g['flash_mode'], g['flash_colour'] & 0xffffffff
        n = FB_W * FB_H
        if mode == 6 or mode == 7:
            b = 255 - a if mode == 6 else a
            if b == 0:
                fb[:] = colour
            elif 0 < b < 255:
                fb = self.blend_colour(fb, b, colour)
        if g['noise_rem'] - dt > 0:
            r = self.rand() % 7
            a = fist(f32c(self.f32(G['noise_level']) * 255.5))
            pic = self.bitmap(self.u32(BITMAPS + 4 * (7 + r)))
            src = np.frombuffer(self.mem(pic['data'], 64000 * 4), '<u4')
            fb[:64000] = self.blend(fb[:64000], src, a)
            self.log.append(('noise', r, a))
        self.w[SEED] = struct.pack('<I', self.seed)
        return fb

    # full-screen blends (0x418e4c, 0x418ebf); the top byte is left as it comes out
    @staticmethod
    def chan(px, s): return (px >> s) & 0xff

    def blend(self, dst, src, a):
        out = np.zeros_like(dst)
        for s in (0, 8, 16):
            out |= ((m256(a, self.chan(src, s)) + m256(255 - a, self.chan(dst, s))) & 0xff) << s
        return out

    def blend_colour(self, fb, a, colour):
        out = np.zeros_like(fb)
        for s in (0, 8, 16):
            out |= ((m256(a, self.chan(fb, s)) + m256(255 - a, (colour >> s) & 0xff)) & 0xff) << s
        return out

    # ---------------------------------------------------------------- 0x405f64, 0x405fa8, 0x406070
    def photo(self, fb, i, t):
        a = self.u8(ALPHA + i)
        pic = self.bitmap(self.u32(BITMAPS + 4 * i))
        src = np.frombuffer(self.mem(pic['data'], FB_W * FB_H * 4), '<u4')
        fb[:] = self.blend(fb, src, a)

    def copy(self, fb, i):
        pic = self.bitmap(self.u32(BITMAPS + 4 * i))
        fb[:] = np.frombuffer(self.mem(pic['data'], FB_W * FB_H * 4), '<u4')

    def fade_in(self, fb, i, t):
        cnt, dur = self.i32(t + 0x10), self.f32(t + 0x14)
        alpha = self.f32(TABLE + 36 * i + 0x14)
        if float(cnt) > dur:
            a = fist(f32c(alpha * 255.5))
        else:
            a = fist(f32c(f32c(f32c(alpha * 255.5) * cnt) / dur))
        self.wu8(ALPHA + i, a)
        if a == 0:
            return
        if a < 255:
            self.photo(fb, i, t)
        else:
            self.copy(fb, i)

    def fade_out(self, fb, i, t):
        cnt, dur = self.i32(t + 0x10), self.f32(t + 0x14)
        alpha = self.f32(TABLE + 36 * i + 0x14)
        s = 255.0 if float(cnt) > dur else f32c(f32c(cnt * 255.5) / dur)
        a = fist(f32c(alpha * f32c(255.5 - s)))
        self.wu8(ALPHA + i, a)
        if a <= 0:
            return
        if a < 255:
            self.photo(fb, i, t)
        else:
            self.copy(fb, i)

    # ---------------------------------------------------------------- 0x405bf8
    def sprite(self, fb, i, t):
        e = TABLE + 36 * i
        g = {k: self.i32(a) for k, a in G.items() if k not in ('noise_level',)}
        v = 0.0
        dx = dy = None
        if g['shx_rem'] <= 0:
            dx = 0.0
        elif g['shx_tot'] > 0:
            r = self.rand() % (2 * g['shx_amp']) - g['shx_amp']
            dx = f32c(r * f32c(g['shx_rem'] / g['shx_tot']))
            v = f32c(f32c(g['shx_rem'] * 0.25) / g['shx_tot'])
        if g['shy_rem'] > 0:
            if g['shy_tot'] > 0:
                r = self.rand() % (2 * g['shy_amp']) - g['shy_amp']
                dy = f32c(r * f32c(g['shy_rem'] / g['shy_tot']))
                v = f32c(f32c(f32c(g['shy_rem'] * 0.25) / g['shy_tot']) + v)
        else:
            dy = 0.0
        assert dx is not None and dy is not None, 'shake with zero duration'
        alpha = f32c(self.f32(e + 0x14) * f32c(1.0 - v))
        jit = self.i32(e + 0x20)
        if jit:
            r1 = self.rand() % jit
            dx = f32c(f32c(r1 + f32c(-jit * 0.5)) + dx)
            r2 = self.rand() % jit
            dy = f32c(f32c(r2 + f32c(-jit * 0.5)) + dy)
            r3 = self.rand() % 256
            alpha = f32c(f32c(f32c(f32c(r3 * 0.00390625) * 0.2) + 0.9) * alpha)
        dts = self.f32(DTSEC)
        x = f32c(f32c(self.f32(t + 0x18) * dts) + self.f32(e + 8))
        y = f32c(f32c(dts * self.f32(t + 0x1c)) + self.f32(e + 0xc))
        self.wf32(e + 8, x)
        self.wf32(e + 0xc, y)
        px, py = f32c(x + dx), f32c(y + dy)
        bm = self.bitmap(self.u32(BITMAPS + 4 * i))
        data = None
        if g['gl_rem'] > 0 and jit:
            r = self.rand() % g['gl_mod']
            k = fist(f32c(f32c(g['gl_rem'] * r) / (g['gl_tot'] + 1)))
            data = self.blur(bm, k)
            self.log.append(('glitch', i, k))
        self.log.append(('sprite', i, px, py, alpha))
        self.scaled(fb, bm, px, py, alpha, self.i32(e + 0x10), self.i32(e + 0x18), data)

    def blur(self, bm, k):
        """0x4191c4 with 0x42cac0: horizontal box blur of the index rows, radius min(k, w / 2 - 1)."""
        w, h = bm['w'], bm['h']
        src = np.frombuffer(self.mem(bm['data'], w * h), np.uint8).reshape(h, w)
        r = (w >> 1) - 1
        if k <= r:
            r = k
        if r <= 0:
            return src.copy()
        assert bm['fmt'] == 2
        recip = struct.unpack('<400f', self.mem(RECIP, 1600))
        wmid = f32c(1.0 / f32c(f32c(r * 2.0) + 1.0))
        out = np.zeros_like(src)
        n = 2 * r + 1
        for yy in range(h):
            s = [int(c) for c in src[yy]]
            o = []
            S = sum(s[0:r + 1])
            e = r + 1
            for j in range(r):
                o.append(fist(f32c(S * recip[e])) & 0xff)
                S += s[e]
                e += 1
            for j in range(w - 2 * r - 1):
                val = f32c(S * wmid)
                S += s[e] - s[e - n]
                e += 1
                o.append(fist(val) & 0xff)
            for j in range(r + 1):
                val = f32c(S * recip[2 * r + 1 - j])
                S -= s[e - n]
                e += 1
                o.append(fist(val) & 0xff)
            out[yy] = o
        return out

    # ---------------------------------------------------------------- 0x425738 and its fillers
    def scaled(self, fb, bm, x, y, alpha, flags, mode, data=None, scale=1.0):
        w, h = float(bm['w']), float(bm['h'])
        hw = f32c(f32c(w * scale) * 0.5)
        x0, x1 = f32c(x - hw), f32c(x + hw)
        hh = f32c(f32c(h * scale) * 0.5)
        y0, y1 = f32c(y - hh), f32c(y + hh)
        tw = f32c(f32c(bm['w'] - 0.5) * 65536.0)
        th = f32c(f32c(bm['h'] - 0.5) * 65536.0)
        u0, u1, v0, v1 = 0.0, tw, 0.0, th
        L, T, R, B = -0.5, -0.5, 319.5, 199.5
        if x0 >= R or x1 <= L or y0 >= B or y1 <= T:
            return
        if x0 < L:
            u0 = f32c(f32c(f32c(f32c(L - x0) / f32c(x1 - x0)) * f32c(u1 - u0)) + u0)
            x0 = L
        if x1 > R:
            u1 = f32c(u0 + f32c(f32c(f32c(R - x0) / f32c(x1 - x0)) * f32c(u1 - u0)))
            x1 = R
        if y0 < T:
            v0 = f32c(f32c(f32c(f32c(T - y0) / f32c(y1 - y0)) * f32c(v1 - v0)) + v0)
            y0 = T
        if y1 > B:
            v1 = f32c(v0 + f32c(f32c(f32c(B - y0) / f32c(y1 - y0)) * f32c(v1 - v0)))
            y1 = B
        ddx, ddy = f32c(x1 - x0), f32c(y1 - y0)
        if ddx < 1e-6 or ddy < 1e-6:
            return
        U, V = fist(u0), fist(v0)
        du, dv = f32c(f32c(u1 - u0) / ddx), f32c(f32c(v1 - v0) / ddy)
        DU, DV = fist(du), fist(dv)
        X0, X1 = fist(f32c(x0 * 65536.0)), fist(f32c(x1 * 65536.0))
        Y0, Y1 = fist(f32c(y0 * 65536.0)), fist(f32c(y1 * 65536.0))
        sx = ((X0 + 0xffff) & ~0xffff) - X0
        sy = ((Y0 + 0xffff) & ~0xffff) - Y0
        U += fist(f32c(sx / 65536.0 * du))
        V += fist(f32c(sy / 65536.0 * dv))
        xs, ys = (X0 + 0xffff) >> 16, (Y0 + 0xffff) >> 16
        width = ((X1 + 0xffff) >> 16) - xs
        rows = ((Y1 + 0xffff) >> 16) - ys
        if width == 0 or rows == 0:
            return
        bw = bm['w']
        cols = (U + np.arange(width, dtype=np.int64) * DU) >> 16
        trow = (V + np.arange(rows, dtype=np.int64) * DV) >> 16
        idx = trow[:, None] * bw + cols[None, :]
        n = int(idx.max()) + 1
        fmt = bm['fmt']
        if data is not None:
            tex = data.reshape(-1)
        elif fmt == 2:
            tex = np.frombuffer(self.mem(bm['data'], n), np.uint8)
        else:
            tex = np.frombuffer(self.mem(bm['data'], n * 4), '<u4')
        texel = tex[idx]
        view = fb.reshape(FB_H, FB_W)[ys:ys + rows, xs:xs + width]
        if flags == 1 and fmt == 8:                       # 0x436a39: colour key 0
            m = texel != 0
            view[m] = texel[m]
            return
        assert flags == 2 and fmt == 2, (flags, fmt)
        A = fist(f32c(alpha * 64.0))
        table = np.frombuffer(self.mem(M64 + (A & 0xff) * 256, 256), np.uint8).astype(np.uint32)
        m = texel != 0
        d = view.astype(np.int64)
        out = d.copy()
        if mode & 4:
            add = table[texel].astype(np.int64)
            if mode & 8:                                  # 0x436ff8: subtract the index
                for s in (0, 8, 16):
                    c = np.maximum(((d >> s) & 0xff) - add, 0)
                    out = (out & ~(0xff << s)) | (c << s)
                out &= 0xffffff
            else:                                         # 0x436ecc: add the index
                for s in (0, 8, 16):
                    c = np.minimum(((d >> s) & 0xff) + add, 255)
                    out = (out & ~(0xff << s)) | (c << s)
        else:                                             # 0x436d6c: add the palette colour
            pal = np.frombuffer(self.mem(bm['pal'], 1024), np.uint8).reshape(256, 4).astype(np.int64)
            for s, ch in ((0, 0), (8, 1), (16, 2)):
                add = table[pal[texel, ch]].astype(np.int64)
                c = np.minimum(((d >> s) & 0xff) + add, 255)
                out = (out & ~(0xff << s)) | (c << s)
        view[m] = (out[m] & 0xffffffff).astype(np.uint32)
