"""Model of tvfin's particles (emitter 0x404670, default step 0x413a44) checked against a hooked run.

The hook 'tv_emit' (hooks_b.py) saves, at the emitter's entry of every drawn frame, the rand() seed, the refreshes
since the last frame, the camera matrix and position, the physics globals and every particle of the system (the
state after the previous frame's step). For each pair of consecutive records the model emits this frame's
particles from the seed, steps all of them, and compares with the next record's particles.

usage (inside the toolbox, from hyper/re):
  python3 models/scenes-b/check_particles.py models/scenes-b/runs/tvfin.hk.pkl
"""
import pickle
import struct
import sys

import numpy as np


class Rand:
    """Watcom's rand() (0x40b182): seed = seed * 1103515245 + 12345; (seed >> 16) & 0x7fff."""

    def __init__(self, seed):
        self.s = seed

    def __call__(self):
        self.s = (self.s * 0x41c64e6d + 0x3039) & 0xffffffff
        return (self.s >> 16) & 0x7fff


def f32(x):
    return np.float32(x)


def unpack(b):
    nxt, prev = struct.unpack_from('<II', b, 0)
    pos = np.array(struct.unpack_from('<3f', b, 8), np.float32)
    vel = np.array(struct.unpack_from('<3f', b, 0x14), np.float32)
    acc = np.array(struct.unpack_from('<3f', b, 0x20), np.float32)
    bb, gg, rr = b[0x2c], b[0x2d], b[0x2e]
    life0, life = struct.unpack_from('<ii', b, 0x30)
    mass, inv, size = struct.unpack_from('<3f', b, 0x38)
    return dict(pos=pos, vel=vel, acc=acc, rgb=(rr, gg, bb), life0=life0, life=life, mass=mass, inv=inv, size=size)


def emit(rec, rnd):
    """The particles the emitter makes in this frame (in creation order)."""
    cam = struct.unpack('<12f', rec['cam'])
    rows = np.array(cam[:9], np.float32).reshape(3, 3)
    campos = np.array(cam[9:12], np.float32)
    up = rows[1] * f32(15)
    right = rows[0] * f32(15)
    corners = [campos - up, campos + up, campos - right, campos + right]
    fwd = rows[2]
    n = int(rec['dt'] * 2.0)
    out = []
    for k in range(min(n, rec['maxc'] - rec['count'])):
        a, b, c = [f32((rnd() % 1000) * 0.1 * 0.002 - 0.1) for _ in range(3)]
        rgb = tuple(min(255, max(0, int(f32(v0 + x * 128)))) for v0, x in ((5, a), (64, b), (50, c)))
        vel = np.array([f32((rnd() % 256) * 0.001953125 + (float(fwd[i]) - 0.25)) for i in range(3)], np.float32)
        s = f32(1 + (rnd() % 1000) * 0.04)
        vel = vel * s
        mass = f32((rnd() & 0xffff) * (1 / 65536.0) + 4.1)
        out.append(dict(pos=corners[k & 3].copy(), vel=vel, acc=np.zeros(3, np.float32), rgb=rgb, life0=120,
                        life=120, mass=mass, inv=f32(1 / float(mass)), size=2.0))
    return out


def step(p, rec):
    """0x413a44 for one particle; returns False if it dies."""
    p['life'] -= rec['dt']
    if p['life'] <= 0:
        return False
    drag, wx, wy, wz, gx, gy, gz = struct.unpack('<7f', rec['phys'])
    dt = struct.unpack('<f', rec['fdt'])[0]
    a = np.array([gx, gy, gz], np.float32) + p['acc']
    p['vel'] = p['vel'] + a * f32(dt)
    p['vel'] = p['vel'] + (np.array([wx, wy, wz], np.float32) - p['vel']) * f32(drag) * f32(p['inv'])
    p['pos'] = p['pos'] + p['vel'] * f32(dt) + f32(0.5) * a * f32(dt) * f32(dt)
    return True


def main():
    recs = [r for r in pickle.load(open(sys.argv[1], 'rb')) if r['kind'] == 'tv_emit']
    worst = dict(pos=0.0, vel=0.0, rgb=0, life=0, count=0, mass=0.0)
    checked = 0
    for r0, r1 in zip(recs, recs[1:]):
        rnd = Rand(r0['seed'])
        new = emit(r0, rnd)
        cur = [unpack(b) for _, b in r0['parts']]
        lst = list(reversed(new)) + cur                 # new particles are linked at the head
        lst = [p for p in lst if step(p, r0)]
        got = [unpack(b) for _, b in r1['parts']]
        if len(got) != len(lst):
            worst['count'] += 1
            continue
        for m, g in zip(lst, got):
            worst['pos'] = max(worst['pos'], float(np.abs(m['pos'] - g['pos']).max()))
            worst['vel'] = max(worst['vel'], float(np.abs(m['vel'] - g['vel']).max()))
            worst['rgb'] = max(worst['rgb'], max(abs(x - y) for x, y in zip(m['rgb'], g['rgb'])))
            worst['life'] = max(worst['life'], abs(m['life'] - g['life']))
            worst['mass'] = max(worst['mass'], abs(float(m['mass']) - g['mass']))
        checked += 1
    print('frame pairs checked', checked, 'of', len(recs) - 1)
    print('largest differences:', worst)
    dts = [r['dt'] for r in recs]
    print('refreshes per drawn frame:', {d: dts.count(d) for d in sorted(set(dts))})
    cnt = [r['count'] for r in recs]
    print('particles alive: min %d max %d last %d' % (min(cnt), max(cnt), cnt[-1]))


if __name__ == '__main__':
    main()
