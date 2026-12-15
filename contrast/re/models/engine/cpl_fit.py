"""How the .cpl shade tables (64 x 256, cpl[s * 256 + t]) relate to the palette.

Tests cpl[s][t] == nearest(floor(pal[t] * clamp(s - 14, 2, 33) * c)) for a few constants c near 1/34, where pal is the
part's 8-bit GIF palette and nearest() is the nearest entry 1..255 by squared RGB distance (first minimum).
Prints the number of matching entries (of 16,384) per table and the rows with mismatches.

usage: python3 cpl_fit.py
"""
import os

import numpy as np
from PIL import Image

FILES = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'unpacked', 'files')
PAIRS = (('scene2.gif', 'scene2.cpl'), ('ref01.gif', 'ref01.cpl'), ('centre.gif', 'centre.cpl'), ('meduse.gif', 'meduse.cpl'))


def nearest(target, pal):
    d = ((pal[None, 1:, :] - target[:, None, :]) ** 2).sum(2)
    return d.argmin(1) + 1


def main():
    data = []
    for gif, cpl in PAIRS:
        pal = np.array(Image.open(os.path.join(FILES, gif)).getpalette()[:768], dtype=np.int64).reshape(256, 3)
        tab = np.frombuffer(open(os.path.join(FILES, cpl), 'rb').read(), dtype=np.uint8).reshape(64, 256)
        same = [s for s in range(64) if (tab[s] == tab[16]).all()], [s for s in range(64) if (tab[s] == tab[47]).all()]
        print('%s: rows equal to row 16: %s; rows equal to row 47: %s' % (cpl, same[0], same[1]))
        data.append((cpl, pal, tab))
    for c in (1 / 34, 0.02941, 0.0294):
        out = []
        for cpl, pal, tab in data:
            ok_total, bad = 0, []
            for s in range(64):
                k = min(max(s, 16), 47) - 14
                ok = nearest(np.floor(pal * (k * c)).astype(np.int64), pal) == tab[s]
                ok_total += int(ok.sum())
                if not ok.all():
                    bad.append((s, int((~ok).sum())))
            out.append('%s %d/16384 (mismatch rows %s)' % (cpl, ok_total, bad[:6]))
        print('c = %.6f:' % c, '; '.join(out))


if __name__ == '__main__':
    main()
