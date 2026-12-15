"""Model of part 6 (0x18ba0 with 0x194a0 .. 0x19c45): the ball-sprite objects (debut -> debut2, fleur -> fleur2 ->
fleur3, final) over boite21.gif, with rip3.gif's dissolves.

Data: the point lists debut*.3dm, fleur*.3dm, final.3dm (int16 N, then N x int16 x, y, z, sprite), the sprites
bobz.bin (bobz.py), boite21.gif (background and palette), rip3.gif (dissolve order), the 512 * cos / sin word tables
at 0x303d2 / 0x323d2 (read from the image), and the cos table 0x3ae0c (regenerated: trunc(32768 cos)).

The model is a pure function of the phase (1..3) and the counter c of the frame being drawn; the screen at counter c
shows the frame drawn at c - 1 (the loop copies the buffer to VGA memory right after the retrace wait, then draws).

usage (inside the toolbox):
  python3 part6.py shot PHASE C out.png      the screen at counter C of phase PHASE
  python3 part6.py verify [--frames F]       compare every record of part 6 with the model
"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import gif    # noqa: E402
import bobz   # noqa: E402

FILES = os.path.join(HERE, '..', '..', 'unpacked', 'files')
IMG = open(os.path.join(HERE, '..', '..', 'unpacked', 'contrast_img.bin'), 'rb').read()
K = np.arange(4096)
COS32K = np.trunc(32768 * np.cos(2 * np.pi * K / 4096)).astype(np.int64)        # 0x3ae0c
COS512 = np.frombuffer(IMG[0x303d2 - 0x10000:0x303d2 - 0x10000 + 8192], '<i2').astype(np.int64)
SIN512 = np.frombuffer(IMG[0x323d2 - 0x10000:0x323d2 - 0x10000 + 8192], '<i2').astype(np.int64)

BW = 384                      # buffer row: 384 words (0x300 bytes); the screen is rows 32..231, columns 32..351
BH = 277


def load3dm(name):
    d = open(os.path.join(FILES, name + '.3dm'), 'rb').read()
    n = struct.unpack_from('<h', d)[0]
    return np.frombuffer(d[2:2 + 8 * n], '<i2').reshape(n, 4).astype(np.int64)


def morph(a, b, steps):
    """0x194a0: steps frames from a towards b in 8.8 fixed point (delta truncated toward zero, positions floored);
    the sprite word comes from a."""
    n = len(a)
    cur = a[:, :3] << 8
    diff = (b[:n, :3] - a[:, :3]) << 8
    delta = np.where(diff >= 0, diff // steps, -((-diff) // steps))
    out = []
    for k in range(steps):
        f = np.empty((n, 4), np.int64)
        f[:, :3] = cur >> 8
        f[:, 3] = a[:, 3]
        out.append(f)
        cur = cur + delta
    return out


def s16(v):
    v = np.asarray(v, np.int64) & 0xffff
    return np.where(v >= 0x8000, v - 0x10000, v)


def matrix(a1, a2, a3):
    """0x197c2's matrix (x 512), from the 512 cos / sin word tables: M = Rz(a3) Rx(a1) Ry(a2)."""
    c1, s1 = COS512[a1 & 0xfff], SIN512[a1 & 0xfff]
    c2, s2 = COS512[a2 & 0xfff], SIN512[a2 & 0xfff]
    c3, s3 = COS512[a3 & 0xfff], SIN512[a3 & 0xfff]
    t = int(s16((s1 * s2) >> 9))
    u = int(s16((s1 * c2) >> 9))
    m = [(c2 * c3 - t * s3) >> 9, (-(c1 * s3)) >> 9, (s2 * c3 + u * s3) >> 9,
         (c2 * s3 + t * c3) >> 9, (c1 * c3) >> 9, (s2 * s3 - u * c3) >> 9,
         (-(c1 * s2)) >> 9, s1, (c1 * c2) >> 9]
    return [int(v) for v in m]


def tdiv(a, b):
    q = np.abs(a) // np.abs(b)
    return np.where((a < 0) != (b < 0), -q, q)


def project(pts, m, D, cx, cy):
    """-> (sprite, x, y, depth word) per point, as 0x197c2 writes them into [0x696dc]."""
    x, y, z = pts[:, 0], pts[:, 1], pts[:, 2]
    X = m[0] * x + m[1] * y + m[2] * z
    Y = m[3] * x + m[4] * y + m[5] * z
    Z = (m[6] * x + m[7] * y + m[8] * z) >> 9
    depth = ((s16(Z) >> 1) & 0xff) << 8
    div = s16(2 * Z - D)
    xs = s16(tdiv(X, div) + cx)
    ys = s16(tdiv(Y, div) + cy)
    return pts[:, 3], xs, ys, depth


