"""Model of the metamap part's own code: the ball start positions (0x406814), the ball motion and the field
function 0x406ac0 (Wyvill soft objects on beISO's 17^3 grid), the particle emitter 0x406d48 (its rand() use).

usage: python3 metamap.py check runs/meta.dump    replay rand() and the balls from the first dump and compare every
                                                   frame's balls, coefficients and field with the emulator
"""
import pickle
import struct
import sys

import numpy as np

from fx2dlib import rep, f32z

SPEED = [rep.rdf(0x4554a0 + 4 * i) for i in range(10)]     # units per drawn frame


class Rand:
    """Watcom rand() 0x40b182: seed = seed * 0x41c64e6d + 0x3039; return (seed >> 16) & 0x7fff."""

    def __init__(self, seed):
        self.seed = seed & 0xffffffff

    def __call__(self):
        self.seed = (self.seed * 0x41c64e6d + 0x3039) & 0xffffffff
        return (self.seed >> 16) & 0x7fff


def start_balls(rnd):
    """0x406814: x = rand() % 500 - 250, y = 0, z = rand() % 500 - 250 (x drawn first)."""
    b = []
    for i in range(10):
        x = float(rnd() % 500) - 250.0
        z = float(rnd() % 500) - 250.0
        b.append([x, 0.0, z])
    return np.array(b)


def move_balls(balls, rnd):
    """The first loop of 0x406ac0: once per drawn frame."""
    for i in range(10):
        y = f32z(SPEED[i] + balls[i, 1])
        balls[i, 1] = y
        if y >= 1000.0:
            balls[i, 1] = -1000.0
        elif not y > -1000.0:
            balls[i, 1] = 1000.0
        else:
            continue
        balls[i, 0] = float(rnd() % 400)
        balls[i, 2] = float(rnd() % 400)


def coefficients(h):
    R2 = f32z(f32z(h * 0.55) * f32z(h * 0.55))
    thr = f32z(R2 * 0.999)
    A = f32z(4.0 / f32z(f32z(f32z(R2 * 9.0) * R2) * R2))
    B = f32z(17.0 / f32z(f32z(R2 * 9.0) * R2))
    C = f32z(22.0 / f32z(R2 * 9.0))
    return thr, A, B, C


def field(balls, h, step, N):
    """Sum of 1 - A d^6 + B d^4 - C d^2 (d^2 = squared distance) over the balls with d^2 < 0.999 R^2, on the grid
    from -h in steps of `step`, N + 1 points per axis, x fastest, then y, then z."""
    thr, A, B, C = coefficients(h)
    k = np.arange(N + 1)
    c = np.zeros(N + 1)
    v = -h
    for i in range(N + 1):                      # the program steps the coordinate by repeated float adds
        c[i] = v
        v = f32z(v + step)
    z, y, x = np.meshgrid(c, c, c, indexing='ij')
    s = np.zeros(x.shape)
    for bx, by, bz in balls:
        dx, dy, dz = f32z(x - bx), f32z(y - by), f32z(z - bz)
        d2 = f32z(f32z(f32z(dy * dy) + f32z(dx * dx)) + f32z(dz * dz))
        d2c = np.where(np.abs(d2) < 1e-5, f32z(1e-5), d2)
        f = f32z(f32z(f32z(1.0 - f32z(f32z(f32z(A * d2c) * d2c) * d2c)) + f32z(f32z(B * d2c) * d2c)) - f32z(C * d2c))
        s = np.where(d2 < thr, f32z(f + s), s)
    return s


