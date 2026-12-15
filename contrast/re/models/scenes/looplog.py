"""Summarise a --scene-log of the scenes scope's run_contrast.py copy: per part the sync wait, the first and last
frame-loop iterations, the refreshes per drawn frame, and whether the animation frame [0x62a58] at each loop top
equals the refresh counter [0x44e20] - 1.

usage: python3 looplog.py LOG [LOG ...]
"""
import sys
from collections import Counter, defaultdict


def read(paths):
    ev = []
    for p in paths:
        for line in open(p):
            if line.startswith('#'):
                continue
            f = line.split()
            if len(f) < 14:
                continue
            ev.append({'kind': f[0], 'part': int(f[1]), 'frame': int(f[2]), 'counter': int(f[3]), 'c2': int(f[4]),
                       'anim': int(f[5]), 'amp': int(f[6]), 'p0': int(f[7]), 'p1': int(f[8]), 'eax': int(f[9], 16),
                       'edx': int(f[10], 16), 'order': int(f[11]), 'row': int(f[12]), 'sync': int(f[13])})
    return ev


def main():
    ev = read(sys.argv[1:])
    by = defaultdict(list)
    for e in ev:
        by[e['part']].append(e)
    for part, es in sorted(by.items()):
        print('== part %d' % part)
        for e in es:
            if e['kind'] not in ('top', 'distort', 'distorted', 'wire', 'feedback', 'fed', 'cam', 'pal', 'show',
                                 'showclr'):
                print('  %-10s refresh %6d counter %5d anim %5d music %3d:%-2d sync %d' % (
                    e['kind'], e['frame'], e['counter'], e['anim'], e['order'], e['row'], e['sync']))
        tops = [e for e in es if e['kind'] == 'top']
        if not tops:
            continue
        t0 = tops[0]
        print('  first top: refresh %d counter %d (refresh - counter = %d), music %d:%d' % (
            t0['frame'], t0['counter'], t0['frame'] - t0['counter'], t0['order'], t0['row']))
        t1 = tops[-1]
        print('  last top:  refresh %d counter %d anim %d, music %d:%d' % (
            t1['frame'], t1['counter'], t1['anim'], t1['order'], t1['row']))
        off = Counter(e['frame'] - e['counter'] for e in tops)
        print('  refresh - counter at the tops:', dict(off))
        bad = [e for e in tops if e['anim'] != e['counter'] - 1]
        print('  tops: %d, anim != counter - 1: %d %s' % (len(tops), len(bad),
                                                          [(e['frame'], e['counter'], e['anim']) for e in bad[:5]]))
        steps = Counter(b['counter'] - a['counter'] for a, b in zip(tops, tops[1:]))
        print('  refreshes per drawn frame:', dict(sorted(steps.items())))
        # per 500 counter values
        seg = defaultdict(Counter)
        for a, b in zip(tops, tops[1:]):
            seg[a['counter'] // 500 * 500][b['counter'] - a['counter']] += 1
        for k in sorted(seg):
            n = sum(seg[k].values())
            r = sum(s * c for s, c in seg[k].items())
            print('    counter %5d..: %4d frames in %4d refreshes (%.2f fps at 70.086 Hz) %s' % (
                k, n, r, 70.086 * n / r, dict(sorted(seg[k].items()))))


if __name__ == '__main__':
    main()
