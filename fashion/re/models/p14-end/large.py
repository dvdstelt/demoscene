"""Along part 14's flight: the faces the filler refuses (over 314 pixels) and the ones with a vertex nearer than the projection's
limit (z > 320), and how many pixels of the window the refused ones would cover.

usage (in the toolbox): python3 -B large.py [STEP]
"""
import sys

import numpy as np

from room import LIMIT, NEAR, STEP, Room, still
from PIL import Image, ImageDraw

room = Room()


def look(angle, pos):
    p = room.rotate(room.o.v, angle, pos, (0, 0, 0))
    scr = room.project(p, 160, 100)
    vis = room.faces(p, scr, room.o.f, near=NEAR)
    im = Image.new('L', (320, 200))
    d = ImageDraw.Draw(im)
    big = clamped = 0
    for f in vis:                                    # painter's order: what later faces cover does not count
        i = room.o.f[f[1]]
        over = f[5] > LIMIT or np.ptp(scr[i, 1]) > LIMIT
        big += over
        clamped += p[i, 2].max() > NEAR
        d.polygon([tuple(int(c) for c in scr[k]) for k in i], fill=255 if over else 1)
    a = np.asarray(im)
    return len(vis), big, clamped, int((a == 255).sum()), int((a == 0).sum())


for k in (2, 8, 10):
    print('still, key', k, look(*still(room, k)))
for t in range(0, 2530, int(sys.argv[1]) if len(sys.argv) > 1 else 10):
    n = look(*room.key(STEP * t >> 10, STEP * t & 1023))
    if n[1] or n[2] or n[4] > 0:
        print('t %4d key %.2f: %d faces, %d refused, %d with a clamped vertex, %d pixels refused, %d empty' % ((t, STEP * t / 1024) + n))
