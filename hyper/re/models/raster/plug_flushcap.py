"""Plugin for run_raster.py: capture one polygon-queue flush (0x40de88) for the rasterizer model.

--parg 'OUT,K' : at the K-th call of the queue flush (counting from the resumed snapshot, K >= 1) write
  OUT.mem    memory from linear 0 to the heap's end at the flush entry (raw bytes)
  OUT.regs   the flush's EAX (queue object) and the engine globals as text
  OUT.after  the back buffer (0x3e800 bytes: 320 x 200 x 4) and the z-buffer (0x1f400 bytes) after the flush
and stop the run."""
import struct
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX


def install(mu, st, a):
    out, k = a.parg.split(',')
    k = int(k)
    state = {'n': 0, 'armed': False}

    def rd32(x): return struct.unpack('<I', mu.mem_read(x, 4))[0]

    def entry(mu_, addr, size, _):
        state['n'] += 1
        if state['n'] != k:
            return
        open(out + '.mem', 'wb').write(bytes(mu.mem_read(0, st['heap'])))
        eng = rd32(0x4988b8)
        open(out + '.regs', 'w').write('eax %x engine %x frame %d\n' % (mu.reg_read(UC_X86_REG_EAX), eng,
                                                                        st['frame']))
        state['armed'] = True

    def leave(mu_, addr, size, _):
        if not state['armed']:
            return
        eng = rd32(0x4988b8)
        cur = rd32(eng + 0x50)
        back = rd32(eng + 0x3c + 4 * cur)
        zb = rd32(0x4988e8)
        open(out + '.after', 'wb').write(bytes(mu.mem_read(back, 0x3e800)) + bytes(mu.mem_read(zb, 0x1f400)))
        state['armed'] = False
        st['stop'] = True
        mu.emu_stop()

    mu.hook_add(UC_HOOK_CODE, entry, None, 0x40de88, 0x40de88)
    mu.hook_add(UC_HOOK_CODE, leave, None, 0x40def9, 0x40def9)
    return lambda: None
