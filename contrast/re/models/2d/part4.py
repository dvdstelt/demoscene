"""Model of part 4 (0x184a0 with 0x18b38, 0x10010, 0x10064): the metaballs under the greetings, then final.gif
appearing in fond7.gif's order and vanishing in fond3.gif's order.

Everything is read from the files and the program image; the cos / sin tables (0x3ae0c / 0x40e0c, built at start-up
by 0x107ac) are regenerated as trunc(32768 * cos / sin(2 pi k / 4096)) (checked against a snapshot: exact).

usage (inside the toolbox):
  python3 part4.py verify [--frames ../../full.frames]   compare every record of part 4 with the model
  python3 part4.py shot C out.png                       the bob screen as it is shown at counter C
In Python: bob_vga(c) -> 64,000 indices shown at counter c; bob_dac(c) -> 256x3 (6-bit); field() the 96x96 bob.
"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import gif   # noqa: E402

IMG = open(os.path.join(HERE, '..', '..', 'unpacked', 'contrast_img.bin'), 'rb').read()
K = np.arange(4096)
COS = np.trunc(32768 * np.cos(2 * np.pi * K / 4096)).astype(np.int64)   # 0x3ae0c
SIN = np.trunc(32768 * np.sin(2 * np.pi * K / 4096)).astype(np.int64)   # 0x40e0c


def rd(a, n):
    return IMG[a - 0x10000:a - 0x10000 + n]


def bob_params():
    """10 x (B, A, dB, dA, D, C, dD, dC) at 0x3028c + 32 i (int32)."""
    return [struct.unpack('<8i', rd(0x3028c + 32 * i, 32)) for i in range(10)]


def field():
    """The 96 x 96 bob at [0x62a94] (0x185a3 .. 0x18659): row y, column x for y, x in -48..47."""
    f = np.zeros((96, 96), np.uint8)
    for yi, y in enumerate(range(-48, 48)):
        for xi, x in enumerate(range(-48, 48)):
            r = np.float32(np.sqrt(np.float32(x * x + y * y)))  # fsqrt, stored as float
            d = np.float32(r / np.float32(47.0))
            if r < np.float32(47.0 / 3.0):                     # 15.6667 at 0x3a4fa (float)
                v = (1.0 - float(d) * float(d) * 3.0) * 50.0
            elif r <= 47.0:
                v = (1.0 - float(d)) * 75.0 * (1.0 - float(d))
            else:
                v = 0.0
            f[yi, xi] = int(np.trunc(np.float32(v))) & 0xff    # truncated (0x1f3d0), stored as a byte
    return f


FIELD = field()
GW, GH, GREETS, GPAL = gif.load('greets')
GMASK = np.where(GREETS == 0, 0xff, 0).astype(np.uint8)


def positions(n):
    """Bob positions after n steps of the angles (one step per refresh): list of (x, y) arguments of 0x18b38."""
    out = []
    for (B, A, dB, dA, D, C, dD, dC) in bob_params():
        a, b, c, d = A + n * dA, B + n * dB, C + n * dC, D + n * dD
        y = ((SIN[c & 0xfff] + SIN[d & 0xfff]) * 0x34) >> 16
        x = ((COS[a & 0xfff] + COS[b & 0xfff]) * 0x70) >> 16
        out.append((int(np.int16(x)), int(np.int16(y))))
    return out


def bob_frame(n):
    """The back buffer drawn with the angles after n steps: 10 bobs added as dwords, then the greets column."""
    bb = bytearray(64000)
    fd = np.frombuffer(FIELD.tobytes(), '<u4').reshape(96, 24)
    for (x, y) in positions(n):
        base = x + 0x70 + (y + 0x34) * 320
        for r in range(96):
            o = base + r * 320
            row = np.frombuffer(bytes(bb[o:o + 96]), '<u4').astype(np.uint64)
            row = (row + fd[r].astype(np.uint64)) & 0xffffffff
            bb[o:o + 96] = row.astype('<u4').tobytes()
    a = np.frombuffer(bytes(bb), np.uint8).reshape(200, 320).copy()
    col = a[:, 96:224]
    a[:, 96:224] = (col & GMASK) | GREETS
    return a


def fade(pal8, k):
    """0x10f64 from black to pal8: palette k of 64 (8-bit components) = floor(k * 4 * v / 256)."""
    p = np.frombuffer(pal8, np.uint8).astype(np.int64)
    return ((k * (p << 2)) >> 8).astype(np.uint8)


BPAL = bytearray(GPAL)
BPAL[0:3] = b'\0\0\0'
BPAL = bytes(BPAL)


def bob_dac(c):
    """The DAC (6-bit) in the bob loop after the palette writes of the frame at counter c."""
    if c <= 63:
        k = c
    elif 0 <= c - 0x690 <= 63:
        k = 63 - (c - 0x690)
    else:
        k = 63 if c < 0x690 else 0
    return (fade(BPAL, k) >> 2).reshape(256, 3)


def bob_vga(c):
    """VGA memory at counter c (one frame per refresh): the frame drawn at counter c - 1, i.e. after c - 2 steps."""
    return bob_frame(c - 2)


def main():
    import argparse
    from sheet import open_frames, indexed, read_ticks
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd')
    ap.add_argument('args', nargs='*')
    ap.add_argument('--frames', default=os.path.join(HERE, '..', '..', 'full.frames'))
    a = ap.parse_args()
    if a.cmd == 'shot':
        from PIL import Image
        c = int(a.args[0])
        img = bob_vga(c)
        pal = bob_dac(c)
        Image.fromarray(gif.rgb(img, pal)).save(a.args[1])
        return
    if a.cmd == 'verify':
        raw, n = open_frames(a.frames)
        ticks = read_ticks(a.frames.rsplit('.', 1)[0] + '.ticks')
        f0 = min(ticks)
        recs = [k for k in sorted(ticks) if ticks[k].part == 4 and k - f0 < n]
        print('part 4 records', recs[0], '..', recs[-1], len(recs))
        _, _, fond7, _ = gif.load('fond7')
        _, _, fond3, _ = gif.load('fond3')
        _, _, final, fpal = gif.load('final')
        fdac = (np.frombuffer(fpal, np.uint8).reshape(256, 3) >> 2).copy()
        fdac[0] = 0
        seg, last = 0, None
        stats = {}
        for k in recs:
            t = ticks[k]
            c = t.frames
            if last is not None and c < last:
                seg += 1
            last = c
            px, pal = indexed(raw, k - f0)
            if seg == 1:
                img, dac = (bob_vga(c), bob_dac(c)) if c >= 2 else (np.zeros((200, 320), np.uint8), bob_dac(c))
            elif seg == 2:
                img, dac = np.where(fond7 < min(c, 256) - 1, final, 0), fdac
            elif seg == 3:
                img, dac = np.where(fond3 >= max(0, c - 551), final, 0), fdac
            else:
                continue
            d = int((img != px).sum())
            dd = int((dac != pal).any())
            s = stats.setdefault(seg, [0, 0, 0, None, None, []])
            s[0] += 1
            s[1] += d == 0
            s[2] += dd == 0
            s[3] = (k, c, t.order, t.row) if s[3] is None else s[3]
            s[4] = (k, c, t.order, t.row)
            if d and len(s[5]) < 5:
                s[5].append((k, c, d))
        for seg, (nrec, ok, okd, first, lastr, bad) in sorted(stats.items()):
            print('%s: records %d, pixels exact %d, DAC exact %d; first (record, counter, order, row) %s, last %s; '
                  'differing %s' % ('-ABC'[seg], nrec, ok, okd, first, lastr, bad))


if __name__ == '__main__':
    main()
