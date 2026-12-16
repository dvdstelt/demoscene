"""Check how the loader stores pictures: compare the writer's loaded bitmaps ([0x47b0c0 + 4 i] and the layer masks
[0x47b16c + 4 i]; beBITMAP objects: +0 width, +4 height, +8 w*h, +0xc type, +0x10 bits per pixel, +0x14 pixels,
+0x18 palette) in a snapshot with the files of Hyper.dat decoded independently (PIL).

usage: python3 bitmaps.py snaps/f432.snap
For each bitmap: the file with the same size whose pixels match, and how: type 8 = 32-bit little-endian 0xAARRGGBB
(A as stored), type 2 = 8-bit indices with a palette of 256 dwords 0x00RRGGBB.
"""
import io
import os
import pickle
import struct
import sys

import numpy as np
from PIL import Image
import unicorn  # noqa: F401

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import files  # noqa: E402

snap = pickle.load(open(sys.argv[1], 'rb'))
mem = snap['mem']
d = open(files.DAT, 'rb').read()
cands = {}
for name, off, size in files.entries(d):
    b = d[off:off + size]
    try:
        im = Image.open(io.BytesIO(b))
        im.load()
    except Exception:
        continue
    cands.setdefault(im.size, []).append((name, im))


def rd32(a):
    return struct.unpack_from('<I', mem, a)[0]


for base, what in ((0x47b0c0, 'picture'), (0x47b16c, 'mask')):
    for i in range(43):
        bmp = rd32(base + 4 * i)
        if not bmp:
            continue
        w, h, n, typ, bits, pix, pal = struct.unpack_from('<7I', mem, bmp)
        res = []
        for name, im in cands.get((w, h), []):
            if typ == 8:
                px = np.frombuffer(mem, np.uint8, w * h * 4, pix).reshape(h, w, 4)
                ref = np.asarray(im.convert('RGB'))
                same = np.array_equal(px[:, :, 2::-1], ref)
                alpha = sorted(set(np.unique(px[:, :, 3]).tolist()))[:4]
                if same:
                    res.append('%s (BGRA, alpha values %s)' % (name, alpha))
            elif typ == 2 and im.mode == 'P':
                idx = np.frombuffer(mem, np.uint8, w * h, pix).reshape(h, w)
                if np.array_equal(idx, np.asarray(im)):
                    p = np.frombuffer(mem, '<u4', 256, pal)
                    ref = np.asarray(im.getpalette()[:768], np.uint32).reshape(256, 3)
                    refp = (ref[:, 0] << 16) | (ref[:, 1] << 8) | ref[:, 2]
                    res.append('%s (indices equal, palette %s)' % (name, 'equal' if np.array_equal(p, refp) else 'DIFFERENT'))
        print('%s %2d %#x %dx%d type %d: %s' % (what, i, bmp, w, h, typ, '; '.join(res) or 'no match'))
