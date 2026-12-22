"""The parts' 3D engine in integers, as in the program (notes-engine.md), and part 03's object scene drawn with it.

usage (in fashion/re, inside the toolbox): python3 -B models/engine/engine.py [FRAME ...]
Draws part 03's frames FRAME (numbers of the part's drawn frames, default a few) and compares them with the capture
(dump/full.*): prints the number of pixels that differ.
"""
import struct
import sys

import numpy as np

sys.path.insert(0, '.')
from sheet import open_frames  # noqa: E402

s16 = lambda v: ((np.asarray(v) + 0x8000) & 0xffff) - 0x8000


class Library:
    """the shared routines' tables, read from a part's image"""

    def __init__(self, img, sine, persp, squares):
        w = lambda a, n, t=np.int16: np.frombuffer(img, t, n, a).astype(np.int64)
        self.sin, self.persp = w(sine, 1280), w(persp, 2129)
        self.sq = w(squares - 2046, 2032, np.uint16)
        self.div = {}

    def angles(self, abc):
        return [(int(self.sin[(x & 0x7fe) >> 1]), int(self.sin[((x & 0x7fe) >> 1) + 256])) for x in abc]

    def rotate(self, v, abc, pre, post):
        (sa, ca), (sb, cb), (sc, cc) = self.angles(abc)
        t4, t5 = s16(sa * sb >> 12), s16(sb * ca >> 12)
        hi = lambda a, b: int(a) * int(b) >> 16
        m = [[hi(cb, cc), hi(cc, t4) - hi(ca, sc), hi(cc, t5) + hi(sa, sc)],
             [hi(cb, sc), hi(t4, sc) + hi(ca, cc), hi(t5, sc) - hi(sa, cc)],
             [-sb >> 4, hi(sa, cb), hi(ca, cb)]]
        x, y, z = (s16(v[:, i] + pre[i]) for i in range(3))
        out = [s16((s16(y + r[0]) * s16(x + r[1]) >> 8) + (-(x * y) >> 8) + (-r[0] * r[1] >> 8) + (z * r[2] >> 8) + p)
               for r, p in zip(m, post)]
        return np.stack(out, 1)

    def project(self, p, cx, cy):
        r = self.persp[np.clip(p[:, 2] + 0x4000, 0, 0x4280) >> 3]
        x, y = p[:, 0] * r >> 16, p[:, 1] * r >> 16
        return np.stack([x + cx, y - (y >> 3) + cy], 1)

    def env(self, n2, abc, axes):
        """texture coordinates: n2 = the normals' table offsets (2 * component)"""
        (sa, ca), (sb, cb), (sc, cc) = [(s >> 4, c >> 4) for s, c in self.angles(abc)]
        rows = []
        for ax in axes:
            x, y, z = ax
            f = lambda i, a, j, b: s16((i * a >> 8) + (j * b >> 8))
            g = lambda i, a, j, b: s16((i * a >> 8) - (j * b >> 8))
            x, y = f(y, sc, x, cc), g(y, cc, x, sc)            # back through c, b, a
            x, z = g(x, cb, z, sb), f(x, sb, z, cb)
            y, z = f(z, sa, y, ca), g(z, ca, y, sa)
            rows.append([int(x), int(y), int(z)])
        out = []
        for r in rows:
            s = sum(self.sq[r[i] - (n2[:, i] >> 1) + 1023] for i in range(3))
            out.append((s & 0xffff) >> 8)
        return np.stack(out, 1)

    def faces(self, v, scr, idx, near=640, far=-0x4000, win=(0, 319, 0, 199)):
        """the visible faces, farthest first: (face, y order, long edge slope)"""
        vis = []
        for i in range(len(idx) - 1, -1, -1):
            f = idx[i]
            X, Y = scr[f, 0], scr[f, 1]
            if X.min() > win[1] or X.max() < win[0] or Y.min() > win[3] or Y.max() < win[2]:
                continue
            o = front(X, Y)
            if o is None:
                continue
            z = v[f, 2]
            q = int(z[1] >> 2)                                    # added to z2 as well (0x13ea6)
            zavg = int(z[0] >> 1) + q + ((q + int(z[2])) >> 2)
            if zavg < far or zavg > near:
                continue
            vis.append((zavg, i) + o)
        vis.sort(key=lambda t: t[0])                              # stable, as the radix sort
        return vis

    def slope(self, d, h):                                        # divTable: ((d << 8) << 8) / h, low word of the quotient
        q = abs(int(d) << 8) * 1 // max(h, 1)
        return int(s16(q if d >= 0 else -q))


def cdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def front(X, Y):
    """sorts the vertices by y; returns (order, slope of the long edge, side) or None for a face that is not drawn"""
    X, Y = [int(x) for x in X], [int(y) for y in Y]
    lo, hi = (0, 1) if Y[0] <= Y[1] else (1, 0)
    if Y[2] < Y[lo]:
        lo = 2
    elif Y[2] > Y[hi]:
        hi = 2
    mid = 3 - lo - hi if lo != hi else None
    h = Y[hi] - Y[lo]
    if h == 0 or mid is None:
        return None
    slope = cdiv((X[hi] - X[lo]) << 8, h)
    h1, h2 = Y[mid] - Y[lo], Y[hi] - Y[mid]
    xl = X[lo] if h1 == 0 else X[hi] if h2 == 0 else (h1 * slope >> 8) + X[lo]
    side = (hi - lo) % 3 == 1                                      # the long edge's direction in the face's vertex order
    w = xl - X[mid] if side else X[mid] - xl
    return ((lo, mid, hi), slope, side, w) if w > 0 else None


def triangle(lib, buf, X, Y, uv, face, tex, win=(0, 319, 0, 199)):
    """the filler: x edges in 8.8, the texture coordinates follow the right edge, and every row uses the same list of
    texel offsets counted from its right end (the program patches it into its unrolled pixel loop)"""
    (lo, mid, hi), slope, side, w = face
    X, Y = [int(x) for x in X], [int(y) for y in Y]
    if w > 300 or Y[hi] - Y[lo] > 300:
        return
    h1, h2 = Y[mid] - Y[lo], Y[hi] - Y[mid]
    U = [[int(c) for c in uv[k]] for k in (lo, mid, hi)]
    SL = lib.slope
    along = [SL(U[2][i] - U[0][i], h1 + h2) for i in range(2)]        # texture slopes of the long edge
    if h1 == 0:
        at_mid = U[0]
    elif h2 == 0:
        at_mid = U[2]
        along = [SL(U[2][i] - U[0][i], h1) for i in range(2)]
    else:
        at_mid = [((along[i] * h1 >> 8) + U[0][i]) & 0xff for i in range(2)]
    d = [(at_mid[i] - U[1][i]) if side else (U[1][i] - at_mid[i]) for i in range(2)]      # left to right at the middle
    dx = [SL(v, w) for v in d]
    k = np.arange(320)                                                # offset of the texel k pixels left of the right end
    off = [((((-(d[i] & 0xff)) & 0xff) << 8) + 0x20 + (w - k) * dx[i] >> 8) & 0xff for i in range(2)]
    off = off[0] | off[1] << 8
    e1 = cdiv((X[mid] - X[lo]) << 8, h1) if h1 else 0
    e2 = cdiv((X[hi] - X[mid]) << 8, h2) if h2 else 0
    s1 = along if side else [SL(U[1][i] - U[0][i], h1) if h1 else 0 for i in range(2)]
    s2 = along if side else [SL(U[2][i] - U[1][i], h2) if h2 else 0 for i in range(2)]
    xl = xr = X[lo] << 8
    t = [(c << 8) + 0x20 for c in U[0]]
    if not h1:
        xl, xr = (X[mid] << 8, xr) if side else (xl, X[mid] << 8)
        t = t if side else [(c << 8) + 0x20 for c in U[1]]
    y = Y[lo]
    seg = [(h1, e1, s1), (h2 + 1, e2, s2)] if h2 else [(h1 + 1, e1, s1)]
    for rows, e, st in seg:
        dl, dr = (e, slope) if side else (slope, e)
        for _ in range(rows):
            if win[2] <= y <= win[3]:
                a, b = xl >> 8, xr >> 8
                if 0 <= b - a <= 318:
                    u, v = t[0] >> 8 & 0xff, t[1] >> 8 & 0xff
                    cut = 0
                    if b > win[1]:                                    # the right end moves to the window's edge
                        cut = win[1] - b
                        u, v = (u + (dx[0] * cut >> 8)) & 0xff, (v + (dx[1] * cut >> 8)) & 0xff
                        b = win[1]
                    xs = np.arange(max(a, win[0]), b + 1)
                    if len(xs):
                        buf[y, xs] = tex[((v << 8 | u) + off[b - xs]) & 0xffff]
            xl += dl
            xr += dr
            t = [c + q for c, q in zip(t, st)]
            y += 1


