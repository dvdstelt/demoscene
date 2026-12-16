"""Linear listings of the scenes-a ranges into dump/ (generated, not in Git)."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import rep
RANGES = {
    'space2': (0x403dd0, 0x40409c),
    'room3': (0x401ea0, 0x40213c),
    'dmoykk2': (0x4079d0, 0x407c90),
    'hallu': (0x401390, 0x401ea0),
    'piikit2': (0x40213c, 0x402e00),
    'meta1': (0x40727c, 0x4079d0),
    'beiso': (0x419470, 0x41aa6c),
}
for name, (a, b) in RANGES.items():
    out = []
    for ins in rep.md.disasm(rep.rd(a, b - a), a):
        out.append(rep.annotate(ins))
    open(os.path.join(HERE, 'dump', name + '.lst'), 'w').write('\n'.join(out) + '\n')
    print(name, len(out))
