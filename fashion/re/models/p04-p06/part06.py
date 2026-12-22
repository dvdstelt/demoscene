"""Part 06 in integers, as in the program (notes-p04-p06.md): 250 loose triangles and the zooming feedback.

usage (in fashion/re, inside the toolbox): python3 -B models/p04-p06/part06.py [LAST [STEP]]
Runs the part's frames 1 .. LAST (default 60) after the wait for 10:00 and compares every STEP-th (default 5) with the
capture (dump/full.*): the number of pixels that differ, their mean difference and the largest. The capture takes its
picture while the program copies the frame to the screen: rows above "seam" are of frame n, the others of frame n - 1.
"""
import sys

import numpy as np

sys.path.insert(0, '.')
sys.path.insert(0, 'models/engine')
sys.path.insert(0, 'models/p04-p06')
from engine import Library, s16, triangle  # noqa: E402
from part04 import load  # noqa: E402
from sheet import open_frames  # noqa: E402

M32 = 0xffffffff
s32 = lambda v: ((v + 0x80000000) & M32) - 0x80000000
rol = lambda v, n: ((v << n) | (v >> (32 - n))) & M32


class Random:
    """0x105aa: three dwords of state at 0x1059e"""

    def __init__(self, img):
        self.a, self.b, self.c = (int.from_bytes(img[a:a + 4], 'little') for a in (0x1059e, 0x105a2, 0x105a6))

    def __call__(self):
        prod = s32(self.a) * s32(self.b)
        eax, edx = prod & M32, (prod >> 32) & M32
        edx = (edx + self.c) & M32
        eax = ((eax - edx) & M32) ^ self.b
        edx = (rol(edx, 4) + self.a) & M32
        eax ^= edx
        self.a, self.b = edx, eax
        eax = rol(eax, 32 - 0x13)
        edx = (edx - eax) & M32
        self.c = rol(edx, 7)
        return eax


class OddLibrary(Library):
    """The normals' z here is 495, an odd byte offset into the table of words: envMap reads the high byte of one square and
    the low byte of the next one. The two shared axes have no z, so the term is the same for every corner."""

    def __init__(self, img, sine, persp, squares):
        super().__init__(img, sine, persp, squares)
        self.z = int.from_bytes(img[squares - 495:squares - 493], 'little')

    def env(self, n2, abc, axes):
        flat = np.array(n2)
        flat[:, 2] = 0
        (_, _), (_, _), (sc, cc) = [(s >> 4, c >> 4) for s, c in self.angles(abc)]
        out = []
        for x, y, _ in axes:                                   # a = b = 0: only the turn c
            px, py = s16((y * sc >> 8) + (x * cc >> 8)), s16((y * cc >> 8) - (x * sc >> 8))
            s = self.sq[px - (flat[:, 0] >> 1) + 1023] + self.sq[py - (flat[:, 1] >> 1) + 1023] + self.z
            out.append((s & 0xffff) >> 8)
        return np.stack(out, 1)


