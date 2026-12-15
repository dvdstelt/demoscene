"""Call HYPER.exe's own routines on a snapshot's memory with unicorn (no DOS, no interrupts): for checking the
models against the original code with inputs of our choice.

In Python:
  import emu; e = emu.Emu('snaps/f2236.snap')
  e.call(0x415128, eax=cam, edx=frame)        # Watcom register convention: eax, edx, ebx, ecx, then stack
  e.f(addr), e.d(addr), e.wf(addr, value), e.wd(addr, value), e.alloc(nbytes)
The FPU control word is main's (0x0c7f: 24-bit precision, chop); unicorn's x87 may not honour the precision bits.
"""
import pickle
import struct

import unicorn
from unicorn import x86_const as X

RET = 0x7fd00000          # return address: a page of its own, execution stops when it gets there
STACK = 0x7ff00000
SCRATCH = 0x7fe00000      # memory for allocations (alloc)


class Emu:
    def __init__(self, snap):
        s = pickle.load(open(snap, 'rb'))
        mem = s['mem']
        self.mu = mu = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
        size = (len(mem) + 0xfff) & ~0xfff
        mu.mem_map(0, size)
        mu.mem_write(0, bytes(mem))
        self.size = len(mem)
        mu.mem_map(STACK, 0x100000)
        mu.mem_map(RET, 0x1000)
        mu.mem_map(SCRATCH, 0x100000)
        self.free = SCRATCH

    def f(self, a): return struct.unpack('<f', self.mu.mem_read(a, 4))[0]
    def d(self, a): return struct.unpack('<I', self.mu.mem_read(a, 4))[0]
    def i(self, a): return struct.unpack('<i', self.mu.mem_read(a, 4))[0]
    def wf(self, a, v): self.mu.mem_write(a, struct.pack('<f', v))
    def wd(self, a, v): self.mu.mem_write(a, struct.pack('<I', v & 0xffffffff))

    def alloc(self, n):
        a = self.free
        self.free += (n + 15) & ~15
        self.mu.mem_write(a, bytes(n))
        return a

    def call(self, addr, eax=0, edx=0, ebx=0, ecx=0, stack=(), fpcw=0x0c7f):
        mu = self.mu
        sp = STACK + 0xff000
        for v in reversed(stack):
            sp -= 4
            mu.mem_write(sp, struct.pack('<I', v & 0xffffffff))
        sp -= 4
        mu.mem_write(sp, struct.pack('<I', RET))
        for r, v in ((X.UC_X86_REG_EAX, eax), (X.UC_X86_REG_EDX, edx), (X.UC_X86_REG_EBX, ebx),
                     (X.UC_X86_REG_ECX, ecx), (X.UC_X86_REG_ESP, sp), (X.UC_X86_REG_EBP, 0)):
            mu.reg_write(r, v & 0xffffffff)
        mu.reg_write(X.UC_X86_REG_FPCW, fpcw)
        mu.emu_start(addr, RET, count=50_000_000)
        return mu.reg_read(X.UC_X86_REG_EAX)

    def st0(self):
        """The x87 top of stack after a routine that returns a float (read through fstp to scratch memory)."""
        return self.mu.reg_read(X.UC_X86_REG_FP0)


def fbits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]
