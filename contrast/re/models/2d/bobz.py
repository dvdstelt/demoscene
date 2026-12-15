"""bobz.bin (16,384 bytes): 8 sprites of 2,048 bytes for part 6's ball renderer 0x19c45.

Sprite s at offset s * 2048:
  +0 uint16 hotspot h (subtracted from both screen x and y: the sprite's top-left is (x - h, y - h))
  +2 uint8  rows (the high byte of the word at +2 is not read)
  +4 rows times: uint8 count, uint8 start (BYTE offset into the 16-bit buffer row, so start / 2 pixels),
                 then count uint16 words: low byte = colour index (boite21's palette), high byte = height
The drawer adds the point's depth word (depth << 8) to each word and keeps the larger signed word (z-buffer).

usage: python3 bobz.py            prints each sprite's size, height and colour range, writes dump/bobz.png
"""
import os
import struct

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, '..', '..', 'unpacked', 'files', 'bobz.bin')


def parse(data=None):
    """-> list of 8 dicts: h, rows, colour (rows x W, -1 outside), height (rows x W), used bytes."""
    if data is None:
        data = open(FILE, 'rb').read()
    out = []
    for s in range(8):
        base = s * 2048
        h = struct.unpack_from('<H', data, base)[0]
        rows = data[base + 2]
        p = base + 4
        runs = []
        W = 0
        for r in range(rows):
            cnt, start = data[p], data[p + 1]
            p += 2
            words = struct.unpack_from('<%dH' % cnt, data, p)
            p += 2 * cnt
            assert start % 2 == 0
            runs.append((start // 2, words))
            W = max(W, start // 2 + cnt)
        col = -np.ones((rows, W), int)
        hgt = -np.ones((rows, W), int)
        for r, (x0, words) in enumerate(runs):
            for i, w in enumerate(words):
                col[r, x0 + i] = w & 0xff
                hgt[r, x0 + i] = w >> 8
        out.append(dict(h=h, rows=rows, width=W, colour=col, height=hgt, used=p - base, runs=runs))
    return out


if __name__ == '__main__':
    import sys
    sys.path.insert(0, HERE)
    import gif
    from PIL import Image
    sp = parse()
    _, _, _, pal = gif.load('boite21')
    p6 = gif.pal6(pal)
    tiles = []
    for s, d in enumerate(sp):
        m = d['colour'] >= 0
        if not m.any():
            print('sprite %d: hotspot %d rows %d (empty)' % (s, d['h'], d['rows']))
            continue
        print('sprite %d: hotspot %d rows %d width %d bytes %d colours %d..%d heights %d..%d' % (
            s, d['h'], d['rows'], d['width'], d['used'], d['colour'][m].min(), d['colour'][m].max(),
            d['height'][m].min(), d['height'][m].max()))
        print('  row starts/counts', [(x0, len(w)) for x0, w in d['runs']])
        img = np.zeros((40, 40, 3), np.uint8)
        c = np.where(m, d['colour'], 0)
        rgb = gif.rgb(c, p6)
        rgb[~m] = (0, 80, 0)
        img[:rgb.shape[0], :rgb.shape[1]] = rgb
        hh = np.where(m, d['height'] * 255 // max(1, d['height'][m].max()), 0).astype(np.uint8)
        img2 = np.zeros((40, 40, 3), np.uint8)
        img2[:hh.shape[0], :hh.shape[1]] = hh[..., None]
        tiles.append(np.concatenate([img, img2], 0))
    big = np.concatenate(tiles, 1)
    Image.fromarray(big).resize((big.shape[1] * 6, big.shape[0] * 6), Image.NEAREST).save(
        os.path.join(HERE, 'dump', 'bobz.png'))
