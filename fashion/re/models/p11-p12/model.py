"""Parts 11 and 12 in integers, as the program does it, checked against a capture (notes-p11-p12.md).

usage (in fashion/re, inside the toolbox):
    python3 -B models/p11-p12/model.py 11 CAPTURE FIRST N1 N2 ...     FIRST = the record that shows the part's drawn frame 1
    python3 -B models/p11-p12/model.py 12 CAPTURE FIRST N1 N2 ...     N = numbers of drawn frames
Prints, per drawn frame, how many pixels of the picture differ from the capture's palette indices, and by how much.
--save DIR writes the pairs as PNG (left the capture, right the model).
"""
import argparse
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [RE, os.path.join(RE, 'models', 'engine')]
os.chdir(RE)
from sheet import open_frames  # noqa: E402
import engine  # noqa: E402
from engine import Library, Object, cdiv, front, s16, triangle  # noqa: E402


def image(n):
    return open('unpacked/files/%02d.bin' % n, 'rb').read()[0x20:]


class Lib(Library):
    def visible(self, v, scr, idx, near, win):
        """engine.Library.faces with the key as the program computes it: the second vertex counts 1/4 + 1/16"""
        vis = []
        for i in range(len(idx) - 1, -1, -1):
            f = idx[i]
            X, Y = scr[f, 0], scr[f, 1]
            if X.min() > win[1] or X.max() < win[0] or Y.min() > win[3] or Y.max() < win[2]:
                continue
            o = front(X, Y)
            if o is None:
                continue
            z = [int(k) for k in v[f, 2]]
            q = z[1] >> 2
            zavg = (z[0] >> 1) + q + (q + z[2] >> 2)
            if zavg < -0x4000 or zavg > near:
                continue
            vis.append((zavg, i) + o)
        vis.sort(key=lambda t: t[0])
        return vis


# ---------------------------------------------------------------- part 11
class Part11:
    WIN = (0, 319, 0, 133)

    def __init__(self):
        self.img = img = image(11)
        self.lib = Lib(img, 0xbd30, 0xc730, 0x11708)
        u32 = lambda a: struct.unpack_from('<I', img, a)[0]
        self.obj = Object(img, 244, 484, u32(0x8568), u32(0x856c), u32(0x8574), u32(0x8570))
        self.axes = np.frombuffer(img, np.int16, 6, 0x11f0c).astype(int).reshape(2, 3)
        t = np.frombuffer(img, np.uint8, 256 * 195, 0x12a10)
        self.tex = np.concatenate([t, np.zeros(61 * 256, np.uint8)])

    def source(self, n):
        """what the engine draws in drawn frame n (1, 2, ..)"""
        a = [(k * n + o) & 0x7fe for k, o in ((10, 0), (14, 0), (12, 0x400))]
        p = self.lib.rotate(self.obj.v, a, (0, 0, 0), (0, 0, -600))
        uv = self.lib.env(self.obj.n2, a, self.axes)
        r = self.lib.persp[np.clip(p[:, 2] + 0x4000, 0, 0x4280) >> 3]
        x, y = p[:, 0] * r >> 16, p[:, 1] * r >> 16
        h = y >> 1
        scr = np.stack([x + 160, y - h + (h >> 2) + 66], 1)
        buf = np.zeros((134, 320), np.uint8)
        for f in self.lib.visible(p, scr, self.obj.f, 1000, self.WIN):
            i = self.obj.f[f[1]]
            triangle(self.lib, buf, scr[i, 0], scr[i, 1], uv[i], f[2:], self.tex, self.WIN)
        return buf[:133]

    def picture(self, n):
        """the feedback after frame n: b = (s + 3 b) >> 2 from an empty buffer, or from 40 frames back"""
        b = np.zeros((133, 320), int)
        for k in range(max(1, n - 40), n + 1):
            b = self.source(k).astype(int) + 3 * b >> 2
        return b


