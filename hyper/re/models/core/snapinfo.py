"""Read registers and variables from a run_hyper.py snapshot.

usage: python3 snapinfo.py snaps/f432.snap
Prints the FPU control word (precision and rounding), the engine object, the projection globals and the counters.
"""
import os
import pickle
import struct
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_FPCW, UC_X86_REG_EIP, UC_X86_REG_ESP

snap = pickle.load(open(sys.argv[1], 'rb'))
mem = snap['mem']


def rd32(a):
    return struct.unpack_from('<I', mem, a)[0]


def rdf(a):
    return struct.unpack_from('<f', mem, a)[0]


mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.context_restore(snap['ctx'])
cw = mu.reg_read(UC_X86_REG_FPCW)
print('FPU control word %#06x: precision %s, rounding %s' % (
    cw, {0: '24 bits', 2: '53 bits', 3: '64 bits', 1: '?'}[(cw >> 8) & 3],
    ('nearest', 'down', 'up', 'toward zero')[(cw >> 10) & 3]))
print('eip %#x esp %#x frame %d' % (snap['eip'], mu.reg_read(UC_X86_REG_ESP), snap['st']['frame']))
eng = rd32(0x45db60)
print('engine object %#x vtable %#x' % (eng, rd32(eng + 0x64)))
for off in range(0, 0x68, 4):
    print('  +%#04x %#010x %g' % (off, rd32(eng + off), rdf(eng + off)))
for a, n in ((0x498978, 'clip x0'), (0x49897c, 'clip y0'), (0x498980, 'clip x1'), (0x498984, 'clip y1'),
             (0x498988, 'w'), (0x49898c, 'h'), (0x498990, 'w/2'), (0x498994, 'w/h'), (0x498998, 'h/w'),
             (0x49899c, 'cx'), (0x4989a0, 'cy'), (0x4989a4, '?'), (0x455a88, 'zoom'), (0x455a8c, 'aspect')):
    print('%#x %-8s %g' % (a, n, rdf(a)))
for a, n in ((0x4989a8, 'w int'), (0x4989ac, 'h int'), (0x4982f0, 'page0'), (0x4982f4, 'page1'),
             (0x4982f8, 'page2'), (0x4558e8, 'draw page'), (0x498300, 'shown page'), (0x498304, 'pending'),
             (0x498308, 'start line offset'), (0x4982fc, 'immVR mode (byte)'), (0x4988e8, 'zbuf?'),
             (0x45db9c, 'refresh part'), (0x45dba0, 'refresh all'), (0x45dba4, 'refresh 3'), (0x45dbcc, 'rate mHz'),
             (0x45db88, 'immVR cb'), (0x4988e4, 'frames ended'), (0x4557f4, 'rand seed'), (0x45db74, 'zoom flag'),
             (0x56ae00, 'raster cur'), (0x56adfc, 'raster other')):
    print('%#x %-18s %#x (%d)' % (a, n, rd32(a), rd32(a)))
