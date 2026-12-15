"""The continuous formulas of notes-tunnels.md (what a high-resolution remake evaluates per output pixel), at the
320 x 200 pixel centres of the original, next to the exact models.

usage: python3 cont.py [--scale N]      (N > 1 also renders the continuous version at N times the resolution)

For a few records of each part: the state after the record's callback count (models p2model / p5model), the
exact palette indices (model = capture) and the continuous indices; prints the mean absolute index difference and
writes cont_p2_<record>.png / cont_p5_<record>.png (exact | continuous, in the record's palette).
"""
import argparse
import math
import os

import numpy as np
from PIL import Image

from common import Snap, RE, HERE
import p2model
import p5model

W_RING = math.acos(1 - 20 / 2 ** 24)        # main's ring sine step (0x3a280: c1 = 2^24 - 20)
E_RING = 0.5 / (2 - 2 * math.cos(W_RING)) / 2 ** 24     # 0.0125: the recurrence's drift


def geometry(scale=1):
    """R (ring radius in table units) and the two table coordinates at the centres of a (200 s) x (320 s) grid"""
    ys, xs = np.mgrid[0:200 * scale, 0:320 * scale]
    a = 2 * ((xs + 0.5) / scale - 160.0)
    b = 4 * ((ys + 0.5) / scale - 100.0)
    e, f = E_RING, 1 + E_RING
    q = f * f - 2 * e * e
    R = (-e * (a - b) + np.sqrt(e * e * (a - b) ** 2 + q * (a * a + b * b))) / q
    th = np.arctan2(a - e * R, b + e * R) % (2 * math.pi)
    u = 256 * th / (4096 * W_RING) + R / 256                   # angle coordinate (0..254.3 per turn, + twist)
    d = (15360 / (R + 37)) % 256 / 2                           # depth coordinate after part 2's halving
    return d, u


def T(amp, phase):
    return amp * np.cos(2 * math.pi * phase / 1024)


def part2_cont(m, d, u):
    v = m.v
    t = lambda p: T(76, p)
    i0 = d - m.rot + u
    i1 = d - m.rot - u + m.dl
    B0 = (t(v['ac'] + 64 * i0) + t(v['b4'] + 32 * i0) + t(v['bc'] + 32 * i0)) / 16
    B1 = (t(v['ac'] + 32 * i1) + t(v['b4'] + 16 * i1) + t(v['bc'] + 32 * i1)) / 16
    A = (t(v['c4'] + 4 * u) + t(v['c8'] - 4 * u) + t(v['cc'] + 4 * u) + t(v['d0'] - 4 * u)) / 8
    s = A + B0 + B1
    return 63.5 - np.abs(np.mod(s, 128) - 63.5)               # the triangle 0x5da16


def ramp(n):
    E = 1500 * n * (n - 1) + n * (n - 1) * (n - 2) * (n - 3) / 4
    return np.minimum(255, E / 2 ** 22) / 4


def part5_cont(m, d, u):
    v = m.v
    t = lambda p: T(100, p)
    dl = t(v['c8'] + v['d0']) / 2
    i0 = d - m.rot + u
    i1 = d - m.rot - u + dl
    s0 = t(v['t9c'] + 8 * i0) + t(v['ta4'] + 4 * i0) + t(v['tac'] + 4 * i0)
    s1 = t(v['t9c'] + 4 * i1) + t(v['ta4'] + 8 * i1) + t(v['tac'] + 4 * i1)
    Y = np.mod(s0, 256) - 128
    X = np.mod(s1 / 2 + 128, 256) - 128
    rho = np.sqrt(X * X + Y * Y)
    return ramp(256 - rho)


def deplane(idx):
    """4 x 16000 plane bytes -> 200 x 320"""
    out = np.zeros((200, 320), idx.dtype)
    for p in range(4):
        out[:, p::4] = idx[p].reshape(200, 80)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--scale', type=int, default=1)
    a = ap.parse_args()
    d, u = geometry()
    out = os.path.join(HERE, 'runs')
    # part 2
    snap = Snap(os.path.join(RE, 'snaps', 'part_5e143.snap'))
    m = p2model.Part2(snap)
    pos = p2model.load_positions(os.path.join(HERE, 'runs', 'p2.lp'), 0, 2000)
    n = 0
    for k in (4500, 4900, 5100, 5300, 5700):
        while n < k - p2model.K0:
            n += 1
            m.callback(*pos[n])
        exact = deplane(m.indices()).astype(np.float64)
        cont = part2_cont(m, d, u)
        diff = np.abs(cont - exact)
        print('part 2 record %d (n=%d): mean |continuous - exact| = %.2f indices, %.1f%% within 2' % (
            k, n, diff.mean(), 100 * (diff <= 2).mean()))
        pal = np.frombuffer(m.palette(), np.uint8).reshape(256, 3).astype(np.float64) * 255 / 63
        img = np.hstack([pal[exact.astype(int)], pal[np.clip(np.round(cont), 0, 63).astype(int)]])
        Image.fromarray(img.astype(np.uint8)).save(os.path.join(out, 'cont_p2_%d.png' % k))
        if a.scale > 1:
            d2, u2 = geometry(a.scale)
            c2 = part2_cont(m, d2, u2)
            x = np.clip(c2, 0, 63)
            lo = np.floor(x).astype(int)
            hi = np.minimum(lo + 1, 63)
            f = (x - lo)[:, :, None]
            Image.fromarray((pal[lo] * (1 - f) + pal[hi] * f).astype(np.uint8)).save(
                os.path.join(out, 'cont_p2_%d_x%d.png' % (k, a.scale)))
    # part 5
    snap = Snap(os.path.join(RE, 'snaps', 'part_675a5.snap'))
    m = p5model.Part5(snap)
    pos, _ = p5model.load_log(os.path.join(HERE, 'runs', 'p5.lp'))
    n = 0
    for k in (9700, 10000, 10300, 10600, 11000):
        while n < k - 9458:
            n += 1
            m.callback(*pos[n])
        exact = deplane(m.indices()).astype(np.float64)
        cont = part5_cont(m, d, u)
        diff = np.abs(cont - exact)
        print('part 5 record %d (n=%d): mean |continuous - exact| = %.2f indices, %.1f%% within 2' % (
            k, n, diff.mean(), 100 * (diff <= 2).mean()))
        pal = np.frombuffer(m.palette(), np.uint8).reshape(256, 3).astype(np.float64) * 255 / 63
        img = np.hstack([pal[exact.astype(int)], pal[np.clip(np.round(cont), 0, 63).astype(int)]])
        Image.fromarray(img.astype(np.uint8)).save(os.path.join(out, 'cont_p5_%d.png' % k))
        if a.scale > 1:
            d2, u2 = geometry(a.scale)
            c2 = part5_cont(m, d2, u2)
            x = np.clip(c2, 0, 63)
            lo = np.floor(x).astype(int)
            hi = np.minimum(lo + 1, 63)
            f = (x - lo)[:, :, None]
            Image.fromarray((pal[lo] * (1 - f) + pal[hi] * f).astype(np.uint8)).save(
                os.path.join(out, 'cont_p5_%d_x%d.png' % (k, a.scale)))


if __name__ == '__main__':
    main()
