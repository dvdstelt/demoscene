"""The part timeline of the capture (PARTS.md): parts are the runs of records with the same frame routine
[0x45dbb8] in full.ticks; for each: first and last record, music position, script entries, frames drawn, the
records that show a new picture, the counters, and a contact sheet.

usage: python3 parts.py [--prefix ../../full] [--sheets] [--events]
  --sheets   write runs/part<n>.jpg (8 records spread over each part)
  --events   list every script entry with its record and the music position the player had then
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import open_frames, rgb, read_ticks  # noqa: E402

HZ = 25175000 / (800 * 525)
ap = argparse.ArgumentParser()
ap.add_argument('--prefix', default=os.path.join(HERE, '..', '..', 'full'))
ap.add_argument('--sheets', action='store_true')
ap.add_argument('--events', action='store_true')
ap.add_argument('--no-writer', action='store_true', help='with --events: leave out the writer commands (0x4052c4)')
ap.add_argument('--syncs', action='store_true', help='count the song\'s sync values (effect W) per part and range')
ap.add_argument('--k0', type=float, default=None, help='record of t = 0 (default: first record with a music position)')
a = ap.parse_args()

ticks = read_ticks(a.prefix + '.ticks')
script = []
for line in open(a.prefix + '.script'):
    if line.startswith('#'):
        continue
    f = line.split()
    script.append((int(f[0]), float(f[1]), int(f[2]), int(f[3]), int(f[4]), int(f[5]), int(f[6], 16),
                   int(f[7]), int(f[8]), int(f[9])))
raw, nrec = open_frames(a.prefix + '.frames')
ks = sorted(k for k in ticks if k < nrec)
k0 = a.k0 if a.k0 is not None else next(k for k in ks if ticks[k].order >= 0)

# records with a new picture (differs from the record before)
new = {}
prev = None
for k in ks:
    cur = rgb(raw, k)
    new[k] = prev is None or not np.array_equal(cur, prev)
    prev = cur

parts = []
for k in ks:
    fn = ticks[k].framefn
    if not parts or parts[-1]['fn'] != fn:
        parts.append({'fn': fn, 'first': k, 'last': k})
    else:
        parts[-1]['last'] = k


def pos(k):
    t = ticks[k]
    return '%d:%02d' % (t.order, t.row) if t.order >= 0 else '-'


def tm(k):
    return (k - k0) / HZ


print('records %d..%d, t = (k - %s) / %.5f' % (ks[0], ks[-1], k0, HZ))
print('| # | frame routine | records | t (s) | music | entries in it (index: routine (args)); writer commands |'
      ' [0x45db9c] first..last | frames drawn | drawn per refresh | new pictures per second |')
print('|---|---|---|---|---|---|---|---|---|---|')
WRITER = 0x4052c4
for n, p in enumerate(parts):
    f, l = p['first'], p['last']
    ents = [s for s in script if f <= s[0] <= l]
    other = [s for s in ents if s[6] != WRITER]
    nw = len(ents) - len(other)
    d0 = ticks[f - 1].draws if f - 1 in ticks else 0
    d1 = ticks[l].draws
    nn = sum(1 for k in range(f, l + 1) if new.get(k))
    desc = ', '.join('%d: %x%s' % (s[2], s[6], '(%d)' % s[7] if s[5] == 1 else '') for s in other)
    if nw:
        desc += '; %d writer' % nw
    print('| %d | %x | %d..%d | %.3f..%.3f | %s..%s | %s | %d..%d | %d | %.3f | %.1f |' % (
        n, p['fn'], f, l, tm(f), tm(l + 1), pos(f), pos(l), desc, ticks[f].refresh, ticks[l].refresh,
        d1 - d0, (d1 - d0) / max(1, l - f + 1), nn * HZ / max(1, l - f + 1)))

if a.events:
    print()
    print('| index | record | time | entry order:row | player order:row then | type | routine | args |')
    print('|---|---|---|---|---|---|---|---|')
    for s in script:
        if a.no_writer and s[6] == 0x4052c4:
            continue
        k = s[0]
        print('| %d | %d | %.3f | %d:%02d | %s | %d | %x | %d %d %d |' % (
            s[2], k, s[1] - (k0 + 1) / HZ, s[3], s[4], pos(k) if k in ticks else '?', s[5], s[6],
            s[7], s[8], s[9]))

if a.sheets:
    os.makedirs(os.path.join(HERE, 'runs'), exist_ok=True)
    for n, p in enumerate(parts):
        f, l = p['first'], p['last']
        sel = sorted(set(int(round(f + (l - f) * i / 7)) for i in range(8)))
        cw, ch = 320, 240
        sheet = Image.new('RGB', (cw * 4, ch * ((len(sel) + 3) // 4)))
        d = ImageDraw.Draw(sheet)
        for i, k in enumerate(sel):
            x, y = (i % 4) * cw, (i // 4) * ch
            sheet.paste(Image.fromarray(rgb(raw, k)), (x, y))
            d.text((x + 3, y + 2), 'r%d %.2fs %s c%d' % (k, tm(k), pos(k), ticks[k].refresh), fill=(255, 255, 0))
        sheet.save(os.path.join(HERE, 'runs', 'part%02d.jpg' % n), quality=85)


def song_syncs():
    """(order, row, value) of every W effect in Hypermmx.xm, in song order (order 0 breaks at row 31)."""
    import struct
    x = open(os.path.join(HERE, '..', '..', '..', 'original', 'Hypermmx.xm'), 'rb').read()
    hs, ln, rs, ch, pt = struct.unpack_from('<IHHHH', x, 60)
    order = list(x[80:80 + ln])
    off = 60 + hs
    pats = {}
    for pn in range(pt):
        phl, pk, rows, psz = struct.unpack_from('<IBHH', x, off)
        pats[pn] = (off + phl, rows, psz)
        off += phl + psz
    out = []
    for oi, pn in enumerate(order):
        o, rows, psz = pats[pn]
        i = o
        for r in range(rows if psz else 0):
            brk = False
            for c in range(ch):
                b = x[i]
                if b & 0x80:
                    i += 1
                    v = []
                    for bit in range(5):
                        if b & (1 << bit):
                            v.append(x[i])
                            i += 1
                        else:
                            v.append(None)
                else:
                    v = list(x[i:i + 5])
                    i += 5
                if v[3] == 32 and v[4] is not None:
                    out.append((oi, r, v[4]))
                if v[3] == 13:
                    brk = True
            if brk:
                break
    return out


if a.syncs:
    RANGES = ((0x00, 0x0f, 'flash 9'), (0x10, 0x1f, 'blur'), (0x20, 0x2f, 'flash 10'), (0x30, 0x3f, 'flash 11'),
              (0x40, 0x4f, 'flash 12'), (0x50, 0xff, 'nothing'))
    sy = song_syncs()
    print()
    print('| # | music | sync values (count by handler) |')
    print('|---|---|---|')
    # a part gets the rows from where the previous part's got to, up to the row its successor starts at; the
    # last part with a music position also gets the row of its last record (the song stops after it)
    lo = (0, 0)
    for n, p in enumerate(parts):
        f, l = p['first'], p['last']
        if ticks[l].order < 0:
            continue
        nxt = ticks[parts[n + 1]['first']] if n + 1 < len(parts) else None
        if nxt is not None and nxt.order >= 0:
            hi = (nxt.order, nxt.row)
        else:
            hi = (ticks[l].order, ticks[l].row + 1)
        vals = [v for (o, r, v) in sy if lo <= (o, r) < hi]
        lo = hi
        cnt = []
        for a0, a1, name in RANGES:
            k = [v for v in vals if a0 <= v <= a1]
            if k:
                cnt.append('%s %d (%s)' % (name, len(k), ', '.join('%#x' % v for v in sorted(set(k)))))
        print('| %d | %s..%s | %s |' % (n, pos(f), pos(l), '; '.join(cnt)))
