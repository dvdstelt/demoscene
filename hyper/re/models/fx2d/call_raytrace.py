"""Calls holemap's raytrace 0x4032a4 in the emulator on a snapshot's memory, with the camera that holemap.py's
recurrence gives at refresh n (one frame per refresh), and compares the three grids with holemap.raytrace.
Used to check the late part of holemap (the camera near the axis), where no emulator dump was made.

usage: python3 call_raytrace.py SNAP N [N ...]
"""
import pickle
import struct
import sys

import numpy as np
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_FPCW

import holemap
from holemap import f32z

RAM = 0x8000000
LFB, LFB_SIZE = 0xe0000000, 0x200000
STOP = 0x7f100
CAM = 0x7f200                       # scratch camera object (only +8 .. +0x38 are read)
RAYTRACE = 0x4032a4


def main():
    snap = pickle.load(open(sys.argv[1], 'rb'))
    wanted = sorted(map(int, sys.argv[2:]))
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0, RAM)
    mu.mem_map(LFB, LFB_SIZE)
    mu.mem_write(0, snap['mem'])
    mu.context_restore(snap['ctx'])
    mu.mem_write(STOP, b'\xf4')
    esp = (mu.reg_read(UC_X86_REG_ESP) - 0x2000) & ~15
    cam = holemap.Camera()
    tex = lambda g: g >> 24
    for n in range(1, wanted[-1] + 1):
        pos, target, roll = cam.step(n, f32z(1 * 0.0142857143))
        if n not in wanted:
            continue
        m = holemap.lookat(pos, target, roll)
        obj = bytearray(0xc8)
        struct.pack_into('<9f', obj, 8, *m.reshape(-1))
        struct.pack_into('<3f', obj, 0x2c, *pos)
        mu.mem_write(CAM, bytes(obj))
        mu.mem_write(0x45db9c, struct.pack('<i', n))
        mu.mem_write(esp, struct.pack('<I', STOP))
        mu.reg_write(UC_X86_REG_ESP, esp)
        mu.reg_write(UC_X86_REG_EAX, CAM)
        mu.reg_write(UC_X86_REG_ESI, 0x471998)
        mu.reg_write(UC_X86_REG_FPCW, 0x1c7f | 0x300)
        mu.emu_start(RAYTRACE, STOP)
        shp = np.frombuffer(bytes(mu.mem_read(0x4708f0, 26 * 41 * 4)), '<u4').reshape(26, 41).astype(np.uint64)
        g0p = np.frombuffer(bytes(mu.mem_read(0x471998, 26 * 41 * 8)), '<u4').reshape(26, 41, 2).astype(np.uint64)
        g1p = np.frombuffer(bytes(mu.mem_read(0x473ae8, 26 * 41 * 8)), '<u4').reshape(26, 41, 2).astype(np.uint64)
        mf = np.array([struct.unpack('<9f', obj[8:0x2c])]).reshape(3, 3).astype(np.float64)
        g0, g1, sh, t = holemap.raytrace(mf, np.array(pos, np.float32).astype(np.float64), n)
        miss = t >= 1e10
        print(f'n {n}: Y {cam.Y:.2f} R {cam.R:.2f}: model misses {int(miss.sum())}; texels differing hole u '
              f'{int((tex(g0[..., 0]) != tex(g0p[..., 0])).sum())} v {int((tex(g0[..., 1]) != tex(g0p[..., 1])).sum())}'
              f' sky u {int((tex(g1[..., 0]) != tex(g1p[..., 0])).sum())} v {int((tex(g1[..., 1]) != tex(g1p[..., 1])).sum())}'
              f' levels {int(((sh >> 24) != (shp >> 24)).sum())}; program levels at the model misses: '
              f'{sorted(set((shp[miss] >> 24).tolist()))[:8]}')


if __name__ == '__main__':
    main()
