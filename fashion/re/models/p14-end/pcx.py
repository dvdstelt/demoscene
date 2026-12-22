"""The end part's pictures: finds the PCX files in overlay file 15 the way 0x1de5e walks them, reads the show list (which
picture, how many units of 4 retraces) from main's code at 0x1eb5a, and says what changes from one picture to the next.

usage (in the toolbox): python3 -B pcx.py [SHEET.png]
"""
import os
import sys

import numpy as np
from PIL import Image

RE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
W, H = 320, 256


def main_image():
    return open(os.path.join(RE, 'unpacked', 'fashion_img.bin'), 'rb').read()


def pictures(d):
    """[(offset, pixels, palette)]: decoder 0x1de5e: runs until 0x14000 pixels, then a 0x0c byte and 768 palette bytes"""
    out, at = [], 0
    while at + 0x80 < len(d) and d[at + 3] == 8 and d[at + 0x41] == 1:
        p, px = at + 0x80, bytearray()
        while len(px) < W * H:
            b = d[p]
            p += 1
            if b >= 0xc0:
                px += bytes([d[p]]) * (b & 0x3f)
                p += 1
            else:
                px.append(b)
        assert d[p] == 0x0c, hex(p)
        out.append((at, np.frombuffer(bytes(px[:W * H]), np.uint8).reshape(H, W), d[p + 1:p + 0x301]))
        at = p + 0x301
    return out, at


def show_list(m):
    """[(picture number, units)] from the code: `mov esi, [0x1897e]` (8b 35 ..) starts the file again, `call 0x1de5e` decodes the
    next picture, `mov ecx, n; call 0x1e53e` shows it for n x 4 retraces"""
    a, end, nxt, shows = 0x1eb5a, 0x1f05f, 0, []
    while a < end:
        if m[a:a + 6] == bytes.fromhex('8b357e890100'):
            nxt = 0
            a += 6
        elif m[a] == 0xe8 and (a + 5 + int.from_bytes(m[a + 1:a + 5], 'little', signed=True)) == 0x1de5e:
            pic, nxt = nxt, nxt + 1
            a += 5
        elif m[a] == 0xe8 and (a + 5 + int.from_bytes(m[a + 1:a + 5], 'little', signed=True)) == 0x1e53e:
            shows.append((pic, int.from_bytes(m[a - 4:a], 'little')))
            a += 5
        else:
            a += 1
    return shows


if __name__ == '__main__':
    m = main_image()
    d = open(os.path.join(RE, 'unpacked', 'files', '15.bin'), 'rb').read()
    pics, end = pictures(d)
    print(len(pics), 'pictures, end', hex(end), 'of', hex(len(d)))
    pal = m[0x1e556:0x1e856]
    prev = None
    for i, (at, px, p) in enumerate(pics):
        ys, xs = np.nonzero(px != 0xdc) if (px == 0xdc).any() else np.nonzero(px != px[0, 0])
        line = '%2d at %#07x bg %02x box x %d..%d y %d..%d same palette %s' % (i, at, px[0, 0], xs.min(), xs.max(), ys.min(), ys.max(), p == pics[0][2])
        if prev is not None:
            ys, xs = np.nonzero(px != prev)
            if len(xs):
                line += '  changed %d px, x %d..%d y %d..%d' % (len(xs), xs.min(), xs.max(), ys.min(), ys.max())
        print(line)
        prev = px
    print('palette in main: max', max(pal), 'pcx palette max', max(pics[0][2]), 'pcx >> 2 equal:', bytes(b >> 2 for b in pics[0][2]) == pal)
    s = show_list(m)
    print(len(s), 'shows, units', sum(n for _, n in s), s)
    if len(sys.argv) > 1:
        table = (np.frombuffer(pal, np.uint8).reshape(256, 3) / 63 * 255 + 0.5).astype(np.uint8)
        cols = 6
        sheet = Image.new('RGB', (cols * W, (len(pics) + cols - 1) // cols * H))
        for i, (_, px, _) in enumerate(pics):
            sheet.paste(Image.fromarray(table[px]), (i % cols * W, i // cols * H))
        sheet.save(sys.argv[1])
