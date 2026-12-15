"""Model of the forcemap part (frame routine 0x406528, grid generator 0x406350): renders the frame for a given
value n of the refresh counter [0x45db9c] and compares it with the reference capture.

usage: python3 forcemap.py FRAME [FRAME ...]     compare capture records with the model (searches n near the
                                                 record's counter), writes runs/forcemap_<frame>.png
"""
import os
import sys

import numpy as np
from PIL import Image

from fx2dlib import (RE, rep, texture, table_full, grid_map, combine1, to_rgb, f32z, trunc_int, capture,
                     read_ticks, M32)

PI = 3.14159265358979323846
POINTS = 0x45544c          # 3 entries of 7 floats: x, y (written), fx, fy, phase x, phase y, strength


def points(n):
    pts = []
    for e in range(3):
        b = POINTS + 0x1c * e
        fx, fy, phx, phy, k = (rep.rdf(b + 8), rep.rdf(b + 12), rep.rdf(b + 16), rep.rdf(b + 20), rep.rdf(b + 24))
        ax = f32z(f32z(n + phx) * f32z(fx * PI))
        px = f32z(f32z(np.cos(ax) * 150.0) + 160.0)
        ay = f32z(f32z(n + phy) * f32z(fy * PI))
        py = f32z(f32z(np.cos(ay) * 90.0) + 100.0)
        pts.append((px, py, k))
    return pts


def grids(n):
    j, i = np.mgrid[0:26, 0:41]
    X, Y = (8 * i).astype(np.float64), (8 * j).astype(np.float64)
    su = np.zeros(X.shape)
    sv = np.zeros(X.shape)
    shade = np.full(X.shape, 4194303.0)
    for px, py, k in points(n):
        dx = f32z(X - px)
        dy = f32z(Y - py)
        d2 = f32z(f32z(f32z(dx * dx) + f32z(dy * dy)) + 500.0)
        inv = f32z(1.0 / d2)
        su = f32z(f32z(f32z(k * dx) * inv) + su)
        sv = f32z(f32z(f32z(k * dy) * inv) + sv)
        q = f32z(f32z(d2 + 5000.0) * 6.66666666666666667e-05)
        shade = np.where(q < 1.0, f32z(shade * q), shade)
    U = f32z(i * 524288.0 + su)
    V = f32z(j * 524288.0 + sv)
    guv = np.stack([(trunc_int(U) << 8) & M32, (trunc_int(V) << 8) & M32], -1).astype(np.uint64)
    gs = ((trunc_int(shade) << 8) & M32).astype(np.uint64)
    return guv, gs


TEX, PAL = texture('forcemap.png')
TAB = table_full(PAL)


def render(n):
    guv, gs = grids(n)
    buf = grid_map(TEX, guv)
    return to_rgb(combine1(TAB, buf, gs))


def main():
    ticks = read_ticks(os.path.join(RE, 'full.ticks'))
    for f in map(int, sys.argv[1:]):
        cap = capture(f)[20:220].astype(int)
        n0 = ticks[f].refresh
        best = None
        for n in range(n0 - 3, n0 + 1):
            img = render(n)
            diff = np.abs(img.astype(int) - cap).max(-1)
            bad = int((diff > 0).sum())
            if best is None or bad < best[0]:
                best = (bad, n, img, diff)
        bad, n, img, diff = best
        print(f'record {f}: counter {n0}, best n {n}: {bad} pixels differ (of 64000), max diff {diff.max()}')
        Image.fromarray(np.concatenate([img, cap.astype(np.uint8), (np.minimum(diff, 1) * 255).astype(np.uint8)[..., None].repeat(3, -1)], 0)).save(
            os.path.join(os.path.dirname(os.path.abspath(__file__)), 'runs', f'forcemap_{f}.png'))


if __name__ == '__main__':
    main()
