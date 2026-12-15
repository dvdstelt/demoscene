"""Check the rotation track model (tracks.py: y/z swap, relative to absolute, control quaternions, Bezier of
slerps) against the original code: the keys of an object's rotation track are put into a track set in scratch
memory the way the loader (0x412011) stores them, the original finaliser 0x41b0c8 and evaluator 0x41c880 run on it
(unicorn, on a snapshot's memory for the code), and the matrices are compared with the model's.

usage (inside the toolbox, from hyper/re):
  python3 models/engine/check_rotation.py snaps/f2236.snap MORPH.3DS ball [step]
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import emu  # noqa: E402
import tracks  # noqa: E402
from dump3ds import R, chunks  # noqa: E402


def file_keys(name, obj):
    """(frame, t, c, b, eto, efrom, quaternion as 0x413438 stores it before the finaliser's swap), flags."""
    d = tracks.files.read(name)
    r = R(d)
    out = []

    def walk(o, end):
        for cid, a, b in chunks(r, o, end):
            if cid in (0x4d4d, 0xb000):
                walk(a, b)
            elif cid == 0xb002:
                nm = None
                for c2, a2, b2 in chunks(r, a, b):
                    if c2 == 0xb010:
                        nm = r.cstr(a2)[0]
                    elif c2 == 0xb021 and nm == obj:
                        flags, n, p = r.u16(a2), r.u32(a2 + 10), a2 + 14
                        for _ in range(n):
                            frame, sf = r.u32(p), r.u16(p + 4)
                            p += 6
                            v = dict(t=0.0, c=0.0, b=0.0, eto=0.0, efrom=0.0)
                            for bit, k in ((1, 't'), (2, 'c'), (4, 'b'), (8, 'eto'), (16, 'efrom')):
                                if sf & bit:
                                    v[k] = r.f32(p)
                                    p += 4
                            ang, ax, ay, az = (r.f32(p + 4 * i) for i in range(4))
                            p += 16
                            h = tracks.f32(ang * 0.5)
                            s = math.sin(h)
                            out.append((frame, v, [math.cos(h), ax * s, ay * s, az * s]))
                        out.append(flags)
    walk(0, len(d))
    return out[:-1], out[-1]


def main():
    e = emu.Emu(sys.argv[1])
    name, obj = sys.argv[2], sys.argv[3]
    step = int(sys.argv[4]) if len(sys.argv) > 4 else 5
    keys, flags = file_keys(name, obj)
    n = len(keys)
    ts = e.alloc(0x78)
    owner = e.alloc(0x100)
    arr = e.alloc(0x48 * n)
    for i, (frame, v, q) in enumerate(keys):
        a = arr + 0x48 * i
        for j in range(4):
            e.wf(a + 4 * j, q[j])
        e.wf(a + 0x30, v['b']); e.wf(a + 0x34, v['c']); e.wf(a + 0x38, v['t'])
        e.wf(a + 0x3c, v['eto']); e.wf(a + 0x40, v['efrom']); e.wd(a + 0x44, frame)
    e.wd(ts + 0x18, n)
    e.wd(ts + 0x4c, flags & 3)
    e.wd(ts + 0x64, arr)
    e.wd(ts + 0x74, owner)
    e.wd(ts + 0x00, keys[-1][0])
    e.call(0x41b0c8, eax=ts)
    model = next(nd for nd in tracks.load(name) if nd.kind == 'object' and nd.name == obj).tracks['rot']
    worst = 0.0
    for i, k in enumerate(model.keys):
        a = arr + 0x48 * i
        q = [e.f(a + 4 * j) for j in range(4)]
        cin = [e.f(a + 0x10 + 4 * j) for j in range(4)]
        cout = [e.f(a + 0x20 + 4 * j) for j in range(4)]
        dq = max(abs(x - y) for x, y in zip(q, k.value))
        dc = max(max(abs(x - y) for x, y in zip(cin, k.ts)), max(abs(x - y) for x, y in zip(cout, k.td)))
        worst = max(worst, dq, dc)
        print(f'key {i} frame {k.frame}: quaternion {dq:.1e}, controls {dc:.1e}')
    print(f'keys and control quaternions: worst {worst:.2e}')
    worst = 0.0
    where = None
    last = keys[-1][0]
    for frame in range(0, last + 60, step):
        e.call(0x41c880, eax=ts, edx=frame)
        M = [[e.f(owner + 8 + 12 * r + 4 * c) for c in range(3)] for r in range(3)]
        m = tracks.qmatrix(model.eval(frame))
        d = max(abs(M[r][c] - m[r][c]) for r in range(3) for c in range(3))
        if d > worst:
            worst, where = d, frame
    print(f'matrix over frames 0..{last + 59} step {step}: worst {worst:.2e} (frame {where})')


if __name__ == '__main__':
    main()
