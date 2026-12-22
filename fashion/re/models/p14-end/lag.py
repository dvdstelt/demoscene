"""Part 14's flight in a capture: how many timer ticks the picture of a record lies behind (r - the flight's first record), from the
frame clock. usage: python3 -B lag.py CAPTURE_PREFIX"""
import bisect
import sys

c = [l.split() for l in open(sys.argv[1] + '.clock') if l.startswith('14 ')]
f = [int(x[3]) for x in c]
n = [int(x[4]) for x in c]                      # the timer count when the frame is on the screen: the next frame's time
hist = {}
for k in range(f[0], f[-1]):
    i = bisect.bisect_right(f, k) - 1
    t = n[i - 1] if i else 0
    hist.setdefault((k - f[0]) // 100, []).append(k - f[0] - t)
for b, v in hist.items():
    print('records +%4d..: mean lag %.2f, %d..%d' % (b * 100, sum(v) / len(v), min(v), max(v)))
