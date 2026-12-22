"""Contact sheets of a capture made with run_fashion.py.

usage: python3 sheet.py full.frames out.jpg [--every S] [--from T] [--to T] [--cols N] [--scale F]    one frame every S seconds
       python3 sheet.py full.frames out.jpg F1 F2 ...                                                 these frames
In Python: `from sheet import open_frames, rgb, read_ticks`: open_frames(path)[k] is the record (width, height, graphics,
border, start, palette (256, 3) 6-bit, pixels (h, w)); rgb(rec) the picture as 8-bit RGB; read_ticks(path) the .ticks rows.
"""
import argparse
import struct
import zlib

import numpy as np
from PIL import Image, ImageDraw


class Frames:
    def __init__(self, path):
        self.f = open(path, 'rb')
        self.index = np.fromfile(path.rsplit('.', 1)[0] + '.index', np.uint64)

    def __len__(self):
        return len(self.index) - 1

    def __getitem__(self, k):
        a, b = int(self.index[k]), int(self.index[k + 1])
        self.f.seek(a)
        d = zlib.decompress(self.f.read(b - a))
        w, h, g, border, start = struct.unpack_from('<HHBBH', d)
        pal = np.frombuffer(d, np.uint8, 768, 8).reshape(256, 3)
        return w, h, g, border, start, pal, np.frombuffer(d, np.uint8, w * h, 776).reshape(h, w)


def open_frames(path):
    return Frames(path)


def rgb(rec):
    w, h, g, border, start, pal, pix = rec
    if not g or not w:
        return np.zeros((200, 320, 3), np.uint8)
    p = pal.astype(np.uint16)
    return (p * 255 // 63).astype(np.uint8)[pix]


def read_ticks(path):
    return [l.split() for l in open(path) if not l.startswith('#')]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('frames')
    ap.add_argument('out')
    ap.add_argument('list', nargs='*', type=int)
    ap.add_argument('--every', type=float, default=2)
    ap.add_argument('--from', dest='t0', type=float, default=0)
    ap.add_argument('--to', dest='t1', type=float, default=1e9)
    ap.add_argument('--cols', type=int, default=6)
    ap.add_argument('--scale', type=float, default=0.75)
    a = ap.parse_args()
    fr = open_frames(a.frames)
    ticks = read_ticks(a.frames.rsplit('.', 1)[0] + '.ticks')
    sel = a.list
    if not sel:
        nxt = a.t0
        for i in range(min(len(ticks), len(fr))):
            t = float(ticks[i][1])
            if t >= nxt and t <= a.t1:
                sel.append(i)
                nxt = t + a.every
    cw, ch = int(320 * a.scale), int(240 * a.scale)
    rows = (len(sel) + a.cols - 1) // a.cols
    im = Image.new('RGB', (a.cols * (cw + 4), rows * (ch + 16)), (40, 40, 40))
    dr = ImageDraw.Draw(im)
    for n, k in enumerate(sel):
        x, y = n % a.cols * (cw + 4), n // a.cols * (ch + 16)
        im.paste(Image.fromarray(rgb(fr[k])).resize((cw, ch), Image.BILINEAR), (x, y + 13))
        t = ticks[k] if k < len(ticks) else None
        dr.text((x + 2, y + 1), '%d' % k + (' %.1f %s:%s p%s' % (float(t[1]), t[2], t[3], t[6]) if t else ''), fill=(255, 255, 0))
    im.save(a.out, quality=88)


if __name__ == '__main__':
    main()