def check(path):
    recs = pickle.load(open(path, 'rb'))
    rnd = None
    balls = None
    nf = 0
    for r in recs:
        if r['addr'] == 0x406ac0:
            hdr = np.frombuffer(r['iso_hdr'], '<f4')
            step, N, h = float(hdr[(0x170 - 0x160) // 4]), struct.unpack_from('<i', r['iso_hdr'], 0x178 - 0x160)[0], \
                float(hdr[(0x17c - 0x160) // 4])
            bin_ = np.frombuffer(r['balls_in'], '<f4').reshape(10, 3).astype(np.float64)
            seed = struct.unpack('<I', r['seed_in'])[0]
            if balls is None:
                balls, rnd = bin_.copy(), Rand(seed)
                print(f'field grid: step {step}, N {N}, h {h}; speeds {SPEED}')
            else:
                if rnd.seed != seed:                    # the emitter used rand() in between: follow the program
                    rnd.seed = seed
                assert np.array_equal(balls, bin_), (nf, balls, bin_)
            move_balls(balls, rnd)
        elif r['addr'] == 0x406cd8:
            bout = np.frombuffer(r['balls_out'], '<f4').reshape(10, 3).astype(np.float64)
            fprog = np.frombuffer(r['field'], '<f4').astype(np.float64).reshape(N + 1, N + 1, N + 1)
            fmod = field(balls, h, step, N)
            ok_b = np.array_equal(balls, bout)
            ok_s = struct.unpack('<I', r['seed_out'])[0] == rnd.seed
            d = np.abs(fmod - fprog)
            print(f'frame {nf}: balls {"equal" if ok_b else "DIFFER"}, seed {"equal" if ok_s else "DIFFER"}, '
                  f'field max |diff| {d.max():.3g}, cells differing {int((d > 0).sum())}, field max {fprog.max():.3f}')
            balls = bout.copy()
            nf += 1


def emit(rnd, count):
    """0x406d48's random part: per particle e1, e2, e3 (colour), three velocity components, the size."""
    out = []
    for _ in range(count):
        e = [f32z(f32z(f32z((rnd() % 1000) * 0.1) * 0.002) - 0.1) for _ in range(3)]
        col = (int(f32z(100.0 + e[0] * 128.0)), int(f32z(40.0 + e[1] * 128.0)), int(f32z(25.0 + e[2] * 128.0)))
        vel = [f32z((rnd() % 1000) * 0.5 - 250.0) for _ in range(3)]
        size = f32z((rnd() % 1000) * 0.005 + 30.0)
        out.append((col, vel, size))
    return out


def check_emitter(path):
    """For every emitter call in the dump: replay rand() from the seed at entry, count = trunc(dtn * 7), compare the
    seed at exit and the newest particle (colour, velocity, size)."""
    recs = pickle.load(open(path, 'rb'))
    cur, k, bad = {}, 0, 0
    for r in recs:
        if r['addr'] == 0x406d48:
            cur = dict(r)
        elif r['addr'] in (0x406dbb, 0x40706b) and 'em_in' in cur:
            seed_in = struct.unpack('<I', cur['seed_em_in'])[0]
            dtn = struct.unpack('<i', cur['dtn_em'])[0]
            alive_in = struct.unpack_from('<i', cur['em_in'], 0x9c)[0]
            alive_out = struct.unpack_from('<i', r['em_out'], 0x9c)[0]
            rnd = Rand(seed_in)
            made = emit(rnd, alive_out - alive_in) if alive_out > alive_in else []
            seed_ok = rnd.seed == struct.unpack('<I', r['seed_em_out'])[0]
            ok = seed_ok and alive_out - alive_in <= dtn * 7
            if made:
                h = r['head']
                col = (h[0x2e], h[0x2d], h[0x2c])
                vel = struct.unpack_from('<3f', h, 0x14)
                size = struct.unpack_from('<f', h, 0x40)[0]
                ok = ok and col == made[-1][0] and tuple(np.float32(v) for v in made[-1][1]) == vel and \
                    np.float32(made[-1][2]) == size
            bad += not ok
            if not ok or k % 20 == 0:
                print(f'emitter call {k}: dtn {dtn}, new particles {alive_out - alive_in} (alive {alive_out}), seed '
                      f'{"equal" if seed_ok else "DIFFERS"}, newest particle {"equal" if ok else "DIFFERS"}')
            cur, k = {}, k + 1
    print(f'{k} emitter calls, {bad} with differences')


def check_start(snap_path, seed_before):
    """The start positions from 0x406814, given the rand() seed before the start-up."""
    rnd = Rand(seed_before)
    return start_balls(rnd)


if __name__ == '__main__':
    if sys.argv[1] == 'check':
        check(sys.argv[2])
        check_emitter(sys.argv[2])
