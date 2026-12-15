"""PARTS.md's numbers from full.ticks / full.parts / full.frames: per part its records, program time, music
positions, counter resets [0x44e20], records with a new picture (VGA changed), and contact sheets.

usage: python3 parts.py [--sheets]       (sheets go to runs/part<n>.jpg)
       python3 parts.py --events        the first record of every order and of every sync (W) row
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..')
sys.path.insert(0, RE)
from sheet import open_frames, indexed, read_ticks  # noqa: E402

HZ = 25175000 / (800 * 449)
T0 = 19 + 412 / 449          # refresh (in periods) of tmrSyncScr's retrace: the module start, the remake's time 0
NAMES = {1: 'intro (0x11720)', 2: 'bump and credits (0x127f0)', 3: '3D scenebis (0x15bd0)', 4: '2D final/fond/greets (0x184a0)',
         5: '3D cirk4 (0x16130)', 6: 'flowers (0x18ba0)', 7: '3D line3 (0x16644)', 8: '3D poto4 (0x16a7c)',
         9: '3D meduse and the end (0x16cf0)'}


def t_of(k):
    """remake time (s) of record k: the retrace of period k, counted from the module start"""
    return (k - 19) / HZ


def main():
    sheets = '--sheets' in sys.argv
    t = read_ticks(os.path.join(RE, 'full.ticks'))
    raw, n = open_frames(os.path.join(RE, 'full.frames'))
    last = min(max(t), n - 1)
    parts = [l.split() for l in open(os.path.join(RE, 'full.parts')) if not l.startswith('#')]
    starts = [(int(p[0]), int(p[2])) for p in parts]
    ended = open(os.path.join(RE, 'full.log')).read().strip().splitlines()[-30:]
    done = any(l.startswith('ended at frame') for l in ended)
    print('records 0..%d%s' % (last, '' if done else ' (capture still running)'))
    for i, (f0, pn) in enumerate(starts):
        if f0 > last:
            print("part %d (0x%s): starts at record %d, after the last record in full.ticks" % (pn, parts[i][3], f0))
            continue
        f1 = starts[i + 1][0] - 1 if i + 1 < len(starts) else last
        if f1 > last:
            f1 = last
        resets = []
        changed = 0
        prev = None
        firstpic = None
        for k in range(f0, f1 + 1):
            if k in t and k - 1 in t and t[k].frames < t[k - 1].frames:
                resets.append(k)
            px, pal = indexed(raw, k)
            h = hash(px.tobytes())
            if prev is not None and h != prev:
                changed += 1
            if firstpic is None and px.any():
                firstpic = k
            prev = h
        a, b = t[f0], t[f1]
        print('part %d %s: records %d..%d (%d), program time %.3f..%.3f s, remake t %.3f..%.3f s, music %d:%02d..%d:%02d'
              % (pn, NAMES[pn], f0, f1, f1 - f0 + 1, (f0 + 1) / HZ, (f1 + 1) / HZ, t_of(f0), t_of(f1), a.order, a.row,
                 b.order, b.row))
        print('   counter resets at records %s' % ', '.join('%d (%d:%02d)' % (k, t[k].order, t[k].row) for k in resets))
        print('   counter at the last record %d; records with a new picture %d; first non-zero picture %s'
              % (b.frames, changed, firstpic))
        if sheets:
            sel = list(np.linspace(f0, f1, 16).round().astype(int))
            out = os.path.join(HERE, 'runs', 'part%d.jpg' % pn)
            os.system('cd %s && python3 sheet.py full.frames %s %s --cols 4 --scale 0.75 > /dev/null' % (
                RE, out, ' '.join(str(k) for k in sel)))


def events():
    """first record of every order, and of every row with a W (sync) command"""
    sys.path.insert(0, HERE)
    import xmscan
    m = xmscan.load()
    t = read_ticks(os.path.join(RE, 'full.ticks'))
    first = {}
    for k in sorted(t):
        p = (t[k].order, t[k].row)
        if p[0] >= 0 and p not in first:
            first[p] = k
    print('order starts (order:record):')
    print('  ' + ' '.join('%d:%d' % (o, first[(o, 0)]) for o in range(len(m['orders'])) if (o, 0) in first))
    print('sync rows (order:row value record):')
    for o, pi in enumerate(m['orders']):
        for r, row in enumerate(m['pats'][pi]):
            for c, (n, i, v, fx, par) in enumerate(row):
                if fx == 0x20:
                    print('  %d:%02d W %d  record %s' % (o, r, par, first.get((o, r), '-')))


if __name__ == '__main__':
    if '--events' in sys.argv:
        events()
        sys.exit()
    main()