class Object:
    """an object as a part's image has it (addresses of the vertices, output, normals and faces)"""

    def __init__(self, img, nv, nf, verts, out, normals, faces):
        self.v = np.frombuffer(img, np.int16, 3 * nv, verts).reshape(-1, 3).astype(np.int64)
        self.n2 = np.frombuffer(img, np.int32, 3 * nv, normals).reshape(-1, 3).astype(np.int64)
        f = np.frombuffer(img, np.uint32, 4 * nf, faces).reshape(-1, 4)[:, :3].astype(np.int64)
        self.f = (f - out) // 8


def part03(img, t, lib):
    """a frame of part 03's object scene for its countdown value t ([0x16dcb]): palette indices, 200 x 320"""
    u32 = lambda a: struct.unpack_from('<I', img, a)[0]
    u16 = lambda a: struct.unpack_from('<H', img, a)[0]
    V, O, F, N = (u32(a) for a in (0xa080, 0xa084, 0xa088, 0xa08c))
    nf = u16(0xa07e)
    axes = np.frombuffer(img, np.int16, 6, 0x166d4).astype(int).reshape(2, 3)
    ang = lambda k: (k * t >> 11) & 0x7fe
    n1, n2 = 0x1ce, 0xc
    whole = Object(img, n1 + n2, nf, V, O, N, F)
    a1, a2 = [ang(k) for k in (0x1e, 0x1000, 0xbb8)], [ang(k) for k in (0x960, 0x190, 0x1f4)]
    pre = [struct.unpack_from('<h', img, 0x10e00 + 2 * i)[0] for i in range(3)]
    p1 = lib.rotate(whole.v[:n1], a1, pre, [s16(k * t >> 11) for k in (-0x3ac, 0x254, 0x1b8)])
    p2 = lib.rotate(whole.v[n1:], a2, pre, [s16(k * t >> 11) for k in (0x8c0, 0x3d4, -0x500)])
    p = np.concatenate([p1, p2])
    uv = np.concatenate([lib.env(whole.n2[:n1], a1, axes), lib.env(whole.n2[n1:], a2, axes)])
    scr = lib.project(p, u16(0x10e0c), 0x42)
    # materials: {faces, pointer to the pointer to the texture}; the texture copies hold these two 256 x 195 maps
    mats = [struct.unpack_from('<II', img, 0x16db3 + 8 * k) for k in range(2)]
    maps = {0x16dc3: 0x27254, 0x16dc7: 0x33854}
    tex = {}
    for k, a in maps.items():
        tex[k] = np.concatenate([np.frombuffer(img, np.uint8, 195 * 256, a), np.zeros(61 * 256, np.uint8)])
    buf = np.zeros((200, 320), np.uint8)
    for f in lib.faces(p, scr, whole.f):
        i = f[1]
        m = 0 if i < mats[0][0] >> 4 else 1                    # (the count is a byte offset: faces * 16)
        triangle(lib, buf, scr[whole.f[i], 0], scr[whole.f[i], 1], uv[whole.f[i]], f[2:], tex[mats[m][1]])
    return buf


def main():
    img = open('unpacked/files/03.bin', 'rb').read()[0x20:]
    lib = Library(img, 0x8598, 0x8f98, 0x15ed0)
    start, step = struct.unpack_from('<II', img, 0x16dcb)
    clock = [l.split() for l in open('dump/full.clock') if l.startswith('03 ')]
    frames = open_frames('dump/full.frames')
    want = [int(a) for a in sys.argv[1:]] or [60, 150, 230, 300, 380, 430, 470]
    print('countdown from %d, %d per tick' % (start, step))
    for k in want:
        # frame k reads the timer after the vsync of frame k - 1
        ticks = int(clock[k - 1][4])
        f = int(clock[k - 1][3])
        best = None
        for t in range(max(0, start - step * (ticks + 2)), start + 1):
            if best and best[0] == 0:
                break
            if (start - t) % step and t:
                continue
            if t > start - step * (ticks - 3):
                continue
            b = part03(img, t, lib)
            for g in (f, f + 1):
                d = int((b != frames[g][6]).sum())
                if best is None or d < best[0]:
                    best = (d, t, g)
        print('frame %d: ticks %d, capture %d: %d pixels differ (t = %d, picture %d, %d drawn pixels)' % (
            k, ticks, f, best[0], best[1], best[2], int((frames[best[2]][6] != 0).sum())), flush=True)


if __name__ == '__main__':
    main()
