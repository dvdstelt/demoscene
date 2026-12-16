"""Hooks for run_hyper.py --hooks: at the camera update 0x415128 log the camera's fields before and after
(position +0x2c, FOV values +0xbc .. +0xc4, near/far) to <out>.camera.txt."""
import struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP


def install(mu, st, args):
    out = args.out
    f = open(out + '.camera.txt', 'w')
    pend = {}
    hooked = set()

    def fl(a, n): return struct.unpack('<%df' % n, bytes(mu.mem_read(a, 4 * n)))

    def show(tag, cam, arg):
        f.write('%d %s cam=%#x arg=%s pos=%s c4=%s bc=%s c0=%s fovmul=%s\n' % (
            st['frame'], tag, cam, arg, ['%.2f' % v for v in fl(cam + 0x2c, 3)], '%.4f' % fl(cam + 0xc4, 1)[0],
            '%.4f' % fl(cam + 0xbc, 1)[0], '%.4f' % fl(cam + 0xc0, 1)[0], '%.4f' % fl(0x455a88, 1)[0]))

    def on_entry(mu, addr, size, _):
        cam = mu.reg_read(UC_X86_REG_EAX)
        esp = mu.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', bytes(mu.mem_read(esp, 4)))[0]
        show('in ', cam, mu.reg_read(UC_X86_REG_EDX))
        pend[ret] = cam
        if ret not in hooked:                       # one hook per return address
            hooked.add(ret)
            mu.hook_add(1 << 2, on_ret, ret, ret, ret)

    def on_ret(mu, addr, size, ret):
        if ret in pend:
            show('out', pend.pop(ret), '')
            f.flush()

    mu.hook_add(1 << 2, on_entry, None, 0x415128, 0x415128)
