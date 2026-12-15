"""Print the FPU control word saved in a snapshot (and in the main loop)."""
import pickle, sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_FPCW, UC_X86_REG_EIP
s = pickle.load(open(sys.argv[1], 'rb'))
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.context_restore(s['ctx'])
print('FPCW %#x  eip %#x' % (mu.reg_read(UC_X86_REG_FPCW), mu.reg_read(UC_X86_REG_EIP)))
