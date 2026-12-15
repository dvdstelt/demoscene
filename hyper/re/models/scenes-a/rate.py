"""Frames drawn per refresh in a range of the capture's .ticks, and which frame routine ran."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
from sheet import read_ticks
t = read_ticks(os.path.join(HERE, '..', '..', 'full.ticks'))
a, b = int(sys.argv[1]), int(sys.argv[2])
fr = [k for k in range(a, b) if k in t]
fns = {}
for k in fr:
    fns.setdefault(t[k].framefn, []).append(k)
for fn, ks in fns.items():
    k0, k1 = ks[0], ks[-1]
    d = t[k1].draws - t[k0].draws
    print(f'routine {fn:#x}: refreshes {k0}..{k1} ({k1-k0}), draws {d}, {d/max(1,k1-k0):.3f} per refresh, {59.94*d/max(1,k1-k0):.2f} fps')
# histogram of refreshes between draws
gaps = {}
last = None
for k in fr:
    if last is not None and t[k].draws != t[last].draws:
        pass
    last = k
prev = None; prevk = None
for k in fr:
    if prev is not None and t[k].draws > prev:
        g = k - prevk
        gaps[g] = gaps.get(g, 0) + 1
        prevk = k
    if prev is None: prevk = k
    prev = t[k].draws
print('refreshes between draw-count changes:', dict(sorted(gaps.items())))
