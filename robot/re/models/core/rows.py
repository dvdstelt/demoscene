"""The time of every music row (notes-core.md section 4): which player tick plays each row, its time (the GUS
timer interrupt of full.gus that runs the tick) and where that is in the refreshes of full.ticks.

Player ticks come from the 'tick' events (entry 0x3e24c, state before the tick) of the event logs
models/core/runs/p1..p7.ev, each taken for its own records; the times from full.gus ('<tick> irq t <time>').
A tick plays a new row when the speed countdown [0x3d981] runs out (it was 1 before the tick). Checks every record
of full.ticks: the position at the end of refresh k is the row of the last row-playing tick before that time.

  python3 models/core/rows.py      writes models/core/rows.txt and prints the summary
"""
import os, sys, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capture import events, ticks

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
RUNS = [('p1', 211), ('p2', 4168), ('p3', 5933), ('p4', 7594), ('p5', 9456), ('p6', 11217), ('p7', 12074)]
VT = {'320x200c4': 524, '320x240x': 527}


def gus_times():
    t = {}
    for ln in open(os.path.join(RE, 'full.gus')):
        f = ln.split()
        if len(f) == 4 and f[1] == 'irq' and f[2] == 't':
            t[int(f[0])] = float(f[3])
    return t


def player_ticks():
    """{tick: (order, row, rowword, pattern, countdown) before the tick}"""
    pre = {}
    clash = 0
    for name, k0 in RUNS:
        for e in events(os.path.join(HERE, 'runs', name + '.ev')):
            if e[0] == 'tick':
                v = (e[6], e[7], e[8], e[9], e[10])
                if e[11] in pre and pre[e[11]] != v:
                    clash += 1
                pre[e[11]] = v
    if clash:
        print('runs disagree on %d ticks' % clash)
    return pre


class Refreshes:
    """refresh start times and lengths from full.ticks (the refresh in which the mode changes takes the new mode's
    length, as the emulator computes it)"""
    def __init__(self, T):
        self.t = [r['t'] for r in T]
        self.T = T
        self.end = [T[k + 1]['t'] if k + 1 < len(T) else None for k in range(len(T))]

    def where(self, t):
        k = bisect.bisect_right(self.t, t) - 1
        e = self.end[k]
        if e is None:
            return k, None
        vt = VT.get(self.T[k]['mode'], 449)
        return k, (t - self.t[k]) / (e - self.t[k]) * vt


def main():
    T = ticks()
    R = Refreshes(T)
    gt = gus_times()
    pre = player_ticks()
    last = max(pre)
    rows = []          # (tick, order, row, pattern)
    delays = []
    for i in sorted(pre):
        if pre[i][4] != 1:
            continue
        post = pre.get(i + 1)
        if post is None:
            continue
        if (post[0], post[1]) == (pre[i][0], pre[i][1]) and rows:
            delays.append(i)
        rows.append((i, post[0], post[1], post[3]))
    # check against full.ticks: position at the end of every refresh
    starts = [gt[i] for i, o, r, p in rows]
    bad = []
    checked = 0
    for k, rec in enumerate(T):
        if k + 1 >= len(T) or rec['mtick'] == 0:
            continue
        te = T[k + 1]['t']
        j = bisect.bisect_left(starts, te) - 1     # a tick served exactly at the end comes after the record
        if j < 0 or rows[j][0] > last - 1:
            continue
        checked += 1
        if (rows[j][1], rows[j][2]) != (rec['order'], rec['row']):
            bad.append((k, rows[j][1:3], (rec['order'], rec['row']), round((te - starts[j]) * 1e6, 1)))
    with open(os.path.join(HERE, 'rows.txt'), 'w') as f:
        f.write('# every music row the player plays in the capture: order row (decimal; hex), the player tick that '
                'plays it (GUS timer interrupts served), its time (s, full.gus), ticks until the next row, the '
                'refresh and scan line of that time (full.ticks), the part\n')
        for j, (i, o, r, p) in enumerate(rows):
            n = rows[j + 1][0] - i if j + 1 < len(rows) else '-'
            k, line = R.where(gt[i])
            f.write('%2d %2d (%02x:%02x) tick %5d  %10.6f s  %s ticks  refresh %5d line %6.2f  %s\n' % (
                o, r, o, r, i, gt[i], n, k, line if line is not None else -1, T[k]['part']))
    # tick spacing (tempo)
    per = {}
    ii = sorted(gt)
    for a, b in zip(ii, ii[1:]):
        d = round((gt[b] - gt[a]) * 1e6)
        per[d] = per.get(d, 0) + 1
    print('player ticks %d..%d, rows played %d (first %d:%02d at tick %d, %.6f s; last %d:%02d at tick %d)' % (
        min(pre), last, len(rows), rows[0][1], rows[0][2], rows[0][0], gt[rows[0][0]], rows[-1][1], rows[-1][2],
        rows[-1][0]))
    print('rows that repeat the previous position (pattern delay or loop): %s' % delays[:20])
    sp = {}
    for j in range(len(rows) - 1):
        d = rows[j + 1][0] - rows[j][0]
        sp[d] = sp.get(d, 0) + 1
    print('ticks per row: %s' % sorted(sp.items()))
    print('intervals between timer interrupts (us: count, most common): %s' % sorted(per.items(), key=lambda x: -x[1])[:8])
    print('full.ticks positions checked: %d records, %d disagree %s' % (checked, len(bad), bad[:5]))
    orders = {}
    for i, o, r, p in rows:
        orders.setdefault(o, []).append(r)
    short = {o: (len(v), v[0], v[-1]) for o, v in orders.items() if len(v) != 64 or v[0] != 0}
    print('orders with other than rows 0..63: %s' % short)


if __name__ == '__main__':
    main()
