"""The 3D parts in the reference capture: when each is called, when its frame loop starts (the counter is 1), the
music position there, the first picture, the drawn frame rate, the last loop top and when the next part is called.

Uses full.parts, full.ticks (counter column) and full.frames (picture changes = loop tops).
usage: python3 timeline.py [full]
"""
import os
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import open_frames, read_ticks  # noqa: E402
from changes import change_records  # noqa: E402

PARTS3D = (3, 5, 7, 8, 9)


def main():
    pre = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..', 'full')
    parts = []
    for line in open(pre + '.parts'):
        if line.startswith('#'):
            continue
        f = line.split()
        parts.append((int(f[0]), int(f[2])))
    ticks = read_ticks(pre + '.ticks')
    raw, n = open_frames(pre + '.frames')
    last_tick = max(ticks)
    for i, (start, p) in enumerate(parts):
        if p not in PARTS3D:
            continue
        end = parts[i + 1][0] - 1 if i + 1 < len(parts) else min(last_tick, n - 1)
        end = min(end, last_tick - 1, n - 1)
        if start not in ticks:
            print('part %d: called at record %d (not in the .ticks yet)' % (p, start))
            continue
        # R0: the first record of the part whose counter is 1 (after the reset: the record before shows 0 or the old count)
        r0 = None
        for r in range(start, end + 1):
            t = ticks.get(r)
            if t and t.frames == 1 and (r == start or ticks[r - 1].frames != 1):
                r0 = r
                break
        t = ticks[start]
        print('part %d: called at record %d (music %d:%d)' % (p, start, t.order, t.row))
        if r0 is None:
            print('  no loop start found (capture not complete?)')
            continue
        t0 = ticks[r0]
        print('  counter 1 at record %d (music %d:%d, %.3f s); R - counter = %d' % (
            r0, t0.order, t0.row, t0.time, r0 - 1))
        ch = change_records(raw, r0, end)
        if not ch:
            continue
        print('  first picture change %d (c %d), last %d (c %d); part ends (next part called) at record %d '
              '(music %d:%d), counter there %d' % (ch[0], ticks[ch[0]].frames, ch[-1], ticks[ch[-1]].frames,
                                                   end + 1, ticks[end + 1].order if end + 1 in ticks else -1,
                                                   ticks[end + 1].row if end + 1 in ticks else -1,
                                                   ticks[end].frames))
        gaps = Counter(b - a for a, b in zip(ch, ch[1:]))
        refr = sum(k * v for k, v in gaps.items())
        print('  %d picture changes, refreshes between them %s: %.1f frames/s' % (
            len(ch), dict(sorted(gaps.items())), 70.086 * sum(gaps.values()) / max(refr, 1)))


if __name__ == '__main__':
    main()
