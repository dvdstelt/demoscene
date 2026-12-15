"""The shared text printer 0x3a304 (lays out one string into the 320x20 line buffer 0xafa) and the parts' page
layout 0x61538 / 0x6a83a (eight lines, 21 rows apart, from row 16), in Python.

mem: a code32 memory view with .arr(addr, n) and .b(addr, n) (snap.Mem). The font pixels at 0x23fa must be the
shifted ones (0x3a51a shifts them left by 6 at start-up), as in the snapshots.
"""
import numpy as np

FONT = 0x23fa          # 20 rows of 0x6e0 bytes, glyph k at column 32 k
STRIDE = 0x6e0
GLYPHS = 0xbb3a        # (character, width) pairs, 0 ends


def glyph_table(mem):
    g = mem.b(GLYPHS, 0x100)
    out = {}
    i = 0
    while g[i]:
        out.setdefault(g[i], (len(out), g[i + 1]))     # the first match wins (scan from the start)
        i += 2
    return out


def print_line(mem, s, centre=True):
    """s: bytes from [0xae8] (the byte at s[0] is skipped; the string ends at the byte 1). Returns 20x320 uint8."""
    font = mem.arr(FONT, 20 * STRIDE).reshape(20, STRIDE)
    gt = glyph_table(mem)
    line = np.zeros(20 * 320 + 64, np.uint8)            # 0xafa.. plus slack (the printer does not clip)
    x = 0
    if centre:
        w = 0
        i = 1
        while s[i] != 1:
            w += gt[s[i]][1] if s[i] in gt else 8
            i += 1
        x = (320 - w) >> 1                              # sar: a negative x would start left of the buffer
    i = 1
    while s[i] != 1:
        c = s[i]
        if c in gt:
            k, wd = gt[c]
            for r in range(20):
                o = x + r * 320
                line[o:o + wd] |= font[r, 32 * k:32 * k + wd]
            x += wd
        else:
            x += 8
        i += 1
    return line[:6400].reshape(20, 320)


def layout_page(mem, base):
    """0x61538 / 0x6a83a: text buffer (64000 bytes) for the page whose pointer is base ([0x5eed8] / [0x6826c])."""
    text = np.zeros(64000 + 6400, np.uint8)
    off = 0                                             # [0x5eeb4]
    dst = 0x1400                                        # [0x5eeb0] - [0xbbd8]: row 16
    data = mem.b(base, 0x200)
    lines = []
    while True:
        s = data[off:]
        line = print_line(mem, s)
        text[dst:dst + 6400] = line.reshape(-1)
        i = 1
        while s[i] != 1:
            i += 1
        lines.append(bytes(s[1:i]).decode('latin1'))
        off += i                                        # the next string starts at this 1
        if data[off + 2] == 2:                          # 1, x, 2: the end of the page
            break
        dst += 0x1a40                                   # 21 rows
    return text[:64000].reshape(200, 320), lines
