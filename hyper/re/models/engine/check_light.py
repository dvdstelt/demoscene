"""Check the light model (beMESH vtable +0x20 = 0x4292c8 and +0x24 = 0x4293e8, notes-engine.md section 8.3):
run the original scene update 0x414148 on a snapshot's memory at a keyframe, then recompute the colour of every
polygon it put into the lists from the scene's lights, ambient and distance cue, and compare.

usage (inside the toolbox, from hyper/re):
  python3 models/engine/check_light.py snaps/f5412.snap [frame]
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import emu  # noqa: E402
from check_mesh import find_meshes  # noqa: E402

SCENE_VT = 0x453464


def vec(e, a): return [e.f(a + 4 * k) for k in range(3)]


def mat(e, a):
    return [[e.f(a + 12 * r + 4 * c) for c in range(3)] for r in range(3)], vec(e, a + 0x24)


def inverse_apply(M, t, p):
    d = [p[k] - t[k] for k in range(3)]
    return [sum(M[r][c] * d[r] for r in range(3)) for c in range(3)]


def light_sum(e, lights, p, n, base):
    col = list(base)
    for L in lights:
        d = [L['obj'][k] - p[k] for k in range(3)]
        ndl = sum(d[k] * n[k] for k in range(3))
        if ndl <= 0:
            continue
        d2 = sum(x * x for x in d)
        if d2 > L['outer2']:
            continue
        if d2 <= L['inner2']:
            f = 1.0
        else:
            x = (L['outer2'] - d2) / (L['outer2'] - L['inner2'])
            f = x * x * (3 - 2 * x)
        k = f * L['mult'] * ndl / math.sqrt(d2)
        col = [col[i] + k * L['col'][i] for i in range(3)]
    return col


def main():
    e = emu.Emu(sys.argv[1])
    frame = int(sys.argv[2]) if len(sys.argv) > 2 else 100
    mem = bytes(e.mu.mem_read(0, e.size))
    cam = e.d(0x4988c0)
    scene = None
    pat = SCENE_VT.to_bytes(4, 'little')
    i = mem.find(pat)
    while i >= 0:
        if (i - 4) % 4 == 0 and e.d(i - 4 + 0xa0) == cam:
            scene = i - 4
        i = mem.find(pat, i + 4)
    Q = e.d(0x45db64)
    e.call(0x40de20, eax=Q)
    e.call(0x415128, eax=cam, edx=frame)
    if scene is None:
        sys.exit('no scene has the active camera as its first camera')
    e.call(0x414148, eax=scene, edx=cam, ebx=frame)    # twice: lights after a mesh in the list move a call late
    e.call(0x40de20, eax=Q)
    e.call(0x414148, eax=scene, edx=cam, ebx=frame)
    amb = vec(e, scene + 0xa4)
    dcue = e.mem_byte(0x4989e8) if hasattr(e, 'mem_byte') else e.mu.mem_read(0x4989e8, 1)[0]
    d0, dk = e.f(0x455a90), e.f(0x4989ec)
    lights = []
    L = e.d(scene + 0x9c)
    while L:
        lights.append(dict(addr=L, pos=vec(e, L + 0xa0), col=vec(e, L + 0xb8), inner2=e.f(L + 0xd0),
                           outer2=e.f(L + 0xd4), mult=e.f(L + 0xe0), outer=e.f(L + 0xcc)))
        L = e.d(L + 0x98)
    # which mesh owns which polygon
    owners = []
    for nm, objs in find_meshes(e, mem).items():
        for m in objs:
            if e.d(m + 0x8c) != scene:
                continue
            g = e.d(m + 0x164)
            owners.append((e.d(g + 0x10), e.d(g + 0x10) + 0x38 * e.i(g + 4), m))
    print(f'scene {scene:#x}, camera {cam:#x}, frame {frame}, {len(lights)} lights, ambient {amb}, '
          f'distance cue {dcue} ({d0}, {dk})')
    worst = 0.0
    counts = [0, 0, 0]
    for lst in (0x4987fc, 0x498800):
        base = e.d(lst)
        raw = e.mu.mem_read(base, 5000 * 4)
        for b in range(5000):
            p = struct.unpack_from('<I', raw, 4 * b)[0]
            while p:
                own = next((m for lo, hi, m in owners if lo <= p < hi), None)
                if own is None:
                    counts[2] += 1          # a piece made by the clipper
                    p = e.d(p + 0x2c)
                    continue
                M, t = mat(e, own + 8)
                rad = e.f(own + 0x158)
                ls = []
                for Lt in lights:
                    obj = inverse_apply(M, t, Lt['pos'])
                    if math.sqrt(2 * obj[0] ** 2 + obj[1] ** 2) - rad < Lt['outer']:   # 0x4292c8: x^2 + y^2 + x^2
                        ls.append(dict(Lt, obj=obj))
                mat_ = e.d(p + 0x30)
                fill = e.mu.mem_read(p + 3, 1)[0]
                mapf = e.mu.mem_read(p + 1, 1)[0]
                if fill & 3 == 0:
                    p = e.d(p + 0x2c)
                    continue
                base_col = [amb[k] + 2 for k in range(3)]
                if mapf & 7:                       # per vertex
                    counts[1] += 1
                    for vi in range(3):
                        v = e.d(p + 4 + 4 * vi)
                        col = light_sum(e, ls, vec(e, v + 4), vec(e, v + 0x40), base_col)
                        col = [min(c, 250.0) * 16384 for c in col]
                        if dcue:
                            f = min(1.0, max(0.0, d0 - e.f(v + 0x18) * dk))
                            col = [c * f for c in col]
                        got = vec(e, v + 0x30)
                        worst = max(worst, max(abs(a - b) for a, b in zip(col, got)) / 16384)
                else:                              # flat
                    counts[0] += 1
                    vs = [vec(e, e.d(p + 4 + 4 * vi) + 4) for vi in range(3)]
                    cen = [sum(v[k] for v in vs) / 3 for k in range(3)]
                    n = vec(e, e.d(p + 0x28))
                    col = light_sum(e, ls, cen, n, base_col)
                    col = [min(col[k] * e.f(mat_ + 4 + 4 * k), 250.0) for k in range(3)]
                    if dcue:
                        f = min(1.0, max(0.0, d0 - cen[2] * dk))
                        col = [c * f for c in col]
                    got = [e.mu.mem_read(p + 0x36 - k, 1)[0] for k in range(3)]
                    worst = max(worst, max(abs(int(a) - b) for a, b in zip(col, got)))
                p = e.d(p + 0x2c)
    print(f'flat polygons {counts[0]}, per-vertex polygons {counts[1]}, clipped pieces skipped {counts[2]}: '
          f'worst colour difference {worst:.3f} (0..250 scale)')


if __name__ == '__main__':
    main()
