"""Checks the closed forms of the engine's tables (notes-engine.md) against the parts' data.

usage (in fashion/re, inside the toolbox): python3 -B models/engine/tables.py
"""
import numpy as np

# part: sine table, perspective table, squares' centre (from the operands of rotate, project and envSetup)
AT = {3: (0x8598, 0x8f98, 0x15ed0)}


def find(n):
    img = open('unpacked/files/%02d.bin' % n, 'rb').read()[0x20:]
    ref = open('unpacked/files/03.bin', 'rb').read()[0x20:]
    return img, [img.find(ref[a:a + 0x100]) for a in AT[3]]


for n in (3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14):
    img, (s, p, q) = find(n)
    w = lambda a, c, t=np.int16: np.frombuffer(img, t, c, a).astype(int)
    line = 'part %02d: sine %x perspective %x squares %x' % (n, s, p, q)
    if s >= 0:
        k = np.arange(1024 + 256)
        line += '; sine max err %.2f' % np.abs(w(s, 1280) - 4096 * np.sin(k * 2 * np.pi / 1024)).max()
    if p >= 0:
        r = w(p, 2129, np.uint16)
        z = -0x4000 + 8 * np.arange(2129)
        a, b = np.polyfit(z, 1 / r, 1)
        d = -b / a
        c = -1 / a
        line += '; perspective r = %.0f / (%.1f - z), max err %.2f' % (c, d, np.abs(r - c / (d - z)).max())
    if q >= 0:
        i = np.arange(-1023, 1009)
        v = w(q - 2046, 2032, np.uint16)
        a, b, c = np.polyfit(i, v, 2)
        line += '; squares %.6f i2 %+.4f i %+.3f (1/%.3f), max err %.2f' % (a, b, c, 1 / a, np.abs(v - np.polyval([a, b, c], i)).max())
    print(line)
