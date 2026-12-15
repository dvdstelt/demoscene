"""Python model of meta1's metaballs: the field callback 0x407698 (five soft balls) and beISO's polygoniser
0x41997c / vertex routine 0x41a7fc (marching cubes with Paul Bourke's tables at 0x457d20 / 0x458120), checked
against a dump made with hooks_meta.py.

usage: python3 metaballs.py runs/meta1.meta.pkl"""
import math, os, pickle, struct, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import rep  # noqa: E402

SPD = [[struct.unpack('<i', rep.rd(t + 4 * i, 4))[0] for i in range(5)] for t in (0x455568, 0x455590, 0x4555b8)]
EDGE = [rep.rd32(0x457d20 + 4 * i) for i in range(256)]
TRI = [list(rep.rd(0x458120 + 16 * i, 16)) for i in range(256)]
# corner c of a cell at grid point (x, y, z): offsets (dx, dy, dz); field index offset dx + 17 dy + 289 dz
CORNER = [(0, 0, 1), (1, 0, 1), (1, 0, 0), (0, 0, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0), (0, 1, 0)]
EDGES = [(0, 1), (1, 2), (2, 3), (3, 0), (4, 5), (5, 6), (6, 7), (7, 4), (0, 4), (1, 5), (2, 6), (3, 7)]


