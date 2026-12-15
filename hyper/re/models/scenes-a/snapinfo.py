"""Print what a part's start-up left in a snapshot: scene, camera list (names), the chosen camera, particle systems.
usage: python3 snapinfo.py snaps/fNNNN.snap"""
import os, pickle, struct, sys
import unicorn  # noqa: F401  (needed to unpickle)
HERE = os.path.dirname(os.path.abspath(__file__))
s = pickle.load(open(sys.argv[1], 'rb'))
m = s['mem']
rd = lambda a: struct.unpack_from('<I', m, a)[0]
rf = lambda a: struct.unpack_from('<f', m, a)[0]


def cstr(a):
    e = m.index(b'\0', a)
    return m[a:e].decode('latin1')


def name(o):
    p = rd(o + 0x74)
    return cstr(p) if 0 < p < len(m) else '?'


PARTS = {'space2': (0x475c74, 0x475c78), 'room3': (0x45dc10, 0x45dc14), 'dmoykk2': (0x4809a4, 0x4809a8),
         'hallu': (0x45dbe4, 0x45dbe8), 'piikit2': (0x45dc30, 0x45dc34), 'meta1': (0x480880, 0x480884)}
for part, (gs, gc) in PARTS.items():
    sc = rd(gs)
    if not sc: continue
    cams, c = [], rd(sc + 0xa0)
    while c and len(cams) < 10:
        cams.append(f'{name(c)}@{c:#x}'); c = rd(c + 0x80)
    cur = rd(gc)
    print(f'{part}: scene {sc:#x} cameras {cams} current {name(cur) if cur else None} frame {rd(sc + 0xe4)}')
print('counters', rd(0x45db9c), rd(0x45dba0), 'dt', rd(0x498948))
