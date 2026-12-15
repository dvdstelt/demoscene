"""Linear sweep over the code object (skipping undecodable bytes) and print instructions whose operands match a regex.
usage: python3 grepcode.py REGEX [start end]"""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import rep
pat = re.compile(sys.argv[1])
a = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x400034
end = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x44e2d8
code = rep.rd(0x400000, end - 0x400000)
while a < end:
    got = False
    for ins in rep.md.disasm(code[a - 0x400000:], a):
        got = True
        txt = f'{ins.mnemonic} {ins.op_str}'
        if pat.search(txt):
            print(rep.annotate(ins))
        a = ins.address + ins.size
        if a >= end: break
    if a < end:
        a += 1
