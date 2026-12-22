"""Part 13's frames in integers, as the program makes them (../../notes-p13.md), compared with a capture.

usage (in fashion/re, inside the toolbox):
    python3 -B models/p13/p13.py [--frames dump/p/p13.frames] [--second 1.0625] [N ...]
N = the numbers of the part's drawn frames (1 = the first). It prints how many of the 64,000 pixels differ from the record
that shows the frame, and with --out DIR writes both pictures side by side. --key old uses the sort key without z1 / 16.
"""
import argparse
import inspect
import os
import struct
import sys

import numpy as np

sys.path[:0] = ['.', 'models/engine']
import engine  # noqa: E402
from engine import Library, cdiv, front, s16  # noqa: E402
from sheet import open_frames, read_ticks  # noqa: E402

# The filler does not wrap (v << 8 | u) + offset at 16 bits: a sum beyond them reads the texture's second copy, which engine.py
# takes for the same as the first. The glass picture's second copy has only 195 of its 240 rows, so here it matters.
exec(inspect.getsource(engine.triangle).replace(') & 0xffff]', ')]'), globals())

IMG = open('unpacked/files/13.bin', 'rb').read()[0x20:]
B = np.frombuffer(IMG, np.uint8)
u32 = lambda a: struct.unpack_from('<I', IMG, a)[0]
s32 = lambda a: struct.unpack_from('<i', IMG, a)[0]
LIB = Library(IMG, 0x844a, 0x8e4a, 0x27f40)
AXES = np.frombuffer(IMG, np.int16, 6, 0x28744).astype(int).reshape(2, 3)
words = lambda a, n: np.frombuffer(IMG, np.int16, 3 * n, a).reshape(-1, 3).astype(np.int64)
NV, NF, BODY, SHARDS = 0x46d, 0x7b6, 0x429, 0x44


def path(ticks):
    """0x2a024: (index of the key x 24, a, b, c, x, y, z) after `ticks` timer ticks"""
    f = u32(0x2a01c) * ticks
    k, w = f >> 10, f & 0x3ff
    n = u32(0x2a014) // 24
    at = lambda i: np.array([s32(0x29e04 + i % n * 24 + 4 * j) for j in range(6)])
    v = (at(k) * (1024 - w) + at(k + 1) * w) >> 10
    v[:3] &= 0x7fe
    return k * 24, v


def morph(n):
    """0x2a169: the wasp's vertices and normals in drawn frame n"""
    mesh = [(words(u32(u32(0x2a149 + 4 * i)), NV), words(u32(u32(0x2a149 + 4 * i) + 4), NV)) for i in range(2)]
    out = [np.zeros((NV, 3), np.int64), np.zeros((NV, 3), np.int64)]
    for speed, part in ((u32(0x2a159), slice(0, BODY)), (u32(0x2a165), slice(BODY, NV))):
        p = speed * n & 0x3ff
        a, b, w = (0, 1, p >> 1) if p < 0x200 else (1, 0, (p - 0x200) >> 1)
        for i in range(2):
            out[i][part] = (mesh[a][i][part] * (0x100 - w) + mesh[b][i][part] * w) >> 8
    return out[0], out[1] & ~1


def visible(v, scr, idx, second):
    """0x25c6c with the key z0/2 + z1/4 + (z1/4 + z2)/4: ebx still holds z1/4 when z2 is added"""
    vis = []
    for i in range(len(idx) - 1, -1, -1):
        f = idx[i]
        X, Y = scr[f, 0], scr[f, 1]
        if X.min() > 319 or X.max() < 0 or Y.min() > 199 or Y.max() < 0:
            continue
        o = front(X, Y)
        if o is None:
            continue
        z = [int(q) for q in v[f, 2]]
        key = (z[0] >> 1) + (z[1] >> 2) + ((((z[1] >> 2) if second else 0) + z[2]) >> 2)
        if -11000 <= key <= 640:
            vis.append((key, i) + o)
    vis.sort(key=lambda t: t[0])
    return vis


def randoms():
    """0x28a07"""
    m = 0xffffffff
    a, b, c = (u32(x) for x in (0x289fb, 0x289ff, 0x28a03))
    sg = lambda x: x - (1 << 32) if x >> 31 else x
    while True:
        p = sg(a) * sg(b)
        eax, edx = p & m, (p >> 32) & m
        edx = (edx + c) & m
        eax = ((eax - edx) & m) ^ b
        edx = (((edx << 4 | edx >> 28) & m) + a) & m
        eax ^= edx
        a, b = edx, eax
        eax = (eax >> 0x13 | eax << 13) & m
        edx = (edx - eax) & m
        c = (edx << 7 | edx >> 25) & m
        yield eax


def shard_turns():
    r, out = randoms(), []
    for _ in range(SHARDS):
        t = []
        for _ in range(3):
            e = next(r)
            v = e & 0x7f | 0x20
            t.append(-v if e & 0x400000 else v)
        out.append(t)
    return out


def shard_z(steps, dt=1):
    z = -11000
    for _ in range(steps):
        if z < -1100:
            z += 10 * dt
            q = z >> 5
            z = z - q + (q >> 2)
            z = max(z, -1100) if z >= -1100 else z
            z = min(z, -1100)
    return z


