"""Plugin for run_raster.py: capture the K-th call of a routine (counting from the resumed snapshot).

--parg 'OUT,ADDR,K' writes
  OUT.mem    memory from linear 0 to the heap's end at the routine's entry
  OUT.regs   eax ebx ecx edx esi edi ebp esp at the entry, as hex
  OUT.after  the 320x200x4 frame buffer at [0x56ab9c] when the routine returns
and stops the run."""
import struct
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI,
                               UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)


def install(mu, st, a):
    out, addr, k = a.parg.split(',')
    addr, k = int(addr, 16), int(k)
    state = {'n': 0, 'ret': None, 'esp': None}

    def rd32(x): return struct.unpack('<I', mu.mem_read(x, 4))[0]

    def entry(mu_, ad, size, _):
        state['n'] += 1
        if state['n'] != k:
            return
        open(out + '.mem', 'wb').write(bytes(mu.mem_read(0, st['heap'])))
        regs = [mu.reg_read(r) for r in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                                          UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)]
        open(out + '.regs', 'w').write(' '.join('%x' % r for r in regs) + ' frame %d\n' % st['frame'])
        state['esp'] = regs[7]
        state['ret'] = rd32(regs[7])
        mu.hook_add(UC_HOOK_CODE, leave, None, state['ret'], state['ret'])

    def leave(mu_, ad, size, _):
        if state['ret'] is None or mu.reg_read(UC_X86_REG_ESP) <= state['esp']:
            return
        fb = rd32(0x56ab9c)
        open(out + '.after', 'wb').write(bytes(mu.mem_read(fb, 0x3e800)))
        state['ret'] = None
        st['stop'] = True
        mu.emu_stop()

    mu.hook_add(UC_HOOK_CODE, entry, None, addr, addr)
    return lambda: None
