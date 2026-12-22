"""Parts 07 and 08 in integers, as in the program (notes-p07-p08.md), checked against the capture one step at a time.

usage (in fashion/re, inside the toolbox):
    python3 -B models/p07-p08/parts.py 07 RECORD ...    part 07: the picture of RECORD from the one before it and a new blob
    python3 -B models/p07-p08/parts.py 08 RECORD ...    part 08: the same for the three lights
Prints the number of pixels that differ and the mean difference in levels, for a few neighbouring frame counts, so that the
smallest number shows which frame of the part a record holds.
"""
import struct
import sys

import numpy as np

sys.path.insert(0, 'models/engine')
sys.path.insert(0, '.')
from engine import Library, Object, triangle  # noqa: E402
from sheet import open_frames  # noqa: E402


def image(n):
    return open('unpacked/files/%02d.bin' % n, 'rb').read()[0x20:]


class Part:
    def __init__(self, n, header, sine, squares, axes, tex, window):
        self.img = img = image(n)
        self.lib = Library(img, sine, sine + 0xa00, squares)
        nv, nf, verts, out, faces, normals = struct.unpack_from('<HHIIII', img, header)
        self.obj = Object(img, nv, nf, verts, out, normals, faces)
        self.axes = np.frombuffer(img, np.int16, 6, axes).astype(int).reshape(2, 3)
        t = np.frombuffer(img, np.uint8, 195 * 256, tex)
        self.tex = np.concatenate([t, np.zeros(61 * 256, np.uint8)])
        self.win = window

    def draw(self, angles, post, cx, cy, quarter):
        """one object: levels in a 200 x 320 buffer. quarter: part 08's variant of project divides x by 4"""
        lib, o = self.lib, self.obj
        a = [int(x) & 0x7fe for x in angles]
        p = lib.rotate(o.v, a, (0, 0, 0), post)
        uv = lib.env(o.n2, a, self.axes)
        r = lib.persp[np.clip(p[:, 2] + 0x4000, 0, 0x4280) >> 3]
        x, y = (p[:, 0] * r >> 16) + cx, p[:, 1] * r >> 16
        if quarter:
            x = x >> 2
        half = y >> 1
        scr = np.stack([x, y - half + (half >> 2) + cy], 1)
        buf = np.zeros((200, 320), np.uint8)
        for f in lib.faces(p, scr, o.f, win=self.win):
            v = o.f[f[1]]
            triangle(lib, buf, scr[v, 0], scr[v, 1], uv[v], f[2:], self.tex, win=self.win)
        return buf


def part07():
    return Part(7, 0x825c, 0xe9d0, 0x15aa0 - 0x828, 0x15aa0 - 0x24, 0x163e0, (0, 319, 0, 133))


def part08():
    return Part(8, 0x9ef8, 0x8414, 0xf0dc, 0xf904 - 0x24, 0x10da4, (0, 80, 0, 133))


def blob(part, t, gone):
    """part 07's object after t timer ticks; gone = ticks since the music position that ends it"""
    return part.draw((4 * t, 8 * t, 6 * t), (0, 0, -120 - 75 * gone), 160, min(66, -85 + t), False)


def check07(records):
    part, frames = part07(), open_frames('dump/full.frames')
    for k in records:
        a, b = (frames[i][6][:133].astype(int) for i in (k - 1, k))
        res = []
        for t in range(k - 3170, k - 3164):
            for gone in ([0] if k < 3754 else range(k - 3757, k - 3751)):
                n = blob(part, t, max(gone, 0))[:133].astype(int)
                d = np.abs((n + 3 * a >> 2) - b)
                res.append((int((d != 0).sum()), round(float(d.sum()) / max((n != 0).sum(), 1), 3), 'record - %d' % (k - t), max(gone, 0)))
        print('record', k, sorted(res)[:3], flush=True)



