"""Linear disassembly of [start, end) that restarts after undecodable bytes; writes to a file."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import rep
start, end, path = int(sys.argv[1], 16), int(sys.argv[2], 16), sys.argv[3]
out = []
a = start
while a < end:
    n = 0
    for ins in rep.md.disasm(rep.rd(a, end - a), a):
        out.append(rep.annotate(ins))
        a = ins.address + ins.size
        n += 1
    if a < end:
        out.append(f'{a:06x}: db {rep.rd(a,1)[0]:02x}')
        a += 1
open(path, 'w').write('\n'.join(out) + '\n')
print(len(out))
