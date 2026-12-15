"""Model of the holemap part: the camera step 0x403bc4, the look-at 0x413244 / 0x4152dc, the raytrace of the grids
0x4032a4 (the surface x^2 + z^2 = 64 + 1e-5 y^4 and the sky sphere), the two grid mappings and the shaded sum.

usage: python3 holemap.py check runs/hole.dump   compare the model with a run's dumps (dump_holemap.py): camera
                                                 step, grids and frame buffer
       python3 holemap.py frame FRAME ...         compare capture records with the model run from the dumps' states
"""
import os
import pickle
import struct
import sys

import numpy as np

from fx2dlib import rep, texture, table_half, grid_map, combine2, to_rgb, f32z, trunc_int, M32

C301, C201, C02, C2_1 = rep.rdf(0x450608), rep.rdf(0x45060c), rep.rdd(0x450610), rep.rdd(0x450600)
C0002 = rep.rdf(0x4505f8)
INV2PI = rep.rdd(0x450598)            # 0.159154943...

HERE = os.path.dirname(os.path.abspath(__file__))
T0, P0 = texture('holemap0.png')
T1, P1 = texture('holemap1.png')
TAB0, TAB1 = table_half(P0), table_half(P1)

# camera-space corners (0x475c38, set by 0x402e50): top left, top right, bottom left, bottom right
CORNERS = np.array([[-1.6, 1.0, 1.2], [1.6, 1.0, 1.2], [-1.6, -1.0, 1.2], [1.6, -1.0, 1.2]])
CORNERS = f32z(CORNERS)


def lookat(pos, target, roll):
    """0x413244 then 0x4152dc: rows right, up, forward of the camera matrix (+8 .. +0x28)."""
    f = f32z(np.array(target, float) - np.array(pos, float))
    inv = f32z(1.0 / np.sqrt(f32z(f32z(f32z(f[0] * f[0]) + f32z(f[1] * f[1])) + f32z(f[2] * f[2]))))
    f = f32z(f * inv)
    h = f32z(1.0 / np.sqrt(f32z(f32z(f[0] * f[0]) + f32z(f[2] * f[2]))))
    a, b = f32z(f[0] * h), f32z(f[2] * h)
    m = [b, 0.0, -a, f32z(-a * f[1]), f32z(f32z(a * f[0]) + f32z(b * f[2])), f32z(-b * f[1]), f[0], f[1], f[2]]
    c, s = f32z(np.cos(roll)), np.sin(roll)
    r = [f32z(f32z(m[3] * s) + f32z(m[0] * c)), f32z(m[4] * s), f32z(f32z(m[2] * c) + f32z(m[5] * s)),
         f32z(f32z(m[3] * c) - f32z(m[0] * s)), f32z(m[4] * c), f32z(f32z(-m[2] * s) + f32z(m[5] * c)),
         m[6], m[7], m[8]]
    return np.array(r).reshape(3, 3)


class Camera:
    """The part's state: [0x454d80] Y (starts 600), [0x454d7c] R (300), [0x4708d8] angle a (0), [0x4708dc] roll."""

    def __init__(self):
        self.Y, self.R, self.a, self.roll = 600.0, 300.0, 0, 0.0

    def step(self, n, dt):
        """One frame: n = [0x45db9c], dt = [0x498944] (refreshes since the last frame / 70, a float)."""
        k = f32z(1.0 + f32z(n * C0002))   # fild n; fmul float 0.002; fld1; faddp  (24-bit precision)
        inc = int(trunc_int(f32z(k * C2_1)))
        self.Y = f32z(self.Y - f32z(f32z(dt * C301) * k))
        self.R = f32z(self.R - f32z(f32z(dt * C201) * k))
        self.roll = f32z(self.roll + f32z(f32z(dt * k) * C02))
        self.a = (self.a + inc) & 0x3ff
        if not self.R > 1.0:
            self.R = 1.0
        ang = f32z(f32z(self.a * np.pi) * 0.001953125)
        pos = (f32z(np.cos(ang) * self.R), self.Y, f32z(np.sin(ang) * self.R))
        target = (0.0, f32z(self.Y - 200.0), 0.0)
        return pos, target, self.roll


