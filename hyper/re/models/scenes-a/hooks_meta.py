"""Hooks for run_hyper.py --hooks: meta1's metaballs. At the field callback 0x407698 dump the ball angles and dt;
at the end of the polygoniser (0x41a7e2) dump the iso object, its field and the generated vertices and faces.
Also log the frame routine's music position and the frame it passes on. Output <out>.meta.pkl"""
import pickle, struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX


def install(mu, st, args):
    out = args.out
    recs = []

    def rd(a, n): return bytes(mu.mem_read(a, n))
    def r32(a): return struct.unpack('<I', rd(a, 4))[0]

    def on_field(mu, addr, size, _):
        recs.append(dict(kind='field_in', frame=st['frame'], dt=r32(0x498948), angles=rd(0x48092c, 0x78),
                         t=r32(0x45db9c), pos=(r32(0x45db78), r32(0x45db80))))

    def on_poly_end(mu, addr, size, _):
        iso = mu.reg_read(UC_X86_REG_ECX)
        raw = rd(iso, 0x1d8)
        mesh = struct.unpack_from('<I', raw, 0x164)[0]
        nv, nf = struct.unpack_from('<II', raw, 0x1c8)
        field = rd(struct.unpack_from('<I', raw, 0x180)[0], 17 ** 3 * 4)
        mraw = rd(mesh, 0x18)
        varr, farr = struct.unpack_from('<II', mraw, 0xc)
        recs.append(dict(kind='poly', frame=st['frame'], iso=iso, raw=raw, field=field, balls=rd(0x4808a0, 0x104),
                         verts=rd(varr, nv * 76), faces=rd(farr, nf * 0x38), varr=varr, mraw=mraw))

    def on_track(mu, addr, size, _):
        recs.append(dict(kind='track', frame=st['frame'], arg=mu.reg_read(UC_X86_REG_EDX), t=r32(0x45db9c),
                         pos=(r32(0x45db78), r32(0x45db80))))

    mu.hook_add(1 << 2, on_field, None, 0x407698, 0x407698)
    mu.hook_add(1 << 2, on_poly_end, None, 0x41a7e2, 0x41a7e2)
    mu.hook_add(1 << 2, on_track, None, 0x4075f7, 0x4075f7)
    import atexit
    atexit.register(lambda: pickle.dump(recs, open(out + '.meta.pkl', 'wb')))