# ---------------------------------------------------------------- part 12
class Part12:
    def __init__(self):
        self.img = img = image(12)
        self.lib = Lib(img, 0x859c, 0x8f9c, 0x220b0)
        u32 = lambda a: struct.unpack_from('<I', img, a)[0]
        self.nv, nf = struct.unpack_from('<HH', img, 0xa080)
        out, faces = u32(0xa088), u32(0xa08c)
        self.f = (np.frombuffer(img, np.uint32, 4 * nf, faces).reshape(-1, 4)[:, :3].astype(np.int64) - out) // 8
        self.uv = np.frombuffer(img, np.uint8, 8 * self.nv, out).reshape(-1, 8)[:, 6:8].astype(np.int64)
        self.axes = np.frombuffer(img, np.int16, 6, 0x228b4).astype(int).reshape(2, 3)
        self.order = []                                             # the shapes, one after the other
        while u32(0x22e10 + 4 * len(self.order)) < 0x80000000:
            self.order.append(u32(0x22e10 + 4 * len(self.order)))
        words = lambda a: np.frombuffer(img, np.int16, 3 * self.nv, a).reshape(-1, 3).astype(np.int64)
        self.shapes = [[words(u32(u32(0x22e40 + 4 * i) + 4 * k)) for k in (0, 1)] for i in range(5)]
        tex = lambda a: np.concatenate([np.frombuffer(img, np.uint8, 256 * 195, a), np.zeros(61 * 256, np.uint8)])
        self.own, self.light = tex(0x23630), tex(0x2fc30)
        self.last = None

    def picture(self, n):
        lib = self.lib
        phase = 51 * n
        step, w = phase >> 9, (phase & 0x1ff) >> 1                  # the program adds 51 before it reads the phase
        a, b = (self.shapes[self.order[(step + k) % len(self.order)]] for k in (0, 1))
        v = a[0] * (256 - w) + b[0] * w >> 8
        n2 = (a[1] * (256 - w) + b[1] * w >> 8) & ~1
        sin = lambda k: int(lib.sin[(k * n & 0x7fe) >> 1])
        s = sin(0x1c) >> 2
        pre = (sin(0x22) >> 3, sin(0x1e) >> 4, int(s16(s + (s >> 2) - 2500 + 18 * (n - 1))))
        ang = [(sin(k) >> 4) & 0x7fe for k in (0x14, 0xe, 0x10)]
        p = lib.rotate(v, ang, pre, (0, 0, 0))
        scr = lib.project(p, 160, 100)
        env = lib.env(n2, ang, self.axes)
        own, light = np.zeros((200, 320), np.uint8), np.zeros((200, 320), np.uint8)
        for f in lib.visible(p, scr, self.f, 640, (0, 319, 0, 199)):
            i = self.f[f[1]]
            triangle(lib, own, scr[i, 0], scr[i, 1], self.uv[i], f[2:], self.own)
            triangle(lib, light, scr[i, 0], scr[i, 1], env[i], f[2:], self.light)
        return own.astype(int) + light


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('part', type=int)
    ap.add_argument('capture')
    ap.add_argument('first', type=int)
    ap.add_argument('n', type=int, nargs='+')
    ap.add_argument('--save')
    a = ap.parse_args()
    p = {11: Part11, 12: Part12}[a.part]()
    frames = open_frames(a.capture)
    for n in a.n:
        got = p.picture(n)
        best = []
        for d in (-1, 0, 1):
            rec = frames[a.first + n - 1 + d]
            want = rec[6].astype(int)
            e = np.abs(got - want[:got.shape[0]])
            best.append('%+d: %d px, mean %.3f' % (d, (e > 0).sum(), e.mean()))
        print(n, ' | '.join(best))
        if a.save:
            from PIL import Image
            rec = frames[a.first + n - 1]
            k = 4 if a.part == 11 else 6
            pair = np.concatenate([rec[6][:got.shape[0]], got.astype(np.uint8)], 1) * k
            Image.fromarray(pair.astype(np.uint8)).resize((1280, 480)).save(os.path.join(a.save, 'p%02d_%d.png' % (a.part, n)))


if __name__ == '__main__':
    main()
