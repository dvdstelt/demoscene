"""print a few variables from a snapshot: snapinfo.py SNAP ADDR[:N] ... (code32 hex)"""
import sys, pickle
import unicorn  # needed for unpickling
s = pickle.load(open(sys.argv[1], 'rb'))
print(sorted(s.keys()))
mem = s['mem']
for a in sys.argv[2:]:
    if ':' in a:
        a, n = a.split(':'); n = int(n, 0)
    else:
        n = 16
    a = int(a, 16)
    b = bytes(mem[0x8fc0 + a:0x8fc0 + a + n])
    print('%05x: %s' % (a, b.hex(' ')))
