"""Model of HYPER.exe's keyframe tracks: what the 3DS loader stores (0x411b64 .. 0x412580), the tangents and control
quaternions the finaliser computes (0x41b0c8: 0x41b3c8, 0x41b8dc, 0x41bdd4) and the evaluators (0x41bfc0 position,
0x41c430 roll / FOV, 0x41c880 rotation). See notes-engine.md, section 6.

In Python: import tracks; nodes = tracks.load(name) -> list of Node (kind, name, parent, pivot, tracks by kind);
tracks.Track.eval(frame) evaluates a track like the original (frame may be fractional).
Values are in engine axes (file y and z swapped), angles in radians.
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import files  # noqa: E402
from dump3ds import R, chunks  # noqa: E402

DEG = 0.0174532925


def f32(x):
    """Round to float32 (the engine stores every value as a float)."""
    return struct.unpack('<f', struct.pack('<f', x))[0]


class Key:
    def __init__(self, frame, t=0.0, c=0.0, b=0.0, eto=0.0, efrom=0.0, value=None):
        self.frame, self.t, self.c, self.b, self.eto, self.efrom = frame, t, c, b, eto, efrom
        self.value = value          # list of floats (vector), float (roll / FOV), quaternion [w, x, y, z], or name
        self.ts = self.td = None    # tangents (vector / scalar) or control quaternions (in, out) for rotations


class Track:
    """kind: 'pos', 'scl', 'rot', 'roll', 'fov', 'morph'; loop: flags & 3 == 3."""

    def __init__(self, kind, flags, keys):
        self.kind, self.flags, self.keys = kind, flags, keys
        self.loop = (flags & 3) == 3

    # --- tangents (0x41b3c8 vector, 0x41b8dc / 0x41bb58 scalar) ---
    def tangents(self, poscount=None, posloop=None, beyond=0.0):
        """Vector tracks (position, scale): 0x41b3c8. Scalar tracks (roll, FOV) pass the position track's key
        count and loop flag: 0x41b8dc finds the last key with them (a bug), and where its general formula then
        reads the key after the last one it gets 'beyond' (whatever the heap holds there; check_keys.py prints it)."""
        k = self.keys
        n = len(k)
        if n < 2:
            return
        vec = isinstance(k[0].value, list)
        P = [k[i].value if vec else [k[i].value] for i in range(n)] + [[beyond] * (3 if vec else 1)]

        def sub(a, b): return [x - y for x, y in zip(a, b)]
        def mul(a, s): return [x * s for x in a]
        def add(a, b): return [x + y for x, y in zip(a, b)]

        def general(i, prev, nxt, sign):
            din = mul(sub(P[i], P[prev]), 1 + k[i].b)
            dout = mul(sub(P[nxt], P[i]), 1 - k[i].b)
            return mul(add(din, mul(sub(dout, din), 0.5 + sign * 0.5 * k[i].c)), 1 - k[i].t)

        if poscount is None:                        # 0x41b3c8 (its own count and loop flag)
            last, lastloop = n - 1, self.loop
        else:                                       # 0x41b8dc
            last, lastloop = poscount - 1, posloop

        def T(i, flag):
            sign = 1 if flag == 0 else -1
            if i == 0:
                if n == 2:
                    return mul(sub(P[1], P[0]), 1 - k[0].t)
                if self.loop:
                    return general(0, n - 2, 1, sign)
                return mul(sub(mul(sub(P[1], P[0]), 1.5), mul(T(1, 0), 0.5)), 1 - k[0].t)
            if i == last:
                if n == 2:
                    return mul(sub(P[i], P[i - 1]), 1 - k[i].t)
                if lastloop:
                    return general(i, i - 1, 1, sign)
                return mul(sub(mul(sub(P[i], P[i - 1]), 1.5), mul(T(i - 1, 1), 0.5)), 1 - k[i].t)
            return general(i, i - 1, i + 1, sign)

        for i in range(n):
            ts, td = T(i, 0), T(i, 1)
            k[i].ts = ts if vec else ts[0]
            k[i].td = td if vec else td[0]

    # --- control quaternions (0x41bdd4) ---
    def controls(self):
        k = self.keys
        n = len(k)
        if n < 2:
            return
        for i in range(n):
            res = []
            for which in (0, 1):
                s = 1.0 if which == 0 else -1.0
                if (i == 0 or i == n - 1) and not (n > 2 and self.loop):
                    kk = (1 + k[i].c * k[i].b) * (1 - k[i].t) / 3
                    other = k[1].value if i == 0 else k[n - 2].value
                    res.append(slerp(k[i].value, other, kk))
                    continue
                prev = i - 1 if i > 0 else n - 2
                nxt = i + 1 if i < n - 1 else 1
                P = slerp(k[i].value, k[prev].value, -(1 + k[i].b) / 3)
                N = slerp(k[i].value, k[nxt].value, -(1 + k[i].b) / 3)
                M = slerp(P, N, 0.5 + 0.5 * s * k[i].c)
                res.append(slerp(k[i].value, M, s * (k[i].t - 1)))
            k[i].ts, k[i].td = res      # in (+0x10), out (+0x20)

    # --- evaluation ---
    def segment(self, frame):
        """(k0, k1, eased u) for this frame, or (key, None, None) when the track holds a key."""
        k = self.keys
        n = len(k)
        if frame == 0 or n == 1:
            return k[0], None, None
        if frame > k[-1].frame:
            if not self.loop:
                return k[-1], None, None
            frame = math.fmod(frame, k[-1].frame + 1)
        c = 0
        while c < n - 1 and frame > k[c + 1].frame:
            c += 1
        k0, k1 = k[c], k[c + 1]
        u = (frame - k0.frame) / (k1.frame - k0.frame)
        return k0, k1, ease(u, k0.efrom, k1.eto)

    def eval(self, frame):
        k0, k1, u = self.segment(frame)
        if k1 is None:
            if self.kind == 'morph':
                return None
            return k0.value
        if self.kind == 'rot':
            A = slerp(k0.value, k0.td, u)
            B = slerp(k0.td, k1.ts, u)
            C = slerp(k1.ts, k1.value, u)
            return slerp(slerp(A, B, u), slerp(B, C, u), u)
        if self.kind == 'morph':
            return (k0.value, k1.value, u)
        h00 = 2 * u ** 3 - 3 * u ** 2 + 1
        h10 = u ** 3 - 2 * u ** 2 + u
        h01 = 3 * u ** 2 - 2 * u ** 3
        h11 = u ** 3 - u ** 2
        if isinstance(k0.value, list):
            return [h00 * a + h10 * b + h01 * c + h11 * d for a, b, c, d in zip(k0.value, k0.td, k1.value, k1.ts)]
        return h00 * k0.value + h10 * k0.td + h01 * k1.value + h11 * k1.ts


def ease(u, a, b, exact=True):
    """3D Studio's ease from / ease to (0x41bfc0). With ease from a > 0 on the first key and ease to b = 0 on the
    second, u = 1 (the frame of the second key) takes the last branch and the original computes k / 0 * 0 = NaN:
    the object (or camera) is NaN for that one refresh. exact=False returns 1 there, as the remake should."""
    s = a + b
    if s == 0:
        return u
    if s > 1:
        a /= s
        b /= s
    k = 1 / (2 - a - b)
    if u < a:
        return k / a * u * u
    if u < 1 - b:
        return k * (2 * u - a)
    if b == 0:
        return float('nan') if exact else 1.0
    return 1 - k / b * (1 - u) * (1 - u)


def slerp(a, b, t):
    """0x41371c: great-arc interpolation without a shortest-path flip."""
    d = sum(x * y for x, y in zip(a, b))
    if d != d or t != t:
        return [float('nan')] * 4
    if 1 - abs(d) < 1e-7:
        s0, s1 = 1 - t, t
    else:
        th = math.acos(max(-1.0, min(1.0, d)))
        s0 = math.sin(th - th * t) / math.sin(th)
        s1 = math.sin(th * t) / math.sin(th)
    return [s0 * x + s1 * y for x, y in zip(a, b)]


def qmul(a, b):
    """0x413474: Hamilton product a * b, quaternions (w, x, y, z)."""
    aw, ax, ay, az = a
    bw, bx, by, bz = b
    return [aw * bw - ax * bx - ay * by - az * bz,
            aw * bx + ax * bw + ay * bz - az * by,
            aw * by + ay * bw + az * bx - ax * bz,
            aw * bz + az * bw + ax * by - ay * bx]


def qmatrix(q):
    """0x4135e4: rotation matrix (rows) of q = (w, x, y, z)."""
    w, x, y, z = q
    return [[1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * w * z, 2 * x * z + 2 * w * y],
            [2 * x * y + 2 * w * z, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * w * x],
            [2 * x * z - 2 * w * y, 2 * y * z + 2 * w * x, 1 - 2 * x * x - 2 * y * y]]


class Node:
    def __init__(self, kind, name, parent):
        self.kind, self.name, self.parent = kind, name, parent
        self.pivot = [0.0, 0.0, 0.0]
        self.flags1 = 0
        self.tracks = {}


def read_track(r, a, b, kind):
    flags = r.u16(a)
    n = r.u32(a + 10)
    p = a + 14
    keys = []
    for _ in range(n):
        frame, sf = r.u32(p), r.u16(p + 4)
        p += 6
        v = {}
        for bit, nm in ((1, 't'), (2, 'c'), (4, 'b'), (8, 'eto'), (16, 'efrom')):
            if sf & bit:
                v[nm] = r.f32(p)
                p += 4
        if kind in ('pos', 'scl'):
            x, y, z = (r.f32(p + 4 * i) for i in range(3))
            p += 12
            val = [x, z, y] if kind == 'pos' else [x, y, z]
        elif kind == 'rot':
            ang, ax, ay, az = (r.f32(p + 4 * i) for i in range(4))
            p += 16
            h = f32(ang * 0.5)
            s = math.sin(h)
            val = [math.cos(h), ax * s, az * s, ay * s]        # 0x413438, then y <-> z (0x41b0c8)
        elif kind in ('roll', 'fov'):
            val = f32(r.f32(p) * DEG)
            p += 4
        else:
            val, p = r.cstr(p)
        keys.append(Key(frame, value=val, **v))
    return Track(kind, flags, keys)


KINDS = {0xb020: 'pos', 0xb021: 'rot', 0xb022: 'scl', 0xb023: 'fov', 0xb024: 'roll', 0xb026: 'morph'}
NODES = {0xb001: 'ambient', 0xb002: 'object', 0xb003: 'camera', 0xb004: 'target', 0xb005: 'light', 0xb007: 'light'}


def load(name, beyond=None):
    """The keyframer nodes of a .3DS in the archive, with the finaliser's tangents (beyond: see finish)."""
    d = files.read(name)
    r = R(d)
    nodes = []

    def walk(o, end):
        for cid, a, b in chunks(r, o, end):
            if cid in (0x4d4d, 0xb000):
                walk(a, b)
            elif cid in NODES:
                node = None
                for c2, a2, b2 in chunks(r, a, b):
                    if c2 == 0xb010:
                        nm, a3 = r.cstr(a2)
                        node = Node(NODES[cid], nm, r.s16(a3 + 4))
                        node.flags1 = r.u16(a3)
                    elif c2 == 0xb013 and node:
                        x, y, z = (r.f32(a2 + 4 * i) for i in range(3))
                        node.pivot = [x, z, y]
                    elif c2 in KINDS and node:
                        node.tracks[KINDS[c2]] = read_track(r, a2, b2, KINDS[c2])
                if node:
                    finish(node, beyond or {})
                    nodes.append(node)
    walk(0, len(d))
    return nodes


def finish(node, beyond={}):
    """0x41b0c8. beyond: {(node name, 'roll'): value read past the key array} (see Track.tangents)."""
    t = node.tracks
    pos = t.get('pos')
    for kind in ('pos', 'scl'):
        if kind in t:
            t[kind].tangents()
    for kind in ('roll', 'fov'):
        if kind in t:
            # the scalar routines find the last key with the position track's count and loop flag
            t[kind].tangents(poscount=len(pos.keys) if pos else 0, posloop=pos.loop if pos else False,
                             beyond=beyond.get((node.name, kind), 0.0))
    if 'rot' in t:
        k = t['rot'].keys
        for i in range(1, len(k)):
            k[i].value = qmul(k[i].value, k[i - 1].value)
        t['rot'].controls()


if __name__ == '__main__':
    for nd in load(sys.argv[1]):
        print(nd.kind, nd.name, nd.parent, {k: len(v.keys) for k, v in nd.tracks.items()})