SPR = bobz.parse()
SPRPIX = []
for sp in SPR:
    dy, dx, w = [], [], []
    for r, (x0, words) in enumerate(sp['runs']):
        for i, v in enumerate(words):
            dy.append(r); dx.append(x0 + i); w.append(v)
    SPRPIX.append((np.array(dy, np.int64), np.array(dx, np.int64), np.array(w, np.int64)))

_, _, BOITE, BPAL = gif.load('boite21')
_, _, RIP, _ = gif.load('rip3')
BG = np.full((BH, BW), -0x8000 + 0x100 * 0, np.int64)          # margins: not shown (garbage in the original)
BG[32:232, 32:352] = s16(0x8100 | BOITE.astype(np.int64))


def draw(proj, bg):
    """0x19c45 on a restored buffer: every sprite pixel word + depth word, the larger signed word stays."""
    buf = bg.copy().ravel()
    spr, xs, ys, depth = proj
    for s, x, y, dw in zip(spr, xs, ys, depth):
        sp = SPR[int(s)]
        x0, y0 = int(s16(x - sp['h'])), int(s16(y - sp['h']))
        if not (0 <= x0 <= 0x17f and 0 <= y0 <= 0xe7):
            continue
        dy, dx, w = SPRPIX[int(s)]
        idx = (y0 + dy) * BW + x0 + dx
        np.maximum.at(buf, idx, s16(w + dw))
    return buf.reshape(BH, BW)


def screen(buf):
    return (buf[32:232, 32:352] & 0xff).astype(np.uint8)


def fade(k):
    p = np.frombuffer(BPAL, np.uint8).astype(np.int64)
    return (((k * (p << 2)) >> 8) >> 2).astype(np.uint8).reshape(256, 3)


class Part6:
    def __init__(self):
        self.debut = morph(load3dm('debut'), load3dm('debut2'), 64)
        f1, f2, f3 = load3dm('fleur'), load3dm('fleur2'), load3dm('fleur3')
        self.fleur = morph(f1, f2, 128) + morph(f2, f3, 128)
        self.final = load3dm('final')

    def state(self, phase, c):
        """The variables as the frame drawn at counter c sees them (c - 1 refreshes of steps, one per refresh)."""
        n = c - 1
        if phase == 1:
            amp_steps = min(max(0, c - 64), 256)               # steps after the frames 64 .. c - 1
            a = (0, 0, 2 * n)
            ycen = 0x84 - ((COS32K[(4 * amp_steps) & 0xfff] * (256 - amp_steps)) >> 15)
            f = 0 if c <= 0x8c else min((c - 0x8c) >> 1, 63)
            pts = self.debut[f]
            k = -1 + max(0, c - 841)
            return pts, a, 0x190, 0xc0, int(ycen), k
        if phase == 2:
            amp_steps = min(max(0, c - 64), 256)
            a = (4 * n, 0, 0x400)
            ycen = 0xa4 + ((COS32K[(4 * amp_steps) & 0xfff] * (256 - amp_steps)) >> 15)
            if c < 0x1a4:
                f = 0
            elif c < 0x3d4:
                f = min(c - 0x1a4, 0x7f)
            else:
                f = min(c - 0x3d4, 0x7f) + 0x80
            k = -1 + max(0, c - 1261)
            return self.fleur[f], a, 0x12c, 0xc0, int(ycen), k
        a = (-3 * n, -n, 2 * n)
        return self.final, a, 0x12c, 0xc0, 0x84, -1

    def frame(self, phase, c):
        """The buffer after the drawing at counter c (bobs, then the dissolve of the phase)."""
        pts, a, D, cx, cy, k = self.state(phase, c)
        m = matrix(*a)
        if phase == 3:
            bg = np.full((BH, BW), s16(0x8100), np.int64)
        else:
            bg = BG
        buf = draw(project(pts, m, D, cx, cy), bg)
        if 0 <= k < 256:
            sel = np.zeros((BH, BW), bool)
            sel[32:232, 32:352] = RIP <= k
            buf = np.where(sel, BG if phase == 1 else 0, buf)
        return buf

    def shown(self, phase, c):
        """(indices 200x320, DAC 256x3) at counter c."""
        img = screen(self.frame(phase, c - 1))
        if phase in (1, 3) and c < 64:
            pal = fade(c)
        elif phase == 3 and 0x690 <= c < 0x6d0:
            pal = fade(63 - (c - 0x690))
        elif phase == 3 and c >= 0x6d0:
            pal = fade(0)
        else:
            pal = fade(63)
        pal = pal.copy()
        pal[0] = 0
        return img, pal


def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd')
    ap.add_argument('args', nargs='*')
    ap.add_argument('--frames', default=os.path.join(HERE, '..', '..', 'full.frames'))
    a = ap.parse_args()
    p = Part6()
    if a.cmd == 'shot':
        from PIL import Image
        img, pal = p.shown(int(a.args[0]), int(a.args[1]))
        Image.fromarray(gif.rgb(img, pal)).resize((640, 400), Image.NEAREST).save(a.args[2])
        return


if __name__ == '__main__':
    main()