def balls(angles, dt, half):
    """angles: 15 ints A[5], B[5], C[5] before the update. Returns new angles and the 5 centres."""
    A, B, C = list(angles[0:5]), list(angles[10:15]), list(angles[20:25])
    centres = []
    k = math.pi / 512
    for i in range(5):
        A[i] = (A[i] + SPD[0][i] * dt) & 1023
        B[i] = (B[i] + SPD[1][i] * dt) & 1023
        C[i] = (C[i] + SPD[2][i] * dt) & 1023
        a1 = (A[i] + B[i] + C[i]) & 1023
        a2 = (A[i] + C[i]) & 1023
        a3 = (B[i] - C[i] // 2) & 1023          # C >= 0, so C / 2 truncated is C // 2
        r = half * 0.4
        centres.append((r * math.sin(a1 * k), r * math.cos(a2 * k), r * math.sin(a3 * k)))
    return A, B, C, centres


def field(centres, half, cell, n):
    R2 = (half * 0.55) ** 2
    thr, a, b, c = R2 * 0.999, 4 / (9 * R2 ** 3), 17 / (9 * R2 ** 2), 22 / (9 * R2)
    g = -half + cell * np.arange(n + 1)
    z, y, x = np.meshgrid(g, g, g, indexing='ij')
    f = np.zeros_like(x)
    for bx, by, bz in centres:
        d2 = (x - bx) ** 2 + (y - by) ** 2 + (z - bz) ** 2
        d2 = np.where(np.abs(d2) < 1e-5, 1e-5, d2)
        f += np.where(d2 < thr, 1 - a * d2 ** 3 + b * d2 ** 2 - c * d2, 0.0)
    return f                                    # f[z, y, x]


def polygonise(F, half, cell, iso=0.12, kgrad=None):
    """F[z, y, x] with 17 points per axis. Returns vertices [(pos, normal, uv)] and faces [(i0, i1, i2)]."""
    n = F.shape[0] - 1
    kgrad = kgrad if kgrad is not None else 1 / (2 * cell)
    cache, verts, faces = {}, [], []

    def grad(p):
        x, y, z = p
        return ((F[z, y, x + 1] - F[z, y, x]) * kgrad, (F[z, y + 1, x] - F[z, y, x]) * kgrad,
                (F[z + 1, y, x] - F[z, y, x]) * kgrad)

    for z in range(n - 1):                       # only n - 1 cells per axis (the loops stop at N - 1)
        for y in range(n - 1):
            for x in range(n - 1):
                pts = [(x + dx, y + dy, z + dz) for dx, dy, dz in CORNER]
                val = [F[p[2], p[1], p[0]] for p in pts]
                cube = sum(1 << i for i in range(8) if val[i] < iso)
                if EDGE[cube] == 0:
                    continue
                ev = {}
                for e in range(12):
                    if not EDGE[cube] & (1 << e):
                        continue
                    ia, ib = EDGES[e]
                    key = (min(pts[ia], pts[ib]), max(pts[ia], pts[ib]))
                    if key not in cache:
                        pa, pb = pts[ia], pts[ib]
                        mu = (iso - val[ia]) / (val[ib] - val[ia])
                        pos = tuple(-half + cell * (pa[i] + mu * (pb[i] - pa[i])) for i in range(3))
                        ga, gb = grad(pa), grad(pb)
                        nrm = [ga[i] + mu * (gb[i] - ga[i]) for i in range(3)]
                        ln = math.sqrt(sum(v * v for v in nrm))
                        nrm = tuple(v / ln for v in nrm)
                        u = 4 + 4 * math.atan2(pos[2], pos[0]) / math.pi
                        v = 4 + 4 * math.atan2(pos[2], pos[1]) / math.pi
                        cache[key] = len(verts)
                        verts.append((pos, nrm, (u, v)))
                    ev[e] = cache[key]
                t = TRI[cube]
                for i in range(0, 15, 3):
                    if t[i] == 0xff:
                        break
                    faces.append((ev[t[i + 2]], ev[t[i + 1]], ev[t[i]]))
    return verts, faces


def main():
    recs = pickle.load(open(sys.argv[1], 'rb'))
    last_in = None
    worst_f = worst_p = worst_n = worst_uv = 0.0
    nchk = 0
    for r in recs:
        if r['kind'] == 'field_in':
            last_in = r
        elif r['kind'] == 'poly' and last_in is not None:
            raw = r['raw']
            cell, = struct.unpack_from('<f', raw, 0x170)
            n, = struct.unpack_from('<I', raw, 0x178)
            half, = struct.unpack_from('<f', raw, 0x17c)
            isolevel, = struct.unpack_from('<f', raw, 0x174)
            kgrad, = struct.unpack_from('<f', raw, 0x1d0)
            ang = struct.unpack('<30I', last_in['angles'])
            A, B, C, centres = balls(ang, last_in['dt'], half)
            got_c = [struct.unpack_from('<3f', r['balls'], 0x50 + 12 * i) for i in range(5)]
            for cm, cg in zip(centres, got_c):
                for i in range(3):
                    worst_p = max(worst_p, abs(cm[i] - cg[i]))
            F = field(centres, half, cell, n)
            G = np.frombuffer(r['field'], '<f4').reshape(n + 1, n + 1, n + 1)
            worst_f = max(worst_f, float(np.max(np.abs(F - G))))
            verts, faces = polygonise(G.astype(np.float64), half, cell, isolevel, kgrad)
            nv = len(r['verts']) // 76
            nf = len(r['faces']) // 0x38
            assert (nv, nf) == (len(verts), len(faces)), ((nv, nf), (len(verts), len(faces)))
            for k, (pos, nrm, uv) in enumerate(verts):
                vr = r['verts'][76 * k:76 * (k + 1)]
                gp = struct.unpack_from('<3f', vr, 4)
                gn = struct.unpack_from('<3f', vr, 0x40)
                guv = struct.unpack_from('<2f', vr, 0x28)
                worst_p = max(worst_p, max(abs(gp[i] - pos[i]) for i in range(3)))
                worst_n = max(worst_n, max(abs(gn[i] - nrm[i]) for i in range(3)))
                worst_uv = max(worst_uv, max(abs(guv[i] - uv[i]) for i in range(2)))
            for k, (i0, i1, i2) in enumerate(faces):
                fr = r['faces'][0x38 * k:0x38 * (k + 1)]
                ptr = struct.unpack_from('<3I', fr, 4)
                idx = tuple((p - r['varr']) // 76 for p in ptr)
                assert idx == (i0, i1, i2), (k, idx, (i0, i1, i2))
            nchk += 1
            print(f"frame {r['frame']}: {nv} vertices, {nf} faces")
    print(f'checked {nchk} frames: field {worst_f:.3g}, positions {worst_p:.3g}, normals {worst_n:.3g}, '
          f'uv {worst_uv:.3g} (largest absolute differences); vertex order and faces identical')


if __name__ == '__main__':
    main()
