"""Models of the 3D parts' own screen effects, checked against buffer dumps of scene_hooks.py (check_post.py).

distort(src, amp, p0, p1)         0x100b5 as parts 3 and 5 call it: 2 x 2 blocks moved by two sine waves
sine_table()                      the 1,024-entry table [0x6291c] parts 3 and 5 build (0x15e1c / 0x16354)
line(buf, x0, y0, x1, y1, col)    0x145f4: the clipped Bresenham line with a 5-pixel plus pen (part 7's wireframe)
feedback(src, blocks, table)      0x169b0: part 7's zoom / smear / fade of the whole screen
feedback_blocks(), fade_table()   the two tables part 7 builds (0x16720 .. 0x1679d, 0x167ac .. 0x16825)

Buffers are flat uint8 arrays; for line() and feedback() they are part 7's whole 0x14000-byte allocations with the
picture at offset ORG = 0x280 (two rows of margin before row 0).
"""
import math

import numpy as np

W, H = 320, 200
ORG = 0x280


def sine_table():
    """[0x6291c]: 1,024 int16, entry k = trunc(sin(2k * pi / 256) * 256) (fsin, 0x1f3d0 truncates)."""
    s = np.empty(1024, np.int32)
    for k in range(1024):
        s[k] = math.trunc(math.sin(2 * k * 3.141592654 * 0.00390625) * 256)   # the double at 0x3a3e1 is 3.141592654
    return s


def tab_y():
    """[0x62a5c]: 200 bytes, entry i = 100 - |i - 100|."""
    return np.array([100 - abs(i) for i in range(-100, 100)], np.int32)


def tab_x():
    """[0x62908]: 320 bytes, entry i = 160 - |i - 160|."""
    return np.array([160 - abs(i) for i in range(-160, 160)], np.int32)


def _i16(v):
    v = np.asarray(v, np.int64) & 0xffff
    return np.where(v >= 0x8000, v - 0x10000, v)


def distort(src, amp, p0, p1, S=None):
    """0x100b5: dst 2 x 2 block (2 * x2, 2 * y2) = src 2 x 2 block at the same place + int16(dy * 320 + dx), with
    dy = high word of S[p0 + x2] * int16(TY[2 * y2] * amp), dx = high word of TX[2 * x2] * int16(S[(p1 + 2 * y2) & 255] * amp)
    (signed 16 x 16 -> 32-bit products, high word = floor(product / 65536))."""
    S = sine_table() if S is None else np.asarray(S, np.int64)
    TY, TX = tab_y(), tab_x()
    x2 = np.arange(160)
    y2 = np.arange(100)
    A = _i16(TY[2 * y2] * amp)                                  # per row pair
    B = _i16(S[(p1 + 2 * y2) & 255] * amp)                      # per row pair
    dy = (S[p0 + x2][None, :] * A[:, None]) >> 16               # (100, 160)
    dx = (TX[2 * x2][None, :] * B[:, None]) >> 16
    off = _i16(dy * 320 + dx)
    base = (2 * y2[:, None] * W + 2 * x2[None, :]) + off        # source offset of each block's top-left pixel
    flat = np.asarray(src, np.uint8).reshape(-1)
    out = np.empty((H, W), np.uint8)
    for oy, ox in ((0, 0), (0, 1), (1, 0), (1, 1)):
        out[oy::2, ox::2] = flat[base + oy * W + ox]
    return out


def _tdiv(a, b):
    """idiv: quotient truncated toward zero"""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


def line(buf, x0, y0, x1, y1, col, org=ORG):
    """0x145f4(x0 = EAX, y0 = EDX, x1 = EBX, y1 = ECX, colour on the stack) into the flat buffer buf (picture at org)."""
    xa, ya, xb, yb = x0, y0, x1, y1
    if ya > yb:
        xa, ya, xb, yb = x1, y1, x0, y0
    if yb < 0 or ya > 199:
        return
    dy, dx = yb - ya, xb - xa
    if ya < 0:
        xa -= _tdiv(ya * dx, dy)
        ya = 0
    if yb > 199:
        xb -= _tdiv((yb - 199) * dx, dy)
        yb = 199
    if xb < xa:
        xl, yl, xr, yr = xb, yb, xa, ya
    else:
        xl, yl, xr, yr = xa, ya, xb, yb
    if xr < 0 or xl > 318:
        return
    ddx, ddy = xr - xl, yr - yl
    if xl < 0:
        yl -= _tdiv(xl * ddy, ddx)
        xl = 0
    if xr > 318:
        yr -= _tdiv((xr - 318) * ddy, ddx)
        xr = 318
    step = 320
    ady = yl - yr
    if ady < 0:
        step, ady = -320, -ady
    adx = xr - xl
    p = org + yr * 320 + xr
    if adx > ady:
        err, n = adx >> 1, adx
        while n > 0:
            n -= 1
            p -= 1
            for q in (p, p + 1, p + 2, p + 0x141, p - 0x13f):
                buf[q] = col
            err -= ady
            if err <= 0:
                p += step
                err += adx
    else:
        if ady < 0:
            return
        err, n = ady >> 1, ady
        while n > 0:
            n -= 1
            for q in (p, p + 1, p - 1, p + 320, p - 320):
                buf[q] = col
            p += step
            err -= adx
            if err <= 0:
                p -= 1
                err += ady


def feedback_blocks():
    """[0x6290c]: 160 pairs (A, B) for the 16 x 10 blocks of 20 x 20 pixels (bx = 0..15, by = 0..9, row by row):
    A = by * 6400 + bx * 20 (the block's offset), B = 320 * (5 - by) + (7 - bx) (where it reads from, relative)."""
    out = []
    for j in range(-5, 5):
        for i in range(-7, 9):
            out += [(j + 5) * 0x1900 + 20 * (i + 7), -j * 320 - i]
    return np.array(out, np.int64)


def fade_table():
    """[0x628e8]: 32,768 words, entry hi << 8 | lo = max(hi - 5, 0) << 8 | max(lo - 5, 0)."""
    n = np.arange(32768)
    hi, lo = n >> 8, n & 0xff
    return (np.maximum(hi - 5, 0) << 8) | np.maximum(lo - 5, 0)


def feedback(src, blocks=None, table=None, dst=None, org=ORG):
    """0x169b0: every 20 x 20 block of the new picture is read from the old one shifted by (7 - bx, 5 - by) pixels;
    each pair of pixels (a little-endian word) is averaged with the pair one row up and one pixel to the right
    (16-bit add, >> 1, & 0x7f7f) and both bytes go down by 5 (clamped at 0) through the table."""
    blocks = feedback_blocks() if blocks is None else blocks
    table = fade_table() if table is None else table
    src = np.asarray(src, np.uint8)
    dst = np.zeros_like(src) if dst is None else dst.copy()
    r = np.arange(20)[:, None] * 320
    c = np.arange(0, 20, 2)[None, :]
    for i in range(160):
        A, B = int(blocks[2 * i]), int(blocks[2 * i + 1])
        s = org + A + B + r + c
        d = org + A + r + c
        w0 = src[s].astype(np.int64) | (src[s + 1].astype(np.int64) << 8)
        w1 = src[s - 0x13f].astype(np.int64) | (src[s - 0x13e].astype(np.int64) << 8)
        ax = (((w0 + w1) & 0xffff) >> 1) & 0x7f7f
        v = table[ax]
        dst[d] = v & 0xff
        dst[d + 1] = v >> 8
    return dst
