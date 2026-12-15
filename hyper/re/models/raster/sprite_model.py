"""Model of Hyperventilation's sprite blitter 0x425738 (engine vt+0x64 with sprite+0x2c != 0... see notes) and its
loops 0x436410..0x437123, checked against a capture of one call (plug_callcap.py on 0x425738):

    python3 sprite_model.py runs/b3083a

The sprite record (pointer in EAX):
  +0x00 image (0 = use the texture of material [+0x04]+0x24)   +0x04 material
  +0x08 centre x, +0x0c centre y (screen pixels, float)          +0x14..+0x16 colour B, G, R (bytes)
  +0x18 scale   +0x20 width   +0x24 height   +0x28 intensity (x64 = shade level)   +0x2c mode   +0x30 flags
  +0x34 u0  +0x38 v0  +0x3c u1  +0x40 v1 (fractions of the texture)
Arithmetic as x87.py (24-bit mantissa, chop)."""
import sys
import struct
import numpy as np
import x87
from x87 import add, sub, mul, div, fist
from memview import Mem

T1, T2 = 0x498a18, 0x49ca18      # [level][c] = min(level*c/64, 255) and min(level*c/32, 255), 64 rows each


def s32(a):
    a &= 0xffffffff
    return a - (1 << 32) if a & 0x80000000 else a


def sat_add(d, add_rgb):
    """The loops' saturating add on 0x00RRGGBB; returns the new dword with the top byte the loops leave."""
    r, g, b = (d >> 16) & 255, (d >> 8) & 255, d & 255
    r2, g2, b2 = r + add_rgb[0], g + add_rgb[1], b + add_rgb[2]
    top = 0xff if r2 <= 255 else 0x00
    return (top << 24) | (min(r2, 255) << 16) | (min(g2, 255) << 8) | min(b2, 255)