def solve_min_pos(coef, axis_ok):
    """Smallest positive real root below 1e11 of a4 t^4 + a3 t^3 + a2 t^2 + a1 t + a0 (per grid point), with the
    program's choice of degree (|a| > 1e-8)."""
    a4, a3, a2, a1, a0 = coef
    out = np.full(a4.shape, 1e11)
    for idx in np.ndindex(a4.shape):
        c = [a4[idx], a3[idx], a2[idx], a1[idx], a0[idx]]
        while c and abs(c[0]) <= 1e-8:
            c = c[1:]
        if len(c) < 3:
            continue
        r = np.roots(c)
        r = r[np.abs(r.imag) < 1e-6 * np.maximum(1, np.abs(r.real))].real
        r = r[(r > 0) & (r < 1e11)]
        if len(r):
            out[idx] = r.min()
    return out


def raytrace(m, eye, n):
    """0x4032a4: grids (26, 41) of the hole's (u, v), the sky's (u, v) and the shade, as the program stores them."""
    eye = np.array(eye, float)
    W = f32z(CORNERS @ m + eye)                       # m^T V + pos, stored as floats
    dl = f32z(f32z(W[2] - W[0]) * rep.rdf(0x450560))
    dr = f32z(f32z(W[3] - W[1]) * rep.rdf(0x450560))
    rows = np.arange(26)[:, None]
    L, R = W[0].copy(), W[1].copy()
    P = np.zeros((26, 41, 3))
    for j in range(26):
        st = f32z(f32z(R - L) * rep.rdf(0x450564))
        p = L.copy()
        for i in range(41):
            P[j, i] = p
            p = f32z(p + st)
        L, R = f32z(L + dl), f32z(R + dr)
    D = f32z(P - eye)
    D = f32z(D * (1.0 / np.sqrt((D * D).sum(-1)))[..., None])
    Dx, Dy, Dz = D[..., 0], D[..., 1], D[..., 2]
    Ox, Oy, Oz = eye
    a4 = 1e-5 * Dy ** 4
    a3 = 4e-5 * Dy ** 3 * Oy
    a2 = 6e-5 * Dy ** 2 * Oy ** 2 - Dx ** 2 - Dz ** 2
    a1 = 4e-5 * Dy * Oy ** 3 - 2 * Dx * Ox - 2 * Dz * Oz
    a0 = np.full(Dx.shape, 1e-5 * Oy ** 4 - Ox ** 2 - Oz ** 2 + 64)
    t = solve_min_pos((a4, a3, a2, a1, a0), None)
    tf = f32z(t)
    Hx = t * Dx + P[..., 0]                           # uses the double root
    Hy = f32z(tf * Dy + P[..., 1])                    # uses the float root
    Hz = tf * Dz + P[..., 2]
    u = trunc_int(f32z(np.arctan2(Hx, Hz) * 16777216 * INV2PI))
    r = trunc_int(f32z(np.sqrt(Hx * Hx + Hz * Hz) * 65536))
    v = (r - (n << 16)) & M32
    s = f32z(360400.0 - tf * tf - 0.8 * (eye[1] - Hy) ** 2)
    s = np.where(s > 0, s, 1.0)
    s = np.where(s >= 360000.0, 360000.0, s)
    sh = (trunc_int(s * 4128768 * rep.rdd(0x4505b8)) << 8) & M32
    sh = np.clip(sh, 0x1000000, 0x3f800000)
    g0 = np.stack([(u << 9) & M32, (v << 8) & M32], -1)
    # the sky: a ray from the grid point P with the same direction, 500 units long
    S = P + 500.0 * D
    u1 = trunc_int(np.arctan2(S[..., 0], S[..., 2]) * 16777216 * INV2PI)
    v1 = trunc_int(f32z(S[..., 1] * 256 * 256 * 256 * 0.002))
    g1 = np.stack([(u1 << 9) & M32, (v1 << 9) & M32], -1)
    return g0.astype(np.uint64), g1.astype(np.uint64), sh.astype(np.uint64), t


def render(g0, g1, sh):
    b0 = grid_map(T0, g0)
    b1 = grid_map(T1, g1)
    return combine2(TAB0, TAB1, b0, b1, sh)


