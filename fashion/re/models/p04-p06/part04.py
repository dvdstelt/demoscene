"""Part 04 in integers, as in the program (notes-p04-p06.md): the turning object, the blurred buffer, the slow average.

usage (in fashion/re, inside the toolbox): python3 -B models/p04-p06/part04.py [LAST [STEP]]
Runs the part's frames 1 .. LAST (default 200) from its start and compares every STEP-th (default 20) with the capture
(dump/full.*): the number of pixels that differ, their mean difference and the largest. Writes the state of the last frame to
models/p04-p06/runs/p04_LAST.npz (the drawn, the blurred and the averaged buffer).
"""
import os
import sys

import numpy as np

sys.path.insert(0, '.')
sys.path.insert(0, 'models/engine')
from engine import Library, Object, s16, triangle  # noqa: E402
from sheet import open_frames  # noqa: E402

TEXTS = 0x12103                       # seven pointers to 320 x 50 pictures; the seventh is empty
NEAR = 5000                           # `faces` 0x11d04 drops a face whose depth key is larger


def load(n):
    return open('unpacked/files/%02d.bin' % n, 'rb').read()[0x20:]


class Part04:
    def __init__(self):
        img = self.img = load(4)
        self.lib = Library(img, 0xdc00, 0xe600, 0x14050)
        u32 = self.u32 = lambda a: int.from_bytes(img[a:a + 4], 'little')
        u16 = lambda a: int.from_bytes(img[a:a + 2], 'little')
        self.obj = Object(img, u16(0x82e8), u16(0x82ea), u32(0x82ec), u32(0x82f0), u32(0x82f8), u32(0x82f4))
        self.axes = np.frombuffer(img, np.int16, 6, 0x14854).astype(int).reshape(2, 3)
        self.tex = np.concatenate([np.frombuffer(img, np.uint8, 256 * 195, 0x34cb0), np.zeros(256 * 61, np.uint8)])
        self.drawn = np.zeros(64000, np.uint8)        # [0x8078]
        self.mean = np.zeros(64000, np.uint8)         # [0x8070]

    def text(self, state):
        a = self.u32(TEXTS + 4 * state)
        return np.frombuffer(self.img, np.uint8, 16000, a)

    def draw(self, n, ticks):
        """the object of the part's frame n (1, 2, ..) at `ticks` timer interrupts"""
        abc = [0, (2 * ticks) & 0x7fe, (4 * ticks) & 0x7fe]
        sine = lambda p: int(self.lib.sin[(p & 0x7fe) >> 1]) >> 6
        o = self.obj
        p = self.lib.rotate(o.v, abc, [0, 0, 0], [0, 0, int(s16(0xf18c))])
        scr = self.lib.project(p, 160 + sine(22 * n), 100 + sine(28 * n))
        uv = self.lib.env(o.n2, abc, self.axes)
        buf = self.drawn.reshape(200, 320)
        for f in self.lib.faces(p, scr, o.f, near=NEAR):
            i = o.f[f[1]]
            triangle(self.lib, buf, scr[i, 0], scr[i, 1], uv[i], f[2:], self.tex)

    def blur(self):
        a = np.concatenate([[0, 0], self.drawn, [0, 0]]).astype(int)
        b = (2 * a[2:-2] + a[:-4] + a[4:]) >> 2
        self.drawn[:63996] = b[:63996]                # the loop leaves out the last dword

    def frame(self, n, ticks):
        self.draw(n, ticks)
        self.blur()
        self.mean = ((self.drawn.astype(int) + 3 * self.mean.astype(int)) >> 2).astype(np.uint8)

    def screen(self, state):
        s = self.mean.copy()
        t = self.text(state)
        s[24000:40000] = np.where(t > 0, t, s[24000:40000])
        return s.reshape(200, 320)


def main():
    last = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    step = int(sys.argv[2]) if len(sys.argv) > 2 else 20
    clock = [l.split() for l in open('dump/full.clock') if l.startswith('04 ')]
    fr = open_frames('dump/full.frames')
    p = Part04()
    for n in range(1, last + 1):
        ticks = 0 if n == 1 else int(clock[n - 2][4])          # frame n reads the timer right after frame n - 1's key check
        p.frame(n, ticks)
        if n % step == 0 or n in (1, 2, 3):
            pic = fr[int(clock[n - 1][3])][6]
            best = min(((p.screen(s) != pic).sum(), s) for s in range(7))
            d = p.screen(best[1]).astype(int) - pic
            print('frame %d record %s ticks %d: %d pixels differ, mean %.3f, most %d, text %d' % (
                n, clock[n - 1][3], ticks, best[0], d.mean(), abs(d).max(), best[1]), flush=True)
    os.makedirs('models/p04-p06/runs', exist_ok=True)
    np.savez('models/p04-p06/runs/p04_%d.npz' % last, drawn=p.drawn, mean=p.mean)


if __name__ == '__main__':
    main()
