"""Model of the 2D field backgrounds of fil (0x40822c + 0x4084a8) and blob (0x408738 + 0x408ac8).

Each frame: the poles move (cosines of t = [0x45db9c], refreshes since the part's start), a 41 x 26 grid (every 8
pixels, x = 0..320, y = 0..200) gets texture coordinates U, V (8.24 fixed point, texel units) and a shade W, the grid
mapper 0x417db4 draws the 256 x 256 indexed texture into an 8-bit 320 x 200 buffer with 8 x 8 cells, and 0x417d0c
turns the indices into 32-bit colour with the shade table of grid 0 (palette * shade >> 7, shade 0..63).

The x87 runs with precision control 24 bits and rounding control "chop" (set by main, 0x40c010 + 0x400112), so every
add / sub / mul / div result is truncated to a 24-bit mantissa, and fistp truncates. chop24() models that.

usage (inside the toolbox, from hyper/re):
  python3 models/scenes-b/field.py fil T OUT.png      the picture area (320 x 200) at t = T
  python3 models/scenes-b/field.py blob T OUT.png
In Python: field.render('fil', t, tex, pal) -> 200 x 320 x 3 uint8 (R, G, B)
"""
import math
import os
import struct
import sys

import numpy as np
from fractions import Fraction as Fr

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', '..')))


def chop24(x):
    """Truncate a double to a 24-bit mantissa toward zero (x87 PC = 24 bits, RC = chop). Exact for a double x;
    for an operation whose exact result is not a double use the helpers below."""
    x = np.asarray(x, dtype=np.float64)
    m, e = np.frexp(x)                     # x = m * 2**e, 0.5 <= |m| < 1
    m = np.trunc(m * (1 << 24)) / (1 << 24)
    return np.ldexp(m, e)


def chopq(q):
    """Fraction -> float truncated toward zero to 24 significant bits (exact)."""
    if q == 0:
        return 0.0
    neg = q < 0
    a = -q if neg else q
    n, d = a.numerator, a.denominator
    s = 23 - (n.bit_length() - d.bit_length())
    while True:
        m = (n << s) // d if s >= 0 else n // (d << -s)
        if m >= 1 << 24:
            s -= 1
        elif m < 1 << 23:
            s += 1
        else:
            break
    v = math.ldexp(m, -s)
    return -v if neg else v


def toward0(c):
    """The next 24-bit value toward zero."""
    m, e = np.frexp(c)
    m = (np.trunc(m * (1 << 24)) - np.sign(m)) / (1 << 24)
    return np.ldexp(m, e)


def add24(a, b):
    """chop24 of the exact a + b (a, b doubles), using the TwoSum error term."""
    a = np.asarray(a, np.float64)
    b = np.asarray(b, np.float64)
    s = a + b
    bb = s - a
    err = (a - (s - bb)) + (b - bb)
    c = chop24(s)
    fix = (c == s) & (err != 0) & (np.sign(err) != np.sign(s))
    return np.where(fix, toward0(c), c)


def mul24(a, b):
    """chop24 of the exact a * b, for a double constant b (the product may need more than 53 bits)."""
    a = np.asarray(a, np.float64)
    p = a * b
    c = chop24(p)
    out = np.array(c, dtype=np.float64)
    for idx in zip(*np.nonzero(np.atleast_1d(c == p))):
        av = float(np.atleast_1d(a)[idx]) if a.ndim else float(a)
        q = Fr(av) * Fr(b)
        v = chopq(q)
        if out.ndim:
            out[idx] = v
        else:
            out = np.array(v)
    return out


def inv24(d):
    """chop24 of the exact 1 / d."""
    d = np.asarray(d, np.float64)
    r = 1.0 / d
    c = chop24(r)
    fix = (c == r) & (np.abs(d * r) > 1.0)      # d * r is exact (24 x 24 bits): r is above the true 1 / d
    return np.where(fix, toward0(c), c)


def f32(v):
    """A float constant as the program stores it (dword)."""
    return float(np.float32(v))


PI = math.pi                               # the double at 0x450c86 / 0x450d1a


