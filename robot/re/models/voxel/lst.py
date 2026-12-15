"""Linear disassembly of code32 ranges: python3 lst.py START END [START END ...] (hex code32 offsets)."""
import os, sys
import capstone
HERE = os.path.dirname(os.path.abspath(__file__))
img = open(os.path.join(HERE, '..', '..', 'unpacked', 'religion.bin'), 'rb').read()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
args = sys.argv[1:]
for i in range(0, len(args), 2):
    a, e = int(args[i], 16), int(args[i + 1], 16)
    while a < e:
        ins = next(md.disasm(img[0xec0 + a:0xec0 + a + 15], a), None)
        if ins is None:
            print('%05x: db %02x' % (a, img[0xec0 + a])); a += 1; continue
        print('%05x: %-24s %s %s' % (a, ins.bytes.hex(), ins.mnemonic, ins.op_str))
        a += ins.size
    print()
