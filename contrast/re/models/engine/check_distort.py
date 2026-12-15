"""Check engine3d.distort (0x100b5) against the original code run in unicorn, for random sources and parameters.

usage: python3 check_distort.py <snapshot inside part 3 or 5 (the tables are built)>
"""
import os
import random
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import engine3d as E
import oracle as O
from unicorn.x86_const import UC_X86_REG_ESP

SRC, DST, RET = 0x7c0000, 0x7d0000, 0x7e0f00


def main():
    orc = O.Oracle(sys.argv[1], 3)
    mu = orc.mu
    mu.mem_write(RET, b'\xf4')
    A = orc.mem(orc.rd32(0x62a5c), 200)
    B = orc.mem(orc.rd32(0x62908), 320)
    S = struct.unpack('<1024h', orc.mem(orc.rd32(0x6291c), 2048))
    print('A[0..4]', list(A[:4]), 'A[100]', A[100], 'B[160]', B[160], 'S[0..4]', S[:4], 'S[64]', S[64])
    rnd = random.Random(1)
    tot = 0
    for trial in range(12):
        src = bytes(rnd.randrange(256) for _ in range(64000))
        p0, p1, amp = rnd.randrange(256), rnd.randrange(256), rnd.randrange(64)
        if trial == 0:
            amp = 63
        mu.mem_write(SRC, src)
        mu.mem_write(DST, bytes(64000))
        orc.wr32(0x62a64, SRC)
        orc.wr32(0x44e38, DST)
        orc.wr32(0x62900, p0)
        orc.wr32(0x62904, p1)
        orc.wr32(0x628f4, amp)
        esp = orc.esp
        mu.mem_write(esp - 4, struct.pack('<I', RET))
        mu.reg_write(UC_X86_REG_ESP, esp - 4)
        mu.emu_start(0x100b5, RET)
        ref = orc.mem(DST, 64000)
        out = bytearray(64000)
        E.distort(src, out, p0, p1, amp, A, B, S)
        bad = sum(1 for i in range(64000) if out[i] != ref[i])
        tot += bad
        print('p0 %3d p1 %3d amp %2d: %d pixels differ' % (p0, p1, amp, bad))
    print('total', tot)


if __name__ == '__main__':
    main()