# ---- part 08: per frame n (1, 2, ..) the angles are n times a step; order: the three words the program keeps them in
TURN = {0x10436: 0x18, 0x1043a: 0xe, 0x1043e: 0x16,                          # wobble of the objects' angles
        0xfcc4: 0x1c, 0xfcc8: 0x18, 0xfccc: -0x1a,                           # x of the lights R, G, B
        0xfcd0: 0x14, 0xfcd4: -0x16, 0xfcd8: 0x1a,                           # y
        0x10412: 0x14, 0x10416: 0x12, 0x1041a: -0x1a, 0x1041e: 0xe, 0x10422: -0x18, 0x10426: 0x14,
        0x1042a: 0x1e, 0x1042e: -0x16, 0x10432: -0x1c}
# (three angle addresses, centre x, centre y; the feedback's shift in x, in y)
LIGHTS = [((0x10412, 0x10416, 0x1041a), 0xfcc4, 0xfcd0, 0xfcc8, 0xfcd8),
          ((0x1041e, 0x10422, 0x10426), 0xfcc8, 0xfcd4, 0xfccc, 0xfcd0),
          ((0x1042a, 0x1042e, 0x10432), 0xfccc, 0xfcd8, 0xfcc4, 0xfcd4)]


def light(part, n, c):
    """the new picture of light c in frame n: 128 x 80 levels"""
    sin = lambda a: int(part.lib.sin[(TURN[a] * n & 0x7fe) >> 1])
    ang, cx, cy, _, _ = LIGHTS[c]
    a = [(sin(w) >> 5) + TURN[q] * n for w, q in zip((0x10436, 0x1043a, 0x1043e), ang)]
    return part.draw(a, (0, 0, 0), (sin(cx) >> 8) + 0xa0, (sin(cy) >> 8) + 0x42, True)[:128, :80].astype(int)


def moved(part, old, n, c):
    """the feedback's source: the last picture, enlarged by 8/7 and shifted"""
    sin = lambda a: int(part.lib.sin[(TURN[a] * n & 0x7fe) >> 1])
    x = np.arange(80) - np.arange(80) // 8 + 5 + (sin(LIGHTS[c][3]) >> 10)
    y = np.arange(128) - np.arange(128) // 8 + 8 + (sin(LIGHTS[c][4]) >> 10)
    return old[np.ix_(y, x)]


def lights_of(rec):
    """the three 128 x 80 level pictures of a record of part 08, the order of the colours' rows and the column phase"""
    pix = rec[6][:, ::4].astype(int)
    perms = [(0, 1, 2), (0, 2, 1), (1, 0, 2), (1, 2, 0), (2, 0, 1), (2, 1, 0)]
    for i, p in enumerate(perms):
        for phase in (0, 1):
            col = (np.arange(80) + phase) % 2
            out = [pix[9 + p[c] + 3 * np.arange(128)[:, None] - col[None], np.arange(80)[None]] for c in range(3)]
            if all(((o >> 6) == c).all() for c, o in enumerate(out)):
                return [o & 63 for o in out], i, phase
    return None, -1, -1


def check08(records):
    part, frames = part08(), open_frames('dump/full.frames')
    for k in records:
        (a, _, _), (b, perm, phase) = lights_of(frames[k - 1]), lights_of(frames[k])
        if a is None or b is None:
            print('record', k, 'does not hold the pattern')
            continue
        res = []
        for n in range(max(1, k - 3820), k - 3812):
            d = [np.abs((7 * moved(part, a[c], n, c) + light(part, n, c) >> 3) - b[c]) for c in range(3)]
            res.append((sum(int((e != 0).sum()) for e in d), 'record - %d' % (k - n)))
        print('record', k, 'rows', perm, 'phase', phase, sorted(res)[:3], flush=True)


if __name__ == '__main__':
    {'07': check07, '08': check08}[sys.argv[1]]([int(a) for a in sys.argv[2:]])
