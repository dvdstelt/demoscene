"""Plugin for run_raster.py: count calls of the raster routines per frame routine (part), and the rasterizer modes.

--parg 'out.txt' writes the summary there (default: stdout); --parg 'out.txt,blocks' also counts every basic block
executed in the raster code (0x425000..0x427100, 0x436410..0x437400, 0x43d0f8..0x444e00) per frame routine."""
import struct
from collections import Counter, defaultdict
from unicorn import UC_HOOK_CODE, UC_HOOK_BLOCK
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX

NAMES = {
    0x425d48: 'poly_draw (vt+0x60)', 0x42618c: 'fill0 flat', 0x4261a4: 'fill1 tex', 0x426380: 'fill2 tex+tex2',
    0x42658c: 'fill4 env', 0x426710: 'fill5 tex2+env', 0x426910: 'fill7 3tex', 0x426b34: 'fill? 426b34',
    0x4260b8: 'feedback 4260b8', 0x437124: 'asm flat z', 0x443e00: 'asm 443e00 (feedback)',
    0x44177c: 'asm 44177c', 0x44224c: 'asm 44224c', 0x441ce4: 'asm 441ce4', 0x4427ca: 'asm 4427ca',
    0x442d9f: 'asm 442d9f', 0x44333c: 'asm 44333c', 0x4438bb: 'asm 4438bb',
    0x425560: 'sprite poly setup 425560', 0x425738: 'blit 425738', 0x40cb68: 'vt+0x64 40cb68',
    0x414180: 'flares 414180', 0x40cb24: 'clear vt+0x30', 0x40cb44: 'zclear vt+0x34', 0x40c6fc: 'endframe vt+0x2c',
    0x40de88: 'queue flush', 0x40e6a8: 'ztest vt+0x68', 0x426d00: '426d00', 0x426ef2: '426ef2',
    0x426efe: '426efe', 0x426fa2: '426fa2', 0x426fd2: '426fd2', 0x427004: '427004',
}
for a in (0x43d0f8, 0x43d73f, 0x43dc8e, 0x43e315, 0x43e89c, 0x43edf7, 0x43f24f, 0x43f75b, 0x43fb5c, 0x4402ba,
          0x44091a, 0x4410c6):
    NAMES[a] = 'asm %x' % a
for a in (0x436410, 0x436563, 0x4366a0, 0x4367aa, 0x4367ee, 0x436865, 0x436945, 0x436a39, 0x436b1d, 0x436c15,
          0x436d6c, 0x436ecc, 0x436ff8):
    NAMES[a] = 'sprite %x' % a
VT = 0x4531f4
for i in range(37):
    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    import rep
    t = rep.rd32(VT + 4 * i)
    NAMES.setdefault(t, 'vt+0x%x %x' % (4 * i, t))


def install(mu, st, a):
    cnt = defaultdict(Counter)
    modes = defaultdict(Counter)
    frames = Counter()

    def rd32(x): return struct.unpack('<I', mu.mem_read(x, 4))[0]

    def part():
        return rd32(0x45dbb8)

    def hit(mu_, addr, size, _):
        cnt[part()][addr] += 1
        if addr in (0x4363df, 0x4363ef, 0x4363ff, 0x436404, 0x436409):
            modes[part()][(addr, rd32(0x56aba4), rd32(0x56aba8))] += 1
        if addr == 0x425d48:
            p = mu.reg_read(UC_X86_REG_EAX)
            b = bytes(mu.mem_read(p, 4))
            mat = rd32(p + 0x30)
            mf = rd32(mat + 0x1c) if mat else -1
            modes[part()][('poly', b[0] & 1, b[1], b[3], hex(mf))] += 1
        if addr == 0x4005b1:
            frames[part()] += 1

    blocks = defaultdict(Counter)
    parts = a.parg.split(',')
    a.parg = parts[0]

    def blk(mu_, addr, size, _):
        blocks[part()][addr] += 1

    if 'blocks' in parts:
        for lo, hi in ((0x425000, 0x427100), (0x436410, 0x437400), (0x43d0f8, 0x444e00)):
            mu.hook_add(UC_HOOK_BLOCK, blk, None, lo, hi)
    for x in list(NAMES) + [0x4363df, 0x4363ef, 0x4363ff, 0x436404, 0x436409, 0x4005b1]:
        mu.hook_add(UC_HOOK_CODE, hit, None, x, x)

    def finish():
        out = []
        for p in sorted(cnt):
            out.append('frame routine %x: %d frames' % (p, frames[p]))
            for addr, n in sorted(cnt[p].items()):
                out.append('   %06x %-28s %9d  %.1f/frame' % (addr, NAMES.get(addr, ''), n, n / max(1, frames[p])))
            for k, n in sorted(modes[p].items(), key=lambda kv: -kv[1]):
                out.append('   mode %s: %d' % (k, n))
            if blocks[p]:
                out.append('   blocks:')
                for addr, n in sorted(blocks[p].items()):
                    out.append('      %06x %9d' % (addr, n))
        txt = '\n'.join(out)
        if a.parg:
            open(a.parg, 'w').write(txt + '\n')
        print(txt)
    return finish