class Part06:
    def __init__(self):
        img = load(6)
        self.lib = OddLibrary(img, 0x839c, 0x8d9c, 0xfa38)
        u32 = lambda a: int.from_bytes(img[a:a + 4], 'little')
        self.v = np.frombuffer(img, np.int16, 9, u32(0x9e84)).reshape(-1, 3).astype(np.int64)
        self.n2 = np.frombuffer(img, np.int32, 9, u32(0x9e90)).reshape(-1, 3).astype(np.int64)
        self.f = np.arange(750).reshape(250, 3)
        self.axes = np.frombuffer(img, np.int16, 6, 0x1023c).astype(int).reshape(2, 3)
        self.tex = np.concatenate([np.frombuffer(img, np.uint8, 256 * 195, 0x110fc), np.zeros(256 * 61, np.uint8)])
        r = Random(img)
        many = lambda n, f: np.array([f(s32(r())) for _ in range(n)], np.int64)
        self.angle = many(750, lambda v: v & 0x7fe)
        self.spin = many(750, lambda v: (v >> 25) * 2)
        c = many(500, lambda v: v)
        self.cx = 160 + (c[::2] >> 24) + (c[::2] >> 25)
        self.cy = 100 + (c[1::2] >> 25) + (c[1::2] >> 26)
        self.phase = many(750, lambda v: v & 0x7fe)
        self.speed = many(750, lambda v: (v >> 26) * 2)
        self.amp = many(750, lambda v: ((v & M32) >> 20) + 0x200)
        self.z = many(250, lambda v: 500 - ((v & M32) >> 21))
        self.count = 250
        self.p1 = self.p2 = 0
        self.mean = np.zeros(64000 + 640, np.int64)

    def draw(self, dt, ending):
        self.angle = (self.angle + self.spin * dt) & 0x7fe
        self.phase = (self.phase + self.speed * dt) & 0x7fe
        if ending:
            self.count -= 3 * dt
        buf = np.zeros((200, 320), np.uint8)
        if self.count <= 0:
            return buf
        sine = self.lib.sin[self.phase >> 1]
        off = (sine * s16(self.amp) >> 16).reshape(-1, 3)
        ps, scrs, uvs = [], [], []
        for i in range(self.count):
            abc = [0, 0, int(self.angle[3 * i + 2])]
            post = [int(off[i, 0]), int(off[i, 1]), int(2 * off[i, 2] + self.z[i])]
            p = self.lib.rotate(self.v, abc, [0, 0, 0], post)
            ps.append(p)
            scrs.append(self.lib.project(p, self.cx[i], self.cy[i]))
            uvs.append(self.lib.env(self.n2, abc, self.axes))
        p, scr, uv = np.concatenate(ps), np.concatenate(scrs), np.concatenate(uvs)
        for f in self.lib.faces(p, scr, self.f[:self.count]):
            i = self.f[f[1]]
            triangle(self.lib, buf, scr[i, 0], scr[i, 1], uv[i], f[2:], self.tex)
        return buf

    def feedback(self, buf):
        self.p1, self.p2 = (self.p1 + 34) & 0x7fe, (self.p2 + 42) & 0x7fe
        dx, dy = int(self.lib.sin[self.p1 >> 1]) >> 8, int(self.lib.sin[self.p2 >> 1]) >> 9
        at = 0xf14 + dx + 320 * dy
        x, y = np.arange(320), np.arange(200)
        src = at + (x - x // 8)[None, :] + 320 * (y - y // 8)[:, None]
        self.mean[:64000] = ((buf.astype(int) + 3 * self.mean[src]) >> 2 & 0x3f).ravel()

    def frame(self, dt, ending=False):
        buf = self.draw(dt, ending)
        self.feedback(buf)
        return buf


def main():
    last = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    step = int(sys.argv[2]) if len(sys.argv) > 2 else 5
    clock = [l.split() for l in open('dump/full.clock') if l.startswith('06 ')]
    fr = open_frames('dump/full.frames')
    p = Part06()
    old = p.mean[:64000].reshape(200, 320).copy()
    for n in range(1, last + 1):
        now = int(clock[n - 2][4]) if n > 1 else 0
        before = int(clock[n - 3][4]) if n > 2 else 0
        pos = (int(clock[n - 2][6]), int(clock[n - 2][7])) if n > 1 else (0x10, 0)
        p.frame(now - before, pos[0] >= 0x12 and pos[1] >= 0x28)
        new = p.mean[:64000].reshape(200, 320).copy()
        if n % step == 0 or n in (1, 2, 3):
            pic = fr[int(clock[n - 1][3]) - 1][6].astype(int)
            rows = lambda a: (a != pic).sum(axis=1)
            seam = min(range(201), key=lambda y: rows(new)[:y].sum() + rows(old)[y:].sum())
            d = np.concatenate([new[:seam], old[seam:]]) - pic
            print('frame %d record %s ticks %d count %d seam %d: %d pixels differ, mean %.3f, most %d' % (
                n, int(clock[n - 1][3]) - 1, now, p.count, seam, (d != 0).sum(), d.mean(), abs(d).max()), flush=True)
        old = new


if __name__ == '__main__':
    main()
