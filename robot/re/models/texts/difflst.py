"""side-by-side diff of two linear listings with addresses >= 0x50000 normalised: difflst.py A.lst B.lst"""
import re, sys, difflib
def load(fn):
    out = []
    for l in open(fn):
        m = re.match(r'([0-9a-f]+): (\S+)\s+(.*)', l.rstrip())
        if m:
            out.append((int(m.group(1), 16), m.group(3)))
    return out
def norm(s):
    return re.sub(r'0x([0-9a-f]+)', lambda m: 'X' if int(m.group(1), 16) >= 0x50000 else m.group(0), s)
a, b = load(sys.argv[1]), load(sys.argv[2])
na, nb = [norm(x[1]) for x in a], [norm(x[1]) for x in b]
sm = difflib.SequenceMatcher(None, na, nb, autojunk=False)
for op, i1, i2, j1, j2 in sm.get_opcodes():
    if op == 'equal':
        continue
    print('---', op)
    for i in range(i1, i2):
        print('  A %05x %s' % a[i])
    for j in range(j1, j2):
        print('  B %05x %s' % b[j])
