"""Hooks for run_hyper.py --hooks: piikit2's feedback blit. Just before engine->vtable[+0x64](&B) (0x4024e1) dump the
back buffer and the source bitmap (the previous frame), just after it (0x4024e4) the back buffer again.
Output <out>.feedback.pkl; feedback.py checks the blend."""
import pickle, struct


def install(mu, st, args):
    out = args.out
    recs = []
    cur = {}

    def r32(a): return struct.unpack('<I', bytes(mu.mem_read(a, 4)))[0]

    def back():
        v = r32(0x45db60)
        return r32(v + 0x3c + 4 * r32(v + 0x50))

    def on_before(mu, addr, size, _):
        bmp = r32(0x45dc40)
        cur.update(frame=st['frame'], before=bytes(mu.mem_read(back(), 320 * 200 * 4)),
                   src=bytes(mu.mem_read(r32(bmp + 0x14), 320 * 200 * 4)), B=bytes(mu.mem_read(0x45dc40, 0x48)))

    def on_after(mu, addr, size, _):
        if cur:
            cur['after'] = bytes(mu.mem_read(back(), 320 * 200 * 4))
            recs.append(dict(cur))
            cur.clear()

    mu.hook_add(1 << 2, on_before, None, 0x4024e1, 0x4024e1)
    mu.hook_add(1 << 2, on_after, None, 0x4024e4, 0x4024e4)
    import atexit
    atexit.register(lambda: pickle.dump(recs, open(out + '.feedback.pkl', 'wb')))
