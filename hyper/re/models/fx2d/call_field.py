"""Calls metamap's field function 0x406ac0 in the emulator on a snapshot's memory (the beISO object exists from the
load routine 0x40659c on) and compares the balls, the rand() seed and the 17^3 field with metamap.py.

usage: python3 call_field.py SNAP [SEED] [CALLS]
The balls start as 0x406814 places them from SEED (rand() replayed by the model), then the function is called CALLS
times (one call per drawn frame in the demo).
"""
import pickle
import struct
import sys

import numpy as np
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP

import metamap
from fx2dlib import rep  # noqa: F401  (finds hyper/re)

RAM = 0x8000000
LFB, LFB_SIZE = 0xe0000000, 0x200000
STOP = 0x7f100                    # an unused address in low memory: the return address
FIELD = 0x406ac0
BALLS, SEED = 0x48078c, 0x4557f4


def main():
    snap = pickle.load(open(sys.argv[1], 'rb'))
    seed = int(sys.argv[2], 0) if len(sys.argv) > 2 else 12345
    calls = int(sys.argv[3]) if len(sys.argv) > 3 else 60
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0, RAM)
    mu.mem_map(LFB, LFB_SIZE)
    mu.mem_write(0, snap['mem'])
    mu.context_restore(snap['ctx'])
    mu.mem_write(STOP, b'\xf4')
    rd32 = lambda a: struct.unpack('<I', mu.mem_read(a, 4))[0]
    iso = rd32(0x4806d8)
    hdr = mu.mem_read(iso + 0x160, 0x80)
    step = struct.unpack_from('<f', hdr, 0x10)[0]
    N = struct.unpack_from('<i', hdr, 0x18)[0]
    h = struct.unpack_from('<f', hdr, 0x1c)[0]
    print(f'iso object {iso:#x}: step {step}, N {N}, h {h}')

    rnd = metamap.Rand(seed)
    balls = metamap.start_balls(rnd)
    mu.mem_write(BALLS, np.asarray(balls, '<f4').tobytes())
    mu.mem_write(SEED, struct.pack('<I', rnd.seed))
    esp = (mu.reg_read(UC_X86_REG_ESP) - 0x1000) & ~15
    bad = 0
    for k in range(calls):
        mu.mem_write(esp, struct.pack('<I', STOP))
        mu.reg_write(UC_X86_REG_ESP, esp)
        mu.reg_write(UC_X86_REG_EAX, iso)
        mu.emu_start(FIELD, STOP)
        metamap.move_balls(balls, rnd)
        bp = np.frombuffer(bytes(mu.mem_read(BALLS, 120)), '<f4').reshape(10, 3).astype(np.float64)
        sp = rd32(SEED)
        fp = np.frombuffer(bytes(mu.mem_read(rd32(iso + 0x180), (N + 1) ** 3 * 4)), '<f4').astype(np.float64)
        fm = metamap.field(balls, h, step, N).reshape(-1)
        d = np.abs(fm - fp)
        ok = np.array_equal(bp, balls) and sp == rnd.seed and d.max() == 0
        bad += not ok
        if not ok or k % 10 == 0:
            print(f'call {k}: balls {"equal" if np.array_equal(bp, balls) else "DIFFER"}, seed '
                  f'{"equal" if sp == rnd.seed else "DIFFER"}, field cells differing {int((d > 0).sum())} '
                  f'(max {d.max():.3g}), field max {fp.max():.3f}, cells >= 0.12: {int((fp >= 0.12).sum())}')
        balls = bp.copy()
        rnd.seed = sp
    print(f'{calls} calls, {bad} with differences')


if __name__ == '__main__':
    main()
