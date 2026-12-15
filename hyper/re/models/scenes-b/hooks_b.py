# Extra hooks for run_hyper.py (--hooks models/scenes-b/hooks_b.py): record what the scenes-b
# parts compute per frame into <out>.hk.pkl (a list of dicts), for field.py / check_*.py to compare with.
import pickle
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_FPCW, UC_X86_REG_EAX


def install(mu, st, a):
    recs = []
    every = 1

    def rd(addr, n):
        return bytes(mu.mem_read(addr, n))

    def rd32(addr):
        return struct.unpack('<I', rd(addr, 4))[0]

    def backbuf():
        eng = rd32(0x45db60)
        return rd32(eng + rd32(eng + 0x50) * 4 + 0x3c)

    def base(kind, **kw):
        r = dict(kind=kind, frame=st['frame'], t=rd32(0x45db9c), t2=rd32(0x45dba0), dt=rd32(0x498948),
                 draws=st['draws'], fpcw=mu.reg_read(UC_X86_REG_FPCW), seed=rd32(0x4557f4))
        r.update(kw)
        recs.append(r)

    def hook(addr, fn):
        mu.hook_add(UC_HOOK_CODE, lambda mu_, ad, sz, _: fn(), None, addr, addr)

    # fil: after the grid (0x40822c returned), after the shade pass, before the end of the frame
    hook(0x4084a8, lambda: base('fil_t'))
    hook(0x4084b2, lambda: base('fil_grid', poles=rd(0x45560c, 0x38), uv=rd(0x481a7c, 41 * 26 * 8),
                                w=rd(0x4809d4, 41 * 26 * 4)))
    hook(0x4084e8, lambda: base('fil_field', buf=rd(backbuf(), 320 * 200 * 4)))
    hook(0x40852d, lambda: base('fil_end', buf=rd(backbuf(), 320 * 200 * 4)))
    # blob
    hook(0x408ac8, lambda: base('blob_t'))
    hook(0x408ad2, lambda: base('blob_grid', poles=rd(0x455644, 0x70), uv=rd(0x484c84, 41 * 26 * 8),
                                w=rd(0x483bdc, 41 * 26 * 4)))
    hook(0x408b08, lambda: base('blob_field', buf=rd(backbuf(), 320 * 200 * 4)))
    hook(0x408b4d, lambda: base('blob_end', buf=rd(backbuf(), 320 * 200 * 4)))
    # ball2: the 3DS frame it shows
    hook(0x407f3d, lambda: base('ball2', anim=mu.reg_read(UC_X86_REG_EBX), pos=rd32(0x4809c4),
                                order=rd32(0x45db78), row=rd32(0x45db80)))
    hook(0x407fb1, lambda: base('ball2_end', buf=rd(backbuf(), 320 * 200 * 4)))
    # tvfin
    hook(0x4045c1, lambda: base('tvfin', anim=mu.reg_read(UC_X86_REG_ECX)))
    hook(0x40461e, lambda: base('tvfin_end', buf=rd(backbuf(), 320 * 200 * 4),
                                zbuf=rd(rd32(0x4988e8), 320 * 200 * 2)))
    # tvfin's emitter: entry and the particle system's count
    def emit():
        ps = rd32(0x475cf0)
        parts = []                       # the particles after the previous frame's step: (address, 0x44 bytes)
        p = rd32(ps + 0x98)
        while p and len(parts) < 4000:
            parts.append((p, rd(p, 0x44)))
            p = rd32(p)
        base('tv_emit', count=rd32(ps + 0x9c), maxc=rd32(ps + 0xa0), pspos=rd(ps + 0x2c, 12),
             cam=rd(rd32(0x475cec) + 8, 0x30), fdt=rd(0x498944, 4), parts=parts,
             phys=rd(0x4988f4, 0x1c))
    hook(0x404670, emit)

    def save():
        with open(a.out + '.hk.pkl', 'wb') as f:
            pickle.dump(recs, f)

    import atexit
    atexit.register(save)