def Q(*terms):
    """chop24 of an exact sum of doubles (e.g. t + 1300 + 40), in the order the code adds them."""
    acc = Fr(terms[0])
    for x in terms[1:]:
        acc = Fr(chopq(acc + Fr(x)))
    return float(acc)


def M(a, b):
    return chopq(Fr(a) * Fr(b))


def wave(arg, k, amp, off):
    """chop24(chop24(cos(chop24(arg * k)) * amp) + off): one coordinate of a pole."""
    x = M(arg, k)
    return chopq(Fr(M(math.cos(x), amp)) + Fr(off))


def strength(arg, k, amp, off):
    """cos(arg * k) * amp * 2^24 + off."""
    x = M(arg, k)
    return chopq(Fr(M(M(math.cos(x), amp), 16777216.0)) + Fr(off))


def poles_fil(t):
    """Two poles (x, y, s): the records at 0x45560c (0x40822c)."""
    kx = M(f32(0.0212), PI)                    # 0x455614 * pi, kept as a double [ebp-0x58]
    ky = M(f32(0.0301), PI)                    # 0x455618 * pi
    return [
        (wave(Q(t, 1300.0, 40.0), kx, 40.0, 160.0), wave(Q(t, 1030.0, 40.0), ky, 40.0, 100.0),
         strength(float(t + 200), 0.02, 150.0, -150.0)),
        (wave(Q(t, 1300.0, 20.0), kx, 40.0, 160.0), wave(Q(t, 1030.0, 20.0), ky, 40.0, 100.0),
         strength(float(t), 0.03, 180.0, -140.0)),
    ]


def poles_blob(t):
    """Four poles: the records at 0x455644 (0x408738)."""
    k0x = M(f32(0.0212), PI)                   # 0x45564c * pi
    k0y = M(f32(0.0301), PI)                   # 0x455650 * pi
    k2x = M(f32(0.0492), PI)                   # 0x455684 * pi
    k2y = M(f32(0.0334), PI)                   # 0x455688 * pi
    t82 = Q(t, 0.82)
    return [
        (wave(Q(t, 1300.0), k0x, 35.0, 100.0), wave(Q(t, 1030.0), k0y, 30.0, 100.0), strength(t82, 0.043, 130.0, -150.0)),
        (wave(Q(t, 1300.0, -0.2), k0x, 35.0, 140.0), wave(Q(t, 1030.0, -0.2), k0y, 30.0, 100.0),
         strength(float(t), 0.06, 100.0, -120.0)),
        (wave(Q(t, 120.0), k2x, 35.0, 180.0), wave(Q(t, 710.0), k2y, 30.0, 100.0), strength(t82, 0.043, 130.0, -140.0)),
        (wave(Q(t, 120.0, -0.2), k2x, 35.0, 220.0), wave(Q(t, 710.0, -0.2), k2y, 30.0, 100.0),
         strength(float(t), 0.06, 105.0, -120.0)),
    ]


def grid(kind, poles):
    """U, V, W (26 x 41, already << 8, as uint32) as 0x40822c / 0x408738 store them."""
    ys, xs = np.mgrid[0:26, 0:41]
    X = (xs * 8).astype(np.float64)
    Y = (ys * 8).astype(np.float64)
    u = np.zeros(X.shape)
    v = np.zeros(X.shape)
    w = np.full(X.shape, 4194303.0 if kind == "fil" else 3145727.0)   # fil: float 0x4a7ffffc; blob: double 0x4147ffff80000000
    for px, py, ps in poles:
        dx = add24(X, -px)
        dy = add24(Y, -py)
        d2 = add24(add24(chop24(dx * dx), chop24(dy * dy)), 500.0)
        inv = inv24(d2)
        u = add24(chop24(chop24(dx * ps) * inv), u)
        v = add24(chop24(chop24(dy * ps) * inv), v)
        if kind == 'fil':
            f = mul24(add24(d2, 200.0), 7.142857142857143e-05)     # (d2 + 200) / 14000 (double 0x450ce6)
        else:
            f = mul24(d2, 6.666666666666667e-05)                    # d2 / 15000 (double 0x450da2)
        w = np.where(f < 1.0, chop24(w * f), w)
    U = add24(xs * 524288.0, u)
    V = add24(ys * 524288.0, v)
    if kind == 'blob':
        w = np.where(w >= 2048.0, w, 2048.0)           # floor (double 0x40a0000000000000)
    Ui = (np.trunc(U).astype(np.int64) << 8) & 0xffffffff
    Vi = (np.trunc(V).astype(np.int64) << 8) & 0xffffffff
    Wi = (np.trunc(w).astype(np.int64) << 8) & 0xffffffff
    return Ui.astype(np.uint32), Vi.astype(np.uint32), Wi.astype(np.uint32)