def load(path):
    recs = pickle.load(open(path, 'rb'))
    frames, cur = [], {}
    for r in recs:
        cur.update({k: v for k, v in r.items() if k not in ('addr', 'regs')})
        if r['addr'] == 0x403d6b:
            frames.append(cur)
            cur = {}
    return frames


def floats(b): return np.frombuffer(b, '<f4').astype(np.float64)


def check(path):
    frames = load(path)
    cam = Camera()
    tex = lambda g: (g >> 24)
    for k, f in enumerate(frames):
        n = struct.unpack('<i', f['n'])[0]
        dt = struct.unpack('<f', f['dt'])[0]
        yr, ar = floats(f['yr']), f['aroll']
        if k == 0:                                  # take the state after the first dumped frame's step
            cam.R, cam.Y = yr[0], yr[1]
            cam.a, cam.roll = struct.unpack('<i', ar[:4])[0], struct.unpack('<f', ar[4:])[0]
            ang = f32z(f32z(cam.a * np.pi) * 0.001953125)
            pos = (f32z(np.cos(ang) * cam.R), cam.Y, f32z(np.sin(ang) * cam.R))
            target, roll = (0.0, f32z(cam.Y - 200.0), 0.0), cam.roll
        else:
            pos, target, roll = cam.step(n, dt)
        cm = floats(f['cam'])
        mat_prog, eye_prog = cm[2:11].reshape(3, 3), cm[11:14]
        mat = lookat(pos, target, roll)
        g0p = np.frombuffer(f['g0'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        g1p = np.frombuffer(f['g1'], '<u4').reshape(26, 41, 2).astype(np.uint64)
        shp = np.frombuffer(f['shade'], '<u4').reshape(26, 41).astype(np.uint64)
        g0, g1, sh, t = raytrace(mat, np.array(pos), n)       # from the model's own camera
        # the counter can advance during the raytrace: grid points from some index on use n + 1
        g0b, _, _, _ = raytrace(mat, np.array(pos), n + 1)
        dv = (tex(g0[..., 1]) != tex(g0p[..., 1])).reshape(-1)
        dvb = (tex(g0b[..., 1]) != tex(g0p[..., 1])).reshape(-1)
        cost = [int(dv[:k].sum() + dvb[k:].sum()) for k in range(1067)]
        k0 = int(np.argmin(cost))
        v_left = cost[k0]
        q0, q1, qs, _ = raytrace(mat_prog, eye_prog, n)       # from the program's camera
        q0b, _, _, _ = raytrace(mat_prog, eye_prog, n + 1)
        qv = np.concatenate([q0[..., 1].reshape(-1)[:k0], q0b[..., 1].reshape(-1)[k0:]])
        prog_cam = (int((tex(q0[..., 0]) != tex(g0p[..., 0])).sum()), int((tex(qv) != tex(g0p[..., 1].reshape(-1))).sum()),
                    int((tex(q1[..., 0]) != tex(g1p[..., 0])).sum()), int((tex(q1[..., 1]) != tex(g1p[..., 1])).sum()),
                    int(((qs >> 24) != (shp >> 24)).sum()))
        fbp = np.frombuffer(f['fb'], '<u4').reshape(240, 320)[:200].astype(np.uint64)
        img = render(g0p, g1p, shp)
        print(f'frame {k}: n {n} dtn {struct.unpack("<i", f["dtn"])[0]} | Y {cam.Y - yr[1]:+.1e} R {cam.R - yr[0]:+.1e}'
              f' a {cam.a - struct.unpack("<i", ar[:4])[0]:+d} | eye {np.abs(np.array(pos) - eye_prog).max():.1e}'
              f' mat {np.abs(mat - mat_prog).max():.1e} | texels differing: hole u '
              f'{int((tex(g0[..., 0]) != tex(g0p[..., 0])).sum())} v {int(dv.sum())}'
              f' (with n+1 from point {k0}: {v_left}) sky u {int((tex(g1[..., 0]) != tex(g1p[..., 0])).sum())}'
              f' v {int((tex(g1[..., 1]) != tex(g1p[..., 1])).sum())}'
              f' shade {int(((sh >> 24) != (shp >> 24)).sum())} | with the program camera {prog_cam}'
              f' | frame from the program grids: '
              f'{int((img != fbp).sum())} px differ')


if __name__ == '__main__':
    if sys.argv[1] == 'check':
        check(sys.argv[2])
