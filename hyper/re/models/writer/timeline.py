"""The writer's script entries with the capture's frames (full.script) as Markdown table rows for notes-writer.md.

Lyric cards are named only by file name."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import script as S

frames = {}
p = os.path.join(HERE, '..', '..', 'full.script')
for line in open(p):
    if line.startswith('#'):
        continue
    f = line.split()
    frames[int(f[2])] = int(f[0])

TYPE = {}
import struct, rep
for i in range(43):
    e = struct.unpack('<IIffIfIII', rep.rd(0x454dec + 36 * i, 36))
    TYPE[i] = e

for i, o, r, t, fn, a1, a2, a3 in S.entries():
    if fn not in (0x4052c4, 0x401210, 0x4011d0, 0x4011e4, 0x401248, 0x401254, 0x401260):
        continue
    fr = frames.get(i, '')
    if fn == 0x4052c4:
        what = S.describe(fn, t, a1, a2, a3)
    else:
        what = {0x401210: f'0x401210({a1}): blur {a1}, zoom {a1} if enabled', 0x4011d0: '0x4011d0: white flash, x0.96 per refresh',
                0x4011e4: '0x4011e4: white flash, x0.8 per refresh', 0x401248: '0x401248: zoom on', 0x401254: '0x401254: zoom off',
                0x401260: f'0x401260({a1}): line wobble {a1}'}[fn]
    print(f'| {i} | {o}:{r:02d} | {fr} | {what} |')