def s32(a):
    a = np.asarray(a, dtype=np.int64) & 0xffffffff
    return np.where(a >= 0x80000000, a - (1 << 32), a)


def mapper(U, V, tex):
    """0x417db4: 40 x 25 cells of 8 x 8, edges stepped before each line, 8.8 steps per pixel."""
    out = np.zeros((200, 320), np.uint8)
    U = U.astype(np.int64)
    V = V.astype(np.int64)
    for i in range(40):
        for j in range(25):
            L, LV = U[j, i], V[j, i]
            dL = s32(U[j + 1, i] - U[j, i]) >> 3
            dLV = s32(V[j + 1, i] - V[j, i]) >> 3
            R, RV = U[j, i + 1], V[j, i + 1]
            dR = s32(U[j + 1, i + 1] - U[j, i + 1]) >> 3
            dRV = s32(V[j + 1, i + 1] - V[j, i + 1]) >> 3
            for k in range(8):
                R = (R + dR) & 0xffffffff
                RV = (RV + dRV) & 0xffffffff
                L = (L + dL) & 0xffffffff
                LV = (LV + dLV) & 0xffffffff
                su = s32(R - L) >> 19
                sv = s32(RV - LV) >> 19
                cu = L >> 16
                cv = LV >> 16
                p = np.arange(8)
                uu = ((cu + p * su) >> 8) & 255
                vv = ((cv + p * sv) >> 8) & 255
                out[8 * j + k, 8 * i:8 * i + 8] = tex[vv * 256 + uu]
    return out


def shade(idx, W, pal):
    """0x417fb2 with the table of 0x417bd4: colour = palette * s >> 7, s = shade bits 24..31."""
    out = np.zeros((200, 320, 3), np.uint8)
    W = W.astype(np.int64)
    for i in range(40):
        for j in range(25):
            L = W[j, i]
            dL = s32(W[j + 1, i] - W[j, i]) >> 3
            R = W[j, i + 1]
            dR = s32(W[j + 1, i + 1] - W[j, i + 1]) >> 3
            for k in range(8):
                R = (R + dR) & 0xffffffff
                L = (L + dL) & 0xffffffff
                st = s32(R - L) >> 19
                c = L >> 16
                p = np.arange(8)
                s = ((c + p * st) >> 8) & 255
                ix = idx[8 * j + k, 8 * i:8 * i + 8]
                col = (pal[ix].astype(np.int64) * s[:, None]) >> 7      # pal rows are (R, G, B)
                out[8 * j + k, 8 * i:8 * i + 8] = col & 255
    return out


def texture(kind):
    import io
    import files
    from PIL import Image
    im = Image.open(io.BytesIO(files.read('FIL.PNG' if kind == 'fil' else 'blob.png')))
    tex = np.array(im).reshape(-1).astype(np.int64)
    pal = np.array(im.getpalette()[:768]).reshape(-1, 3)
    pal = np.vstack([pal, np.zeros((256 - len(pal), 3), int)])
    return tex, pal


def render(kind, t, tex=None, pal=None, grids=None):
    if tex is None:
        tex, pal = texture(kind)
    poles = poles_fil(t) if kind == 'fil' else poles_blob(t)
    U, V, W = grids if grids is not None else grid(kind, poles)
    idx = mapper(U, V, tex)
    return shade(idx, W, pal)


if __name__ == '__main__':
    from PIL import Image
    kind, t, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    Image.fromarray(render(kind, t)).save(out)
