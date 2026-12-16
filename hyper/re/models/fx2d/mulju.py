"""Model of the mulju part (frame routine 0x404f28, grid generator 0x404c24): two warped grids into mulju00a.png
and mulju00b.png, added with a shade grid.

usage: python3 mulju.py FRAME [FRAME ...]    compare capture records with the model (n = the record's counter - 1)
       python3 mulju.py check runs/x.dump     compare with grids and frame buffers dumped by run_fx2d.py
"""
import os
import pickle
import struct
import sys

import numpy as np
from PIL import Image

from fx2dlib import (part_start, compare_records, RE, rep, texture, table_half, grid_map, combine2, to_rgb,
                     f32z, trunc_int, capture,
                     read_ticks, M32)

HERE = os.path.dirname(os.path.abspath(__file__))
TA, PA = texture('mulju00a.png')
TB, PB = texture('mulju00b.png')
TABA, TABB = table_half(PA), table_half(PB)


def _sqrt_table():
    """The 4096 mantissas at 0x490140 (built at start-up near 0x4097e0), read from a snapshot once and cached."""
    path = os.path.join(HERE, 'runs', 'sqrt_table.npy')
    if not os.path.exists(path):
        snaps = sorted(f for f in os.listdir(os.path.join(RE, 'snaps')) if f.endswith('.snap'))
        mem = pickle.load(open(os.path.join(RE, 'snaps', snaps[-1]), 'rb'))['mem']
        os.makedirs(os.path.dirname(path), exist_ok=True)
        np.save(path, np.frombuffer(mem, '<u4', 4096, 0x490140).copy())
    return np.load(path)


SQRT = _sqrt_table()


def fsqrt_table(x):
    """The table square root of 0x404d80: exponent halved, 11 + 1 bits of the argument index 4096 mantissas
    (0x490140, built at start-up)."""
    b = np.asarray(x, np.float32).view(np.uint32).astype(np.int64)
    e = ((((2 * b) & M32) - 0x7f000000) & M32)
    e = ((e ^ 0x80000000) - 0x80000000) >> 2
    e = ((e + 0x3f800000) & 0x7f800000)
    idx = (b & 0xfff000) >> 12
    return (e | SQRT[idx].astype(np.int64)).astype(np.uint32).view(np.float32).astype(np.float64)


def grids(n):
    jj, ii = np.mgrid[-13:13, -20:21]
    x = f32z(ii + 0.5)
    y = f32z(jj + 0.5)
    a = f32z(n * rep.rdf(0x4506a9))
    sa, ca = f32z(np.sin(a)), f32z(np.cos(a))
    phi = np.arctan2(x, y)                                   # 0x417d81 = fpatan of (st0 = x, st1 = y)
    phi3 = f32z(phi * 3.0)
    q = f32z(np.sin(f32z(f32z(n * 0.1) + phi3)) + 2.5)
    rho = f32z(f32z(np.cos(f32z(f32z(phi * 2.0) + f32z(n * 0.04))) * 1.5) + q)
    U = f32z(rho * f32z(f32z(x * ca) - f32z(y * sa)))
    V = f32z(f32z(f32z(x * sa) + f32z(y * ca)) * rho)
    S = f32z(f32z(f32z(5.0 - rho) * 20.0) * 256.0 * 256.0)
    g0 = np.stack([trunc_int(f32z(U * 327680.0)) << 8, trunc_int(f32z(V * 327680.0)) << 8], -1) & M32
    r = fsqrt_table(f32z(f32z(x * x) + f32z(y * y)))
    U2 = f32z(f32z(np.cos(f32z(f32z(n * 0.03) + phi3)) * 2.0) * r)
    V2 = f32z(f32z(np.sin(f32z(f32z(r * 0.3) + f32z(n * 0.07))) * f32z(r * 4.0)) + f32z(f32z(n * rho) * 0.01))
    L1 = f32z(f32z(f32z(np.sin(f32z(f32z(n * 0.03) + f32z(x * 0.1)))) + 1.0) * 0.2)
    L = f32z(f32z(f32z(np.cos(f32z(f32z(n * 0.07) + f32z(y * 0.2))) + 1.0) * 0.2) + L1)
    sh = f32z(f32z(f32z(f32z(L * 40.0) * 256.0) * 256.0) + f32z(S * L))
    sh = np.where(sh < 65536.0, 65536.0, np.where(sh > 4128768.0, 4128768.0, sh))
    g1 = np.stack([trunc_int(f32z(U2 * 196608.0)) << 8, trunc_int(f32z(V2 * 196608.0)) << 8], -1) & M32
    gs = (trunc_int(sh) << 8) & M32
    return g0.astype(np.uint64), g1.astype(np.uint64), gs.astype(np.uint64)


def render(n):
    g0, g1, gs = grids(n)
    return to_rgb(combine2(TABA, TABB, grid_map(TA, g0), grid_map(TB, g1), gs))


def main():
    start = part_start(0x404b44)
    if len(sys.argv) > 1 and sys.argv[1].startswith('start='):
        start = int(sys.argv.pop(1)[6:])
    compare_records('mulju', render, start, list(map(int, sys.argv[1:])))


def check(path):
    """Compare the model with grids and frame buffers dumped by run_fx2d.py with dump_2d.py."""
    recs = pickle.load(open(path, 'rb'))
    cur, k = {}, 0
    for r in recs:
        if r['addr'] not in (0x404f2d, 0x404f32, 0x404f89):
            continue
        cur.update({a: b for a, b in r.items() if a not in ('addr', 'regs')})
        if r['addr'] != 0x404f89:
            continue
        if 'n' not in cur or 'g0' not in cur:
            cur = {}
            continue
        n0, n1 = struct.unpack('<i', cur['n'])[0], struct.unpack('<i', cur['n_after'])[0]
        g0p = np.frombuffer(cur['g0'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        g1p = np.frombuffer(cur['g1'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        shp = np.frombuffer(cur['shade'], '<u4').reshape(26, 41).astype(np.uint64)
        g0, g1, gs = grids(n0)
        fbp = np.frombuffer(cur['fb'], '<u4').reshape(240, 320)[:200]
        img = combine2(TABA, TABB, grid_map(TA, g0), grid_map(TB, g1), gs)
        imgp = combine2(TABA, TABB, grid_map(TA, g0p), grid_map(TB, g1p), shp)
        print(f'frame {k}: n {n0}{" (counter moved to %d during the grids)" % n1 if n1 != n0 else ""}: grid words '
              f'differing g0 {int((g0 != g0p).sum())} g1 {int((g1 != g1p).sum())} shade {int((gs != shp).sum())};'
              f' texels differing g0 {int(((g0 >> 24) != (g0p >> 24)).sum())} g1 {int(((g1 >> 24) != (g1p >> 24)).sum())}'
              f' levels {int(((gs >> 24) != (shp >> 24)).sum())}; frame: model {int((img != fbp).sum())},'
              f' from the program grids {int((imgp != fbp).sum())} pixels differ')
        cur, k = {}, k + 1


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == 'check':
        check(sys.argv[2])
    else:
        main()
