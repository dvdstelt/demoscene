"""Raw material for the code map: every call target of object 1 with its caller count, the strings it refers to
(immediates that point at text in the data object) and the vtables that contain it.

usage: python3 codemap.py [lo hi] > runs/codemap.txt
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep  # noqa: E402

lo = int(sys.argv[1], 16) if len(sys.argv) > 1 else 0x400000
hi = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x44e2d8
IMG = rep.IMG
targets = rep.call_targets()
# code pointers stored in the data object (vtables, jump tables, callbacks)
ptrs = {}
for off in range(0x50000, 0x5db4c, 4):
    v = struct.unpack_from('<I', IMG, off)[0]
    if 0x400000 <= v < 0x44e2d8:
        ptrs.setdefault(v, []).append(rep.BASE + off)
starts = sorted(set(t for t in targets if lo <= t < hi) | set(p for p in ptrs if lo <= p < hi))


def text_at(a):
    if not (0x450000 <= a < 0x45db4c):
        return None
    s = rep.cstr(a)
    if len(s) >= 4 and all(32 <= ord(c) < 127 or c in '\n\r\t' for c in s):
        return s[:40]
    return None


for i, a in enumerate(starts):
    end = starts[i + 1] if i + 1 < len(starts) else hi
    strs = []
    for ins in rep.md.disasm(rep.rd(a, min(end - a, 0x4000)), a):
        for m in re.finditer(r'0x([0-9a-f]{6})\b', ins.op_str):
            s = text_at(int(m.group(1), 16))
            if s and s not in strs:
                strs.append(s)
    print('%06x size %5d callers %3d ptrs %-20s %s' % (
        a, end - a, len(targets.get(a, [])), ','.join('%x' % p for p in ptrs.get(a, [])[:2]),
        ' | '.join(repr(s) for s in strs[:4])))
