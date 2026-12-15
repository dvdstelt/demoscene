"""Print the scene set-up of a 3D part from a snapshot taken inside its frame loop: camera track length, objects
with their track lengths, buffers, tables.

usage: python3 snapinfo.py SNAP
"""
import pickle
import struct
import sys

import unicorn  # noqa: F401  (the pickle holds unicorn contexts)

snap = pickle.load(open(sys.argv[1], 'rb'))
mem = snap['mem']


def rd32(a): return struct.unpack_from('<I', mem, a)[0]
def rds32(a): return struct.unpack_from('<i', mem, a)[0]
def rd16(a): return struct.unpack_from('<h', mem, a)[0]


cam = 0x6292c
print('frame', snap['st']['frame'], 'counter', rds32(0x44e20), 'anim', rds32(0x62a58))
print('camera: frames %d, [+2] %d, pos table %#x, target table %#x, roll table %#x, [+0x6c] %d [+0x6e] %d' % (
    rd16(cam), rd16(cam + 2), rd32(cam + 4), rd32(cam + 8), rd32(cam + 0xc), rd16(cam + 0x6c), rd16(cam + 0x6e)))
print('camera now: pos', [rds32(cam + 0x10 + 4 * i) for i in range(3)], 'target', [rds32(cam + 0x3e + 4 * i)
                                                                                 for i in range(3)])
print('0x628bc:', rd16(0x628bc), [rds32(0x628be + 4 * i) for i in range(3)])
n = rds32(0x62924)
objs = rd32(0x62a54)
print('objects', n, 'array', hex(objs), '[0x30198]', hex(rd32(0x30198)), '[0x62a68]', rd16(0x62a68))
for i in range(n):
    o = rd32(objs + 4 * i)
    print('  obj %2d at %#x: verts %d faces %d  [+4] pos keys %d  [+6] rot keys %d  [+0x126] %d' % (
        i, o, rd16(o), rd16(o + 2), rd16(o + 4), rd16(o + 6), rd16(o + 0x126)))
for name, a in (('back [0x44e38]', 0x44e38), ('[0x628e4]', 0x628e4), ('[0x62a64]', 0x62a64), ('pal [0x4c7e8]', 0x4c7e8),
                ('fade [0x4c7b0]', 0x4c7b0), ('cpl [0x4c7f4]', 0x4c7f4), ('[0x628f0]', 0x628f0), ('[0x628ec]', 0x628ec),
                ('[0x628e8]', 0x628e8), ('[0x6290c]', 0x6290c)):
    print('%-16s %#x' % (name, rd32(a)))
