"""Check the fade-table arithmetic of 0x10f64 and the DAC write of 0x10ee0 against the capture: part 1's first
section fades black -> textdeb.bin with table step = counter / 2 (counter < 127). For each record the DAC must be
table[step] >> 2 with the counter of that record (`full.ticks`).

usage: python3 palcheck.py [first last]     (default 46 172: the first section, before the first sync edge)
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files  # noqa: E402
from sheet import open_frames, indexed, read_ticks  # noqa: E402


def fade_table(src, dst):
    """0x10f64: 64 palettes, 8-bit, step s = (src * 256 + s * 4 * (dst - src)) >> 8; src/dst None = black."""
    src = np.zeros(768, np.int64) if src is None else np.asarray(src, np.int64)
    dst = np.zeros(768, np.int64) if dst is None else np.asarray(dst, np.int64)
    cur = src << 8
    delta = (dst - src) * 4
    out = []
    for s in range(64):
        out.append((cur >> 8).astype(np.uint8))
        cur = cur + delta
    return np.array(out)


def dac(pal8):
    """0x10ee0: each 8-bit component >> 2."""
    return (np.asarray(pal8, np.uint8) >> 2).reshape(256, 3)


def main():
    first, last = (int(sys.argv[1]), int(sys.argv[2])) if len(sys.argv) > 2 else (46, 172)
    d = open(files.BIN, 'rb').read()
    ent = {n: (o, s) for n, o, s in files.entries(d)}
    o, s = ent['textdeb.bin']
    tab = fade_table(None, np.frombuffer(d[o:o + 768], np.uint8))
    raw, n = open_frames(os.path.join(HERE, '..', '..', 'full.frames'))
    t = read_ticks(os.path.join(HERE, '..', '..', 'full.ticks'))
    ok = bad = 0
    for k in range(first, last + 1):
        c = t[k].frames
        if c >= 127 or t[k].part != 1:
            continue
        px, pal = indexed(raw, k)
        want = dac(tab[c // 2])
        if (pal == want).all():
            ok += 1
        else:
            # which step is it?
            hit = [st for st in range(64) if (dac(tab[st]) == pal).all()]
            bad += 1
            if bad < 10:
                print('record %d counter %d: DAC is step %s, model step %d' % (k, c, hit, c // 2))
    print('records %d..%d with counter < 127: %d match, %d differ' % (first, last, ok, bad))


if __name__ == '__main__':
    main()
