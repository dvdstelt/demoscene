"""Part 14's room in integers, as the program draws it (notes-p14-end.md), compared with a capture.

usage (in the toolbox): python3 -B room.py CAPTURE_PREFIX [--save DIR] [FRAME ...]
FRAME = numbers of the part's drawn frames in CAPTURE_PREFIX.clock (the flight); s1, s2, s3 = the three still pictures.
Prints the number of pixels that differ from the capture's picture, and the faces over the filler's 314 pixels.
"""
import argparse
import inspect
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..')
sys.path[:0] = [RE, os.path.join(RE, 'models', 'engine')]
os.chdir(RE)
import engine  # noqa: E402
from sheet import open_frames  # noqa: E402

LIMIT, NEAR = 314, 320                       # the filler's largest face (0x24c9c, 0x24d52), the nearest zavg (0x24b92)
exec(inspect.getsource(engine.triangle).replace('300', 'LIMIT').replace('def triangle', 'def filler'), engine.__dict__ | {'LIMIT': LIMIT}, globals())

IMG = open('unpacked/files/14.bin', 'rb').read()[0x20:]
SINE, PERSP = 0x8700, 0x9100
SQUARES = IMG.find(open('unpacked/files/03.bin', 'rb').read()[0x20:][0x15ed0:0x15ed0 + 0x100])
PATH, KEYS, STEP = 0x27a24, struct.unpack_from('<I', IMG, 0x27af0)[0] // 12, struct.unpack_from('<I', IMG, 0x27af8)[0]
MAPS = {0xa2cb: 0x3cb5c, 0xa2cf: 0x4915c, 0xa2d3: 0x5575c, 0xa2d7: 0x61d5c, 0xa2db: 0x6e35c}


class Room(engine.Library):
    def __init__(self):
        super().__init__(IMG, SINE, PERSP, SQUARES)
        nv, nf, V, O, F, N = struct.unpack_from('<HHIIII', IMG, 0xaf54)
        self.o = engine.Object(IMG, nv, nf, V, O, N, F)
        self.uv = np.frombuffer(IMG, np.uint8, 8 * nv, O).reshape(-1, 8)[:, 6:8].astype(np.int64)      # the file's own u, v
        self.axes = np.frombuffer(IMG, np.int16, 6, 0x273b0).astype(int).reshape(2, 3)
        self.mat, at = [], 0xaedc
        while len(self.mat) < nf:
            n, p = struct.unpack_from('<II', IMG, at)
            self.mat += [p] * (n >> 4)
            at += 8
        self.tex = {p: np.concatenate([np.frombuffer(IMG, np.uint8, 195 * 256, a), np.zeros(61 * 256, np.uint8)])
                    for p, a in MAPS.items()}
        self.path = np.frombuffer(IMG, np.int16, 6 * KEYS, PATH).reshape(-1, 6).astype(int)

    def project(self, p, cx, cy):
        k = s16(p[:, 2] + 0x4000)
        r = self.persp[np.clip(k, 0, 0x4000 + NEAR) >> 3]
        x, y = s16(p[:, 0] * r >> 16), s16(p[:, 1] * r >> 16)
        return np.stack([s16(x + cx), s16(y - (y >> 3) + cy)], 1)

    def key(self, i, f=0):
        """0x27b62: the path at key i + f / 1024: angles, position"""
        a, b = self.path[i % KEYS], self.path[(i + 1) % KEYS]
        v = a * (1024 - f) + b * f >> 10
        return [int(x) & 0x7fe for x in v[:3]], [int(x) for x in v[3:]]

    def draw(self, angle, pos):
        p = self.rotate(self.o.v, angle, pos, (0, 0, 0))
        scr = self.project(p, 160, 100)
        uv = self.uv.copy()
        uv[:0x43a] = self.env(self.o.n2[:0x43a], angle, self.axes)
        buf, big = np.zeros((200, 320), np.uint8), 0
        for f in self.faces(p, scr, self.o.f, near=NEAR):
            i = self.o.f[f[1]]
            big += f[5] > LIMIT or np.ptp(scr[i, 1]) > LIMIT
            filler(self, buf, scr[i, 0], scr[i, 1], uv[i], f[2:], self.tex[self.mat[f[1]]])
        return buf, big


s16 = engine.s16


def still(room, k):
    """0x27cff: the angles are added up (it adds to eax where it should load it); eax = the position's z after 0x27b62,
    whose low byte the palette loop before it cleared"""
    (a, b, c), pos = room.key(k)
    a = ((pos[2] & ~0xff) + a) & 0x7fe
    b = (a + b) & 0x7fe
    return [a, b, (b + c) & 0x7fe], pos


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('capture')
    ap.add_argument('frames', nargs='*')
    ap.add_argument('--save')
    a = ap.parse_args()
    room = Room()
    frames = open_frames(a.capture + '.frames')
    clock = [l.split() for l in open(a.capture + '.clock') if l.startswith('14 ')]
    log = open(a.capture + '.log').read()
    start = int(log.split('part 14 starts: frame ')[1].split(',')[0])
    for w in a.frames or ['s1', 's2', 's3', '1', '30', '100', '200', '400']:
        if w[0] == 's':
            ang, pos = still(room, {'s1': 2, 's2': 8, 's3': 10}[w])
            near = range(start, int(clock[0][3]) if clock else len(frames), 20)
            tries = [(ang, pos, 'still')]
        else:
            k = int(w)
            f = int(clock[k - 1][3])
            near = range(f - 1, f + 3)
            t0 = int(clock[k - 2][4]) if k > 1 else 0
            tries = [room.key(STEP * t >> 10, STEP * t & 1023) + (t,) for t in range(max(t0 - 2, 0), t0 + 3)]
        best = None
        for ang, pos, t in tries:
            buf, big = room.draw(ang, pos)
            for g in near:
                if g < len(frames):
                    d = int((buf != frames[g][6]).sum()) if frames[g][6].shape == buf.shape else 64000
                    if best is None or d < best[0]:
                        best = (d, t, g, ang, pos, big, buf)
        d, t, g, ang, pos, big, buf = best
        print('%s: %d pixels differ, t %s, picture %d, angles %s position %s, %d faces too large' % (w, d, t, g, ang, pos, big), flush=True)
        if a.save:
            from PIL import Image
            pal = np.zeros((256, 3), np.uint8)
            for at, first, n in ((0x3c85c, 0, 40), (0x48ed4, 0x28, 8), (0x554ec, 0x30, 64), (0x61bac, 0x70, 80), (0x6e29c, 0xc0, 64)):
                pal[first:first + n] = np.frombuffer(IMG, np.uint8, 3 * n, at).reshape(-1, 3) * 4
            im = np.concatenate([pal[frames[g][6]], pal[buf]], 1)
            Image.fromarray(im).resize((1280, 480), Image.NEAREST).save(os.path.join(a.save, 'room_%s.png' % w))


if __name__ == '__main__':
    main()