def blit(m, fb, fbaddr, s, log=print):
    f = lambda a: float(struct.unpack_from('<f', m.b, a)[0])
    cx, cy = f(s + 8), f(s + 0xc)
    hw = mul(mul(f(s + 0x20), f(s + 0x18)), 0.5)
    hh = mul(mul(f(s + 0x24), f(s + 0x18)), 0.5)
    x0, x1, y0, y1 = sub(cx, hw), add(cx, hw), sub(cy, hh), add(cy, hh)
    img = m.u32(s)
    if img == 0:
        tex = m.u32(m.u32(s + 4) + 0x24)
        W, H = mul(f(tex + 0x20), 65536.0), mul(f(tex + 0x24), 65536.0)
        offset, mask, pal, data = m.u32(tex + 0x1c), m.u32(tex + 0x18), m.u32(tex + 0xc), m.u32(tex + 8)
    else:
        W = mul(add(float(m.i32(img)), -0.5), 65536.0)
        H = mul(add(float(m.i32(img + 4)), -0.5), 65536.0)
        offset, mask, pal, data = 0, 0, m.u32(img + 0x18), m.u32(img + 0x14)
    u0, u1 = mul(f(s + 0x34), W), mul(f(s + 0x3c), W)
    v0, v1 = mul(f(s + 0x38), H), mul(f(s + 0x40), H)
    xmin, ymin, xmax, ymax = f(0x498978), f(0x49897c), f(0x498980), f(0x498984)
    if x0 >= xmax or x1 <= xmin or y0 >= ymax or y1 <= ymin:
        return 'culled'
    if x0 < xmin:
        u0 = add(mul(div(sub(xmin, x0), sub(x1, x0)), sub(u1, u0)), u0)
        x0 = xmin
    if x1 > xmax:
        u1 = add(u0, mul(div(sub(xmax, x0), sub(x1, x0)), sub(u1, u0)))
        x1 = xmax
    if y0 < ymin:
        v0 = add(mul(div(sub(ymin, y0), sub(y1, y0)), sub(v1, v0)), v0)
        y0 = ymin
    if y1 > ymax:
        v1 = add(v0, mul(div(sub(ymax, y0), sub(y1, y0)), sub(v1, v0)))
        y1 = ymax
    dx, dy = sub(x1, x0), sub(y1, y0)
    if dx < 1e-6 or dy < 1e-6:
        return 'empty'
    us, vs = div(sub(u1, u0), dx), div(sub(v1, v0), dy)
    ustep, vstep = fist(us), fist(vs)
    X0, X1, Y0, Y1 = (fist(mul(a, 65536.0)) for a in (x0, x1, y0, y1))
    px = s32(((X0 + 0xffff) & 0xffff0000) - X0)
    py = s32(((Y0 + 0xffff) & 0xffff0000) - Y0)
    ustart = s32(fist(u0) + fist(mul(px * (1.0 / 65536), us)))
    vstart = s32(fist(v0) + fist(mul(py * (1.0 / 65536), vs)))
    col0, row0 = s32(X0 + 0xffff) >> 16, s32(Y0 + 0xffff) >> 16
    cols = (s32(X1 + 0xffff) >> 16) - col0
    rows = (s32(Y1 + 0xffff) >> 16) - row0
    if cols == 0 or rows == 0:
        return 'empty'
    base = m.u32(0x56ae00) + row0 * 0x500 + col0 * 4
    mode = m.u32(s + 0x2c)
    rgb = (m.u8(s + 0x16), m.u8(s + 0x15), m.u8(s + 0x14))

    def px_at(row, k):
        a = base + row * 0x500 + 4 * k - fbaddr
        return a // 0x500, (a % 0x500) // 4
    if img == 0:
        if mode == 2:
            lev = fist(mul(f(s + 0x28), 64.0))
            lev = 64 if lev > 63 else lev
        elif mode not in (3, 4):
            return 'mode %d: nothing' % mode
        v = vstart
        for row in range(rows):
            acc = ustart & 0xffffffff
            ub = (ustart >> 16) & 0xff
            for k in range(cols):
                i = ((((v >> 16) & 0xff) << 8) | ub) & mask
                t = m.u8(data + (i | offset) if mode == 2 else data + offset + i)
                acc2 = acc + ((ustep << 16) & 0xffffffff)
                ub = (ub + ((ustep & 0xffffffff) >> 16) + (acc2 >> 32)) & 0xff
                acc = acc2 & 0xffffffff
                if not t:
                    continue
                yy, xx = px_at(row, k)
                d = int(fb[yy, xx])
                if mode == 3:
                    a = [m.u8(T2 + ((c >> 2) << 8) + t) for c in rgb]
                    fb[yy, xx] = sat_add(d, a)
                elif mode == 4:
                    fb[yy, xx] = sat_add(d, rgb)
                else:
                    a = [m.u8(T1 + (lev << 8) + m.u8(pal + 4 * t + o)) for o in (2, 1, 0)]
                    r = min(((d >> 16) & 255) + a[0], 255)
                    g = min(((d >> 8) & 255) + a[1], 255)
                    b = min((d & 255) + a[2], 255)
                    fb[yy, xx] = (d & 0xff000000) | (r << 16) | (g << 8) | b
            v = s32(v + vstep)
        return 'texture mode %d, %dx%d' % (mode, cols, rows)
    # image source
    w = m.i32(img)
    fmt = m.u32(img + 0xc)
    lev = fist(mul(f(s + 0x28), 64.0))
    flags = m.u8(s + 0x30)
    start = (vstart >> 16) * w + (ustart >> 16)
    strides = (w + (vstep >> 16) * w, (vstep >> 16) * w)
    vfrac = (vstart << 16) & 0xffffffff
    for row in range(rows):
        e = start
        ufrac = (ustart << 16) & 0xffffffff
        for k in range(cols):
            if fmt == 8:
                t = m.u32(data + 4 * e)
            else:
                t = m.u8(data + e)
            e_cur = e
            u2 = ufrac + ((ustep << 16) & 0xffffffff)
            e = e + ((ustep & 0xffffffff) >> 16) + (u2 >> 32)
            ufrac = u2 & 0xffffffff
            yy, xx = px_at(row, k)
            d = int(fb[yy, xx])
            if fmt == 8 and mode == 2:              # 0x436c15: zero test on this texel, colour from the next
                if t:
                    a = [m.u8(T1 + (lev << 8) + m.u8(data + 4 * e + o)) for o in (2, 1, 0)]
                    r = min(((d >> 16) & 255) + a[0], 255)
                    g = min(((d >> 8) & 255) + a[1], 255)
                    b = min((d & 255) + a[2], 255)
                    fb[yy, xx] = (r << 16) | (g << 8) | b   # top byte: leftover register bits
            elif fmt == 8 and mode == 1:
                if t:
                    fb[yy, xx] = t
            elif fmt == 8:
                fb[yy, xx] = t
            elif mode == 2 and flags & 4:            # 0x436ecc / 0x436ff8: texel index as a grey level
                if t:
                    g = m.u8(T1 + (lev << 8) + t)
                    r, gg, b = (d >> 16) & 255, (d >> 8) & 255, d & 255
                    if flags & 8:
                        fb[yy, xx] = (max(r - g, 0) << 16) | (max(gg - g, 0) << 8) | max(b - g, 0)
                    else:
                        fb[yy, xx] = sat_add(d, (g, g, g))
            elif mode == 2:                          # 0x436d6c: palette colour x level, added
                if t:
                    a = [m.u8(T1 + (lev << 8) + m.u8(pal + 4 * t + o)) for o in (2, 1, 0)]
                    r = min(((d >> 16) & 255) + a[0], 255)
                    g = min(((d >> 8) & 255) + a[1], 255)
                    b = min((d & 255) + a[2], 255)
                    fb[yy, xx] = (r << 16) | (g << 8) | b
            elif mode == 1:                          # 0x436b1d: palette copy, index 0 transparent
                if t:
                    fb[yy, xx] = m.u32(pal + 4 * t)
            else:                                    # 0x436945: palette copy
                fb[yy, xx] = m.u32(pal + 4 * t)
        c = vfrac + ((vstep << 16) & 0xffffffff)
        vfrac = c & 0xffffffff
        start += strides[0] if c >> 32 else strides[1]
    return 'image fmt %d mode %d, %dx%d' % (fmt, mode, cols, rows)


def main():
    cap = sys.argv[1]
    m = Mem(cap + '.mem')
    regs = open(cap + '.regs').read().split()
    s = int(regs[0], 16)
    fbaddr = m.u32(0x56ab9c)
    fb = np.frombuffer(m.b, np.uint32, 64000, fbaddr).reshape(200, 320).copy()
    fb0 = fb.copy()
    what = blit(m, fb, fbaddr, s)
    after = np.frombuffer(open(cap + '.after', 'rb').read(), np.uint32).reshape(200, 320)
    ch = (((after ^ fb0) & 0xffffff) != 0).sum()
    d = (((after ^ fb) & 0xffffff) != 0).sum()
    print('%s: %s; pixels changed %d, model differs at %d (24-bit), %d (32-bit)' % (cap, what, ch, d, (after != fb).sum()))


if __name__ == '__main__':
    main()
