"""Clock relations from full.ticks / full.parts: the counter [0x44e20] per record (steps, resets), the music
position changes (first record of every order, the refresh of every row change), the parts.

usage: python3 clock.py [../../full]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import read_ticks  # noqa: E402

FRAME_HZ = 25175000 / (800 * 449)


def main():
    base = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..', 'full')
    t = read_ticks(base + '.ticks')
    ks = sorted(t)
    print('records', ks[0], '..', ks[-1])
    # counter steps
    odd = []
    resets = []
    for a, b in zip(ks, ks[1:]):
        d = t[b].frames - t[a].frames
        if d == 1:
            continue
        if t[b].frames <= 1 and t[a].frames > 1:
            resets.append((b, t[a].frames, t[b].frames, t[b].part, t[b].order, t[b].row))
        else:
            odd.append((b, t[a].frames, t[b].frames, t[b].part))
    print('counter: records where it does not step by 1 (record, before, after, part):')
    for r in odd[:40]:
        print('  ', r)
    print('counter resets (record, last value, new value, part, order, row):')
    for r in resets:
        print('  ', r)
    # program time vs record
    dev = max(abs(t[k].time - (k + 1) / FRAME_HZ) for k in ks)
    print('max |time - (k+1)/70.086| = %.2e s' % dev)
    # orders
    first = {}
    for k in ks:
        o = t[k].order
        if o >= 0 and o not in first:
            first[o] = k
    print('first record of each order:')
    print('  ' + ' '.join('%d:%d' % kv for kv in sorted(first.items())))
    os_ = sorted(first)
    print('refreshes per order: ' + ' '.join('%d' % (first[b] - first[a]) for a, b in zip(os_, os_[1:])))
    # parts
    parts = [l.split() for l in open(base + '.parts') if not l.startswith('#')]
    for p in parts:
        f = int(p[0])
        tk = t.get(f)
        print('part %s starts at record %s (program time %s s, music %s:%s, counter %s)' % (
            p[2], f, p[1], tk.order if tk else '?', tk.row if tk else '?', tk.frames if tk else '?'))


if __name__ == '__main__':
    main()
