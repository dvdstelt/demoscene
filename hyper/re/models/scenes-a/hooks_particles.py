"""Hooks for run_hyper.py --hooks: dump the particle systems of hallu (emitter 0x4018e8, updater 0x401c24) and
piikit2 (emitter 0x402544, updater 0x402858) before each emission and after each update, plus the camera frame.
Output: <out>.particles.pkl, a list of records."""
import pickle, struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP

EMIT = (0x4018e8, 0x402544)
UPD_RET = (0x401ca2, 0x401de9, 0x4028d6, 0x402a1d)   # the two exits of each updater (xor al, al)
CAM = 0x415128


def install(mu, st, args):
    out = args.out
    recs = []

    def rd(a, n): return bytes(mu.mem_read(a, n))
    def r32(a): return struct.unpack('<I', rd(a, 4))[0]

    def plist(ps):
        out, p = [], r32(ps + 0x98)
        while p and len(out) < 2000:
            out.append((p, rd(p, 0x44)))
            p = r32(p)
        return out

    def state(kind, ps):
        recs.append(dict(kind=kind, frame=st['frame'], ps=ps, seed=r32(0x4557f4), dt=r32(0x498948),
                         dtf=rd(0x498944, 4), t=r32(0x45db9c), ps_raw=rd(ps, 0x110), parts=plist(ps),
                         glob=rd(0x4988f4, 0x1c), init=(rd(0x45dbd0, 0x14), rd(0x45dc1c, 0x14))))

    def on_emit(mu, addr, size, _):
        state('emit', mu.reg_read(UC_X86_REG_EAX))

    def on_upd(mu, addr, size, _):
        # ebx holds the system in both updaters
        from unicorn.x86_const import UC_X86_REG_EBX
        state('upd', mu.reg_read(UC_X86_REG_EBX))

    def on_cam(mu, addr, size, _):
        recs.append(dict(kind='cam', frame=st['frame'], cam=mu.reg_read(UC_X86_REG_EAX),
                         arg=mu.reg_read(UC_X86_REG_EDX), t=r32(0x45db9c), t2=r32(0x45dba0), dt=r32(0x498948)))

    for a in EMIT:
        mu.hook_add(1 << 2, on_emit, None, a, a)     # UC_HOOK_CODE
    for a in UPD_RET:
        mu.hook_add(1 << 2, on_upd, None, a, a)
    mu.hook_add(1 << 2, on_cam, None, CAM, CAM)

    import atexit
    atexit.register(lambda: pickle.dump(recs, open(out + '.particles.pkl', 'wb')))
