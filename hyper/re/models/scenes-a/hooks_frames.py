"""Hooks for run_hyper.py --hooks: at each scenes-a frame routine's entry log the counters, the music position and
the FPU control word; at the camera update log its frame argument. Output <out>.frames.txt"""
import struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_FPCW

ROUTINES = {0x403f68: 'space2', 0x402040: 'room3', 0x407bac: 'dmoykk2', 0x4017d8: 'hallu', 0x40245c: 'piikit2',
            0x407578: 'meta1'}


def install(mu, st, args):
    out = args.out
    f = open(out + '.frames.txt', 'w')

    def r32(a): return struct.unpack('<I', bytes(mu.mem_read(a, 4)))[0]

    def on_routine(mu, addr, size, name):
        f.write('%d %s t=%d t2=%d dt=%d pos=%d:%d fpcw=%#x\n' % (st['frame'], name, r32(0x45db9c), r32(0x45dba0),
                r32(0x498948), r32(0x45db78), r32(0x45db80), mu.reg_read(UC_X86_REG_FPCW)))

    def on_cam(mu, addr, size, _):
        f.write('%d cam %#x arg=%d t=%d\n' % (st['frame'], mu.reg_read(UC_X86_REG_EAX), mu.reg_read(UC_X86_REG_EDX),
                r32(0x45db9c)))
        f.flush()

    for a, n in ROUTINES.items():
        mu.hook_add(1 << 2, on_routine, n, a, a)
    mu.hook_add(1 << 2, on_cam, None, 0x415128, 0x415128)
