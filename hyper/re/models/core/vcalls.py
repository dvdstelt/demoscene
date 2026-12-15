"""List the call sites of the video object's virtual functions (call [reg + n] after loading [0x45db60]+0x64).

usage: python3 vcalls.py [lo hi]   scan the code from lo to hi (default the whole of object 1) for 'call [reg + disp]'
with disp in the vtable's range and print the site, the offset and the instructions before it.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep  # noqa: E402

lo = int(sys.argv[1], 16) if len(sys.argv) > 1 else 0x400000
hi = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x44e2d8
IMG = rep.IMG
hits = {}
for i in range(lo - rep.BASE, hi - rep.BASE - 6):
    if IMG[i] != 0xff:
        continue
    m = IMG[i + 1]
    if (m & 0xf8) == 0x90 and (m & 7) != 4 and (m & 7) != 5:       # call [reg + disp32]
        d = int.from_bytes(IMG[i + 2:i + 6], 'little')
    elif (m & 0xf8) == 0x50 and (m & 7) != 4 and (m & 7) != 5:     # call [reg + disp8]
        d = IMG[i + 2]
    else:
        continue
    if d % 4 or d > 0x90:
        continue
    a = rep.BASE + i
    ins = next(rep.md.disasm(rep.rd(a, 8), a), None)
    if ins is None or ins.mnemonic != 'call':
        continue
    # the vtable pointer must have been loaded from [x + 0x64] within the previous few instructions
    pre = rep._before(i, 6)
    if not any('+ 0x64]' in s.op_str for s in pre):
        continue
    hits.setdefault(d, []).append(a)
for d in sorted(hits):
    print('+%#04x: %s' % (d, ' '.join('%x' % a for a in hits[d])))
