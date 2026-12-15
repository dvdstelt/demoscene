"""Hooks for the intro scope (parts 1 and 2), installed by run_contrast.py --intro DIR (the copy in this folder).

They write into DIR:
  init1.npz   part 1's buffers when its init is done (0x11ae5): the twirl table, the logo, its mask, the texture,
              the seven palettes and their seven 64-step fade tables
  init2.npz   part 2's buffers when its init is done (0x12c4e): the bump table, the luminance table, the light picture,
              bump2's pixels, the four names, cpalcred, the four palettes and the five fade tables
  state1.txt  one line per frame part 1 draws (at 0x11d95, before the draw): the refresh it is drawn in and the state
  state2.txt  the same for part 2 (at 0x12d55)
  back1.bin   the back buffer after each draw of part 1 (0x11ee5: twirl and logo done), 64,000 bytes per frame
  back2.bin   the same for part 2 (0x12e8c: bump and name done)
  sync.txt    every write to the play handle's +0x50 (the value 0x1de08 returns as info +0x14): refresh, EIP, value
"""
import os
import struct

import numpy as np
from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE


def install(mu, st, out):
    os.makedirs(out, exist_ok=True)
    f = {}

    def r32(a): return struct.unpack('<I', mu.mem_read(a, 4))[0]

    def s32(a): return struct.unpack('<i', mu.mem_read(a, 4))[0]

    def r16(a): return struct.unpack('<H', mu.mem_read(a, 2))[0]

    def buf(ptr, n): return np.frombuffer(bytes(mu.mem_read(r32(ptr), n)), np.uint8)

    def opened(name, mode='w'):
        if name not in f:
            f[name] = open(os.path.join(out, name), mode)
        return f[name]

    def init1(mu, addr, size, _):
        d = {'table': buf(0x4c7a0, 0x20000), 'logo': buf(0x4c7a4, 0x6b80), 'mask': buf(0x4c788, 0x6b80),
             'tex': buf(0x4c794, 0x10000), 'frame': st['frame']}
        for n, p in (('textdeb', 0x4c7e8), ('textdeb2', 0x4c7c4), ('textdeb3', 0x4c7c8), ('textdeb4', 0x4c7bc),
                     ('textdeb5', 0x4c7c0), ('textdeb6', 0x4c7b4), ('textdeb7', 0x4c7b8)):
            d['pal_' + n] = buf(p, 0x300)
        for n, p in (('textdeb', 0x4c7b0), ('textdeb2', 0x4c7d4), ('textdeb3', 0x4c7d0), ('textdeb4', 0x4c7dc),
                     ('textdeb5', 0x4c7d8), ('textdeb6', 0x4c7e4), ('textdeb7', 0x4c7e0)):
            d['fade_' + n] = buf(p, 0xc000)
        np.savez(os.path.join(out, 'init1.npz'), **d)
        print('intro: part 1 init done at frame %d' % st['frame'], flush=True)

    def info():
        p = r32(0x44e3c)
        return (s32(p), s32(p + 8), s32(p + 0x14)) if p else (-1, -1, -1)

    def state1(mu, addr, size, _):
        o, r, sy = info()
        opened('state1.txt').write('%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n' % (
            st['frame'], r32(0x44e2c), s32(0x44e20), r16(0x30098), s32(0x4c784), r16(0x30094), r16(0x30096),
            s32(0x4c780), s32(0x4c7a8), r16(0x4c7ec), s32(0x4c798), s32(0x4c79c), o, r, sy))

    def back1(mu, addr, size, _):
        opened('back1.bin', 'wb').write(bytes(mu.mem_read(r32(0x44e38), 64000)))

    def init2(mu, addr, size, _):
        d = {'bumptab': buf(0x4c82c, 0x20000), 'lum': buf(0x4c858, 0x400), 'light': buf(0x4c820, 0x10000),
             'bump': buf(0x4c794, 0x10000), 'cpal': buf(0x4c7f4, 0x4000), 'frame': st['frame']}
        for n, p in (('oxbab', 0x4c830), ('spiral', 0x4c828), ('mon', 0x4c81c), ('clawz', 0x4c804)):
            d['name_' + n] = buf(p, 0x1400)
        for n, p in (('bump2', 0x4c7e8), ('bump3', 0x4c7c4), ('bump4', 0x4c7c8), ('bump5', 0x4c7bc)):
            d['pal_' + n] = buf(p, 0x300)
        for n, p in (('in', 0x4c808), ('2to3', 0x4c7d4), ('3to4', 0x4c7d0), ('4to5', 0x4c7dc), ('out', 0x4c7d8)):
            d['fade_' + n] = buf(p, 0xc000)
        np.savez(os.path.join(out, 'init2.npz'), **d)
        print('intro: part 2 init done at frame %d' % st['frame'], flush=True)

    def state2(mu, addr, size, _):
        o, r, sy = info()
        opened('state2.txt').write('%d %d %d %d %d %d %d %d %d %d %d %d %d\n' % (
            st['frame'], r32(0x44e2c), s32(0x44e20), s32(0x30120), s32(0x3011c), s32(0x4c784), s32(0x3008c),
            s32(0x30090), s32(0x30130), s32(0x30134), o, r, sy))

    def back2(mu, addr, size, _):
        opened('back2.bin', 'wb').write(bytes(mu.mem_read(r32(0x44e38), 64000)))

    h = r32(0x698dc)

    def sync(mu, access, addr, size, value, _):
        if addr == h + 0x50:
            from unicorn.x86_const import UC_X86_REG_EIP
            opened('sync.txt').write('%d %x %d\n' % (st['frame'], mu.reg_read(UC_X86_REG_EIP), value))

    for a, fn in ((0x11ae5, init1), (0x11d95, state1), (0x11ee5, back1),
                  (0x12c4e, init2), (0x12d55, state2), (0x12e8c, back2)):
        mu.hook_add(UC_HOOK_CODE, fn, None, a, a)
    if h:
        mu.hook_add(UC_HOOK_MEM_WRITE, sync, None, h + 0x50, h + 0x53)

    def close():
        for x in f.values():
            x.close()
    return close
