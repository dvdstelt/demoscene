"""linear capstone listing of code32: lin.py START END (hex code32 offsets)"""
import os, sys
import capstone
HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
img = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
a, b = (int(x, 16) for x in sys.argv[1:3])
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
off = a
while off < b:
    ins = next(md.disasm(img[0xec0 + off:0xec0 + off + 15], off), None)
    if ins is None:
        print('%05x: db %02x' % (off, img[0xec0 + off])); off += 1; continue
    print('%05x: %-24s %s %s' % (ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))
    off += ins.size
