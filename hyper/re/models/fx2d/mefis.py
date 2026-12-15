"""Model of the mefis part (frame routine 0x408d80, block mixer 0x4094c4, mask table from 0x408b60): two warped
grids into mefis.png and forcemao.png, chosen per pixel by halftone dot masks whose size follows a moving light.

usage: python3 mefis.py FRAME [FRAME ...]    compare capture records with the model (n = the record's counter - 1)
"""
import os
import pickle
import struct
import sys

import numpy as np
from PIL import Image

from fx2dlib import part_start, compare_records, RE, rep, texture, grid_map, to_rgb, f32z, trunc_int, capture, read_ticks, M32

HERE = os.path.dirname(os.path.abspath(__file__))
TM, PM = texture('mefis.png')
TF, PF = texture('forcemao.png')


def pal32(p):
    return p[:, 0].astype(np.uint32) | (p[:, 1].astype(np.uint32) << 8) | (p[:, 2].astype(np.uint32) << 16)


PM32, PF32 = pal32(PM), pal32(PF)


def masks():
    """0x408b60: 64 masks of 8x8 bytes (0x486df0). Mask k < 32: 1 inside the circle of radius (32 - k) * 0.17 around
    (4, 4) (pixel centres at +0.5); mask 32 + k: its complement."""
    out = np.zeros((64, 8, 8), np.uint8)
    for e in range(32, 0, -1):
        k = 32 - e
        r = f32z(f32z(f32z(e * 0.03125) * 8.0) * 0.68)
        for y in range(8):
            for x in range(8):
                dy2 = f32z(f32z(4.0 - (y + 0.5)) * f32z(4.0 - (y + 0.5)))
                d = f32z(np.sqrt(f32z(f32z(f32z(4.0 - (x + 0.5)) ** 2) + dy2)))
                inside = d < r
                out[k, y, x] = 1 if inside else 0
                out[32 + k, y, x] = 0 if inside else 1
    return out


MASKS = masks()


def grids(n):
    jj, ii = np.mgrid[-13:13, -20:21]
    d = ii * ii + jj * jj
    r = f32z(np.sqrt(d))
    # grid 1 (mefis.png)
    r2 = f32z(r * r)
    s = f32z(f32z(np.sin(f32z(r2 * 0.00034)) * 2.0) + 10.0)
    c = np.cos(f32z(r2 * 0.0013)) + 5.0
    A = f32z(ii * s)
    B = f32z(jj * f32z(c))
    th = f32z(f32z(np.sin(f32z(f32z(r * 0.7) + f32z(n * 0.022))) * 0.6) +
              f32z(np.sin(f32z(f32z(r * 0.3) + f32z(n * 0.116))) * 0.5))
    U = f32z(f32z(f32z(np.cos(th) * A) - f32z(np.sin(th) * B)) - f32z(np.cos(f32z(n * 0.006)) * 256.0))
    V = f32z(f32z(f32z(np.cos(th) * A) - f32z(np.cos(th) * B)) - f32z(np.sin(f32z(n * 0.007)) * 256.0))
    g0 = np.stack([trunc_int(f32z(U * 65536.0)) << 8, trunc_int(f32z(V * 65536.0)) << 8], -1) & M32
    # grid 2 (forcemao.png)
    fi, fj = f32z(ii), f32z(jj)
    s2 = f32z(np.sin(f32z(f32z(r * fi) * 0.001)) + 6.0)
    c2 = f32z(f32z(np.cos(f32z(f32z(r * fj) * 0.002)) * 2.0) + 14.0)
    A2 = f32z(fi * s2)
    B2 = f32z(c2 * fj)
    r3 = f32z(r * 0.3)
    w = f32z(f32z(np.sin(f32z(f32z(n * 0.004) + r3)) * 0.64) + f32z(n * 0.07))
    ph = f32z(f32z(np.sin(f32z(f32z(n * 0.003) + r3)) * 0.3) + w)
    U2 = f32z(f32z(f32z(np.cos(-ph) * A2) - f32z(np.sin(-ph) * B2)) + f32z(np.sin(f32z(n * 0.003)) * 256.0))
    V2 = f32z(f32z(f32z(np.sin(-ph) * A2) + f32z(np.cos(-ph) * B2)) + f32z(np.sin(f32z(n * 0.005)) * 256.0))
    g1 = np.stack([trunc_int(f32z(U2 * 65536.0)) << 8, trunc_int(f32z(V2 * 65536.0)) << 8], -1) & M32
    return g0.astype(np.uint64), g1.astype(np.uint64)


def levels(n):
    D = f32z(f32z(np.cos(f32z(f32z(n * 0.034) + 3.01592895)) * 15000.0) + 17000.0)
    by, bx = np.mgrid[0:200:8, 0:320:8]
    dx = f32z(f32z(bx - 160.0) + f32z(np.cos(f32z(n * 0.11)) * 100.0))
    dy = f32z(f32z(by - 100.0) + f32z(np.sin(f32z(n * 0.093)) * 90.0))
    q = f32z(D / f32z(f32z(f32z(f32z(dx * dx) + f32z(dy * dy))) + D))
    return trunc_int(f32z(q * 63.0))


def render(n):
    g0, g1 = grids(n)
    b0 = grid_map(TM, g0)
    b1 = grid_map(TF, g1)
    L = levels(n)
    m = MASKS[((L << 2) & 0xff) >> 2]                       # (25, 40, 8, 8)
    m = m.transpose(0, 2, 1, 3).reshape(200, 320)
    px = np.where(m == 1, PF32[b1], PM32[b0])
    return to_rgb(px)


def main():
    start = part_start(0x408c9c)
    if len(sys.argv) > 1 and sys.argv[1].startswith('start='):
        start = int(sys.argv.pop(1)[6:])
    compare_records('mefis', render, start, list(map(int, sys.argv[1:])))


def check(path):
    """Compare the model with grids and frame buffers dumped by run_fx2d.py with dump_2d.py."""
    recs = pickle.load(open(path, 'rb'))
    cur, k = {}, 0
    for r in recs:
        if r['addr'] not in (0x408d99, 0x409191, 0x4092e9):
            continue
        cur.update({a: b for a, b in r.items() if a not in ('addr', 'regs')})
        if r['addr'] != 0x4092e9:
            continue
        if 'n' not in cur or 'g0' not in cur:
            cur = {}
            continue
        n0, n1, n2 = (struct.unpack('<i', cur[x])[0] for x in ('n', 'n_after', 'n_end'))
        g0p = np.frombuffer(cur['g0'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        g1p = np.frombuffer(cur['g1'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        g0, g1 = grids(n0)
        fbp = np.frombuffer(cur['fb'], '<u4').reshape(240, 320)[:200]
        img = render(n0)
        fb = (img[..., 0].astype(np.uint32) << 16) | (img[..., 1].astype(np.uint32) << 8) | img[..., 2]
        print(f'frame {k}: n {n0} (after the grids {n1}, at the end {n2}): grid words differing g0 '
              f'{int((g0 != g0p).sum())} g1 {int((g1 != g1p).sum())}; texels differing g0 '
              f'{int(((g0 >> 24) != (g0p >> 24)).sum())} g1 {int(((g1 >> 24) != (g1p >> 24)).sum())};'
              f' frame: {int((fb != fbp).sum())} pixels differ')
        cur, k = {}, k + 1


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == 'check':
        check(sys.argv[2])
    else:
        main()
