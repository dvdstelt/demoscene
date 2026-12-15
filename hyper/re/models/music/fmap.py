"""List the functions (call targets) in an address range with the strings, bss globals and calls each references.

usage: python3 fmap.py 0x41c000 0x433000
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import rep  # noqa: E402

lo, hi = int(sys.argv[1], 16), int(sys.argv[2], 16)
targets = {}
for t, srcs in rep.call_targets().items():
    if len(srcs) >= 2 or rep.rd(t, 1)[0] in (0x55, 0x60, 0x53, 0x56, 0x57, 0x51, 0x52):
        targets.setdefault(t, []).extend(srcs)
# pointers in data that point into the range
for a in range(0x450000, rep.PROGRAM, 4):
    v = rep.rd32(a)
    if lo <= v < hi:
        targets.setdefault(v, []).append(a)
for t in sorted(x for x in targets if lo <= x < hi):
    lines = rep.func(t, 3000).split('\n') if hasattr(rep, 'func') else []
    strs, glob, calls = [], set(), []
    for l in lines:
        for m in re.finditer(r'"([^"]*)"', l):
            strs.append(m.group(1))
        for m in re.finditer(r'\[0x([0-9a-f]{6})\]', l):
            glob.add(m.group(1))
        m = re.search(r'call\s+0x([0-9a-f]+)', l)
        if m:
            calls.append(m.group(1))
    print('%x  n=%d callers=%s glob=%s calls=%s strs=%s' % (
        t, len(lines), ','.join('%x' % c for c in targets[t][:4]), ','.join(sorted(glob)[:8]),
        ','.join(calls[:10]), strs[:3]))