def tex(at, w, h, stride):
    """0x2a5c1: the texture and its second copy, 0x30c0 dwords (195 rows) 0x10000 bytes further"""
    t = np.zeros((512, 256), np.uint8)
    t[:h, :w] = B[at:at + stride * h].reshape(h, stride)[:, :w]
    t[256:256 + 195] = t[:195]
    return t.reshape(-1)


GOLD, GLASS = tex(0x2ae88, 256, 195, 256), tex(0x37c28, 240, 240, 320)
TURNS = shard_turns()


class Events:
    """the drawn frames in which the background, the counter and the shards start; ticks[n - 1]: the timer's count when
    drawn frame n reads it (n - 1 but for late frames)"""

    def __init__(self, ticks):
        self.ticks = list(ticks)
        self.back, self.count, self.shards = self.first(0x60) + 1, self.first(0x90), self.first(0x168)

    def first(self, key):
        return next(n for n, t in enumerate(self.ticks, 1) if path(t)[0] >= key)


def counter(n, ev):
    """the number shown in frame n, or None"""
    if n < ev.count:
        return None
    c, s = 0x5cff, 3
    for _ in range(n - ev.shards):
        if c >= 0:
            s += 7 if s < 0x19b else 0
            c -= s
    return c if c >= 0 else None


def frame(n, ev, second=True):
    buf = np.zeros((200, 320), np.uint8)
    if n >= ev.back:
        k = (n - ev.back + 1) & 7
        buf[:] = B[0x5fa88 + k * 64000:][:64000].reshape(200, 320)
    c = counter(n, ev)
    if c is not None:
        x = 0xdc10 % 320
        for d in [int(q) for q in '%05d' % c] + [10]:
            w = 62 if d == 10 else 15
            g = B[u32(0x2a4b9 + 4 * d):][:212 * 16]
            g = np.stack([g[212 * j:212 * j + w] for j in range(16)])
            y = 0xdc10 // 320
            buf[y:y + 16, x:x + w] = np.where(g, g, buf[y:y + 16, x:x + w])
            x += 15 + (8 if d != 10 and x == 0xdc10 % 320 + 60 else 0)
    _, p = path(ev.ticks[n - 1])
    v, nn = morph(n)
    ang = [int(a) & 0x7fe for a in p[:3]]
    out = LIB.rotate(v, ang, [0, 0, 0], p[3:])
    draw(buf, out, LIB.env(nn, ang, AXES), 0xdd3c, 0xb9d4, NF, GOLD, second)
    if n >= ev.shards:
        j = n - ev.shards
        act = min(j + 1, SHARDS)
        sv = words(0x1f81c, 3 * SHARDS)
        uv = np.frombuffer(IMG, np.uint8, 8 * 3 * SHARDS, 0x1fce4).reshape(-1, 8)[:, 6:].astype(np.int64)
        ps = []
        for i in range(act):
            z = shard_z(j - i + 1)
            e = z + 1100
            t = TURNS[i]
            a = [int(LIB.sin[((t[q] * e >> 6) & 0x7fe) >> 1]) >> 5 & 0x7fe for q in range(2)] + [(t[2] * e >> 8) & 0x7fe]
            ps.append(LIB.rotate(sv[3 * i:3 * i + 3], a, [0, 0, 0], [0, 0, z]))
        draw(buf, np.concatenate(ps), uv, 0x20344, 0x1fce4, act, GLASS, second)
    return buf


def draw(buf, p, uv, faces, out, nf, texture, second):
    idx = (np.frombuffer(IMG, np.uint32, 4 * nf, faces).reshape(-1, 4)[:, :3].astype(np.int64) - out) // 8
    scr = LIB.project(p, 160, 100)
    for f in visible(p, scr, idx, second):
        q = idx[f[1]]
        triangle(LIB, buf, scr[q, 0], scr[q, 1], uv[q], f[2:], texture)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--frames', default='dump/p/p13.frames')
    ap.add_argument('--key', default='new')
    ap.add_argument('--out')
    ap.add_argument('n', nargs='*', type=int)
    a = ap.parse_args()
    fr = open_frames(a.frames)
    clock = {int(l.split()[1]): l.split() for l in open(a.frames.rsplit('.', 1)[0] + '.clock') if l.startswith('13 ')}
    ticks = [0] + [int(clock[n][4]) for n in range(1, len(clock))]
    ticks += range(ticks[-1] + 1, 1400)                       # a capture that is still running: a tick per frame
    ev = Events(ticks)
    print('background from frame %d, counter from %d, shards from %d' % (ev.back, ev.count, ev.shards))
    for n in a.n or [1, 40, 100, 200, 242, 243, 250, 300, 340, 363, 400, 500, 700, 850, 905, 920, 950, 980, 1000, 1100, 1200]:
        b = frame(n, ev, a.key == 'new')
        k = int(clock[n][3])
        ds = [int((b != fr[q][6]).sum()) for q in (k - 1, k, k + 1) if fr[q][6].shape == b.shape]
        print('drawn %d (timer %s): record %d: pixels that differ in the record before, it, after: %s; counter %s' % (
            n, clock[n][4], k, ds, counter(n, ev)), flush=True)
        if a.out:
            from PIL import Image
            pal = fr[k][5].astype(int) * 255 // 63
            Image.fromarray(np.concatenate([pal[fr[k][6]], pal[b]], 1).astype(np.uint8)).save(os.path.join(a.out, 'n%04d.png' % n))


if __name__ == '__main__':
    main()
