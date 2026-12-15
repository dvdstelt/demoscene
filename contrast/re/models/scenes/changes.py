"""Which refreshes of a .frames capture show a new picture (VGA memory changed since the previous record): the drawn
frame rate of a part (its loop copies each new picture at the top of an iteration, so picture changes = loop tops,
except for a picture identical to the one before).

usage: python3 changes.py FRAMES first last [--seg 500] [--list]
"""
import argparse
import os
import sys
from collections import Counter

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
from sheet import open_frames, indexed  # noqa: E402


def change_records(raw, a, b):
    prev = indexed(raw, a - 1)[0]
    out = []
    for k in range(a, b + 1):
        px = indexed(raw, k)[0]
        if (px != prev).any():
            out.append(k)
        prev = px
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('frames')
    ap.add_argument('first', type=int)
    ap.add_argument('last', type=int)
    ap.add_argument('--seg', type=int, default=500)
    ap.add_argument('--list', action='store_true')
    a = ap.parse_args()
    raw, n = open_frames(a.frames)
    ch = change_records(raw, a.first, min(a.last, n - 1))
    if a.list:
        print(ch)
    gaps = Counter(y - x for x, y in zip(ch, ch[1:]))
    print('records %d..%d: %d picture changes, gaps %s' % (a.first, min(a.last, n - 1), len(ch), dict(sorted(gaps.items()))))
    seg = {}
    for x, y in zip(ch, ch[1:]):
        s = (x - a.first) // a.seg
        seg.setdefault(s, Counter())[y - x] += 1
    for s in sorted(seg):
        c = seg[s]
        frames = sum(c.values())
        refr = sum(k * v for k, v in c.items())
        print('  records %5d..: %4d frames in %4d refreshes = %.1f frames/s %s' % (
            a.first + s * a.seg, frames, refr, 70.086 * frames / refr, dict(sorted(c.items()))))


if __name__ == '__main__':
    main()
