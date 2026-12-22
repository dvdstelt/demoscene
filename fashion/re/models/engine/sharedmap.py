"""Finds the shared library's routines in every part: walks each overlay program's code from its entry point and compares
the functions by their instructions, without the operands' addresses. Prints the Markdown table of NOTES.md.

usage (in fashion/re, inside the toolbox): python3 -B models/engine/sharedmap.py [--all]   (--all: also unnamed functions)
"""
import collections
import difflib
import re
import sys

import capstone

NAMES = [('init', 3, 0x8046), ('getmem', 3, 0x8057), ('key', 3, 0x8095), ('vsync', 3, 0x81d5), ('timerReset', 3, 0x8280),
         ('timerDelta', 3, 0x8297), ('waitMusic', 3, 0x82c7), ('musicReached', 4, 0x120ee), ('setMode', 5, 0x81e0),
         ('boxReset', 3, 0x82e6), ('boxCopy', 3, 0x830b), ('divTable', 3, 0xa042), ('rotate', 3, 0x10e10),
         ('project', 3, 0x110e4), ('faces', 3, 0x13bfc), ('sort', 3, 0x13eeb), ('triangle', 3, 0x13fa8), ('envSetup', 3, 0x166f8),
         ('envMap', 3, 0x16900), ('drawFaces', 3, 0x1698c), ('drawFaces1', 4, 0x14b0c), ('palFade', 3, 0x16a33),
         ('palLoad', 4, 0x14b30), ('blitPlanar', 5, 0x853d)]
PARTS = range(3, 15)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def functions(n):
    d = open('unpacked/files/%02d.bin' % n, 'rb').read()
    img, todo, out = d[0x20:], [int.from_bytes(d[6:10], 'little')], {}
    while todo:
        a = todo.pop()
        if a in out or a >= len(img):
            continue
        seen, q = {}, [a]
        while q:
            x = q.pop()
            while x not in seen and 0 <= x < len(img):
                ins = next(md.disasm(img[x:x + 15], x), None)
                if not ins:
                    break
                seen[x] = ins
                m, o = ins.mnemonic, ins.op_str
                if m == 'call' and o.startswith('0x'):
                    todo.append(int(o, 16))
                if m.startswith('j') and o.startswith('0x'):
                    q.append(int(o, 16))
                if m in ('ret', 'retf', 'iretd', 'jmp'):
                    break
                x += ins.size
        out[a] = [seen[k].mnemonic + ' ' + re.sub(r'0x[0-9a-f]+', '#', seen[k].op_str) for k in sorted(seen)]
    return out


parts = {n: functions(n) for n in PARTS}
print('| routine | ' + ' | '.join('%02d' % n for n in PARTS) + ' |\n|---|' + '---|' * len(PARTS))
named = collections.defaultdict(set)
for name, n0, a0 in NAMES:
    ref, row = parts[n0].get(a0), []
    if ref is None:
        sys.exit('%s: no function at %#x in part %d' % (name, a0, n0))
    for n in PARTS:
        best = max(((difflib.SequenceMatcher(None, ref, f, autojunk=False).ratio(), a) for a, f in parts[n].items()
                    if 0.6 < len(f) / len(ref) < 1.7), default=(0, 0))
        ok = best[0] > (0.97 if len(ref) < 20 else 0.8)
        row.append('%x%s' % (best[1], '' if best[0] == 1 else '*') if ok else '')
        if ok:
            named[n].add(best[1])
    print('| %s | ' % name + ' | '.join(row) + ' |')
if '--all' in sys.argv:
    for n in PARTS:
        print(n, 'own:', ' '.join('%x(%d)' % (a, len(f)) for a, f in sorted(parts[n].items()) if a not in named[n]))
