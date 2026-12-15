"""The two program images side by side: CONTRAST.EXE's (contrast/re/unpacked/contrast_img.bin, from 0x10000) and
VIVID.EXE's (vividexp/re/unpacked/vivid_img.bin, from 0x400000, read-only from the main checkout), with a normalised
disassembly for comparing a MIDAS routine of one with the same routine of the other.

In Python: img.C / img.V (Image), Image.rd/rd16/rd32, Image.func(a) -> {address: capstone insn}, norm(image, insns).
"""
import os
import re
import struct

import capstone

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))                     # contrast/re
VIVID_RE = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(RE))), 'demoscene', 'vividexp', 're')

md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


class Image:
    def __init__(self, path, base, code_end, data, data_end):
        self.b = open(path, 'rb').read()
        self.base, self.code_end, self.data, self.data_end = base, code_end, data, data_end

    def rd(self, a, n):
        o = a - self.base
        if 0 <= o and o + n <= len(self.b):
            return self.b[o:o + n]
        return bytes(self.b[o:len(self.b)] if 0 <= o < len(self.b) else b'') + bytes(n)

    def rd8(self, a): return self.rd(a, 1)[0]
    def rd16(self, a): return struct.unpack('<H', self.rd(a, 2))[0]
    def rd32(self, a): return struct.unpack('<I', self.rd(a, 4))[0]
    def s32(self, a): return struct.unpack('<i', self.rd(a, 4))[0]

    def func(self, start, follow_calls=False):
        """Recursive descent from start: follows jumps, stops at ret / jmp; returns {address: insn}."""
        seen, todo, out = set(), [start], {}
        while todo:
            a = todo.pop()
            while a not in seen and self.base <= a < self.code_end:
                seen.add(a)
                ins = next(md.disasm(self.rd(a, 15), a), None)
                if ins is None:
                    break
                out[a] = ins
                m = ins.mnemonic
                if m.startswith('j') or m.startswith('loop'):
                    try:
                        todo.append(int(ins.op_str, 16))
                    except ValueError:
                        pass
                    if m == 'jmp':
                        break
                if m in ('ret', 'retf', 'iretd', 'iret'):
                    break
                a += ins.size
        return out

    def linear(self, start, end):
        return list(md.disasm(self.rd(start, end - start), start))


C = Image(os.path.join(RE, 'unpacked', 'contrast_img.bin'), 0x10000, 0x2d2e9, 0x30000, 0x6aac0)
V = Image(os.path.join(VIVID_RE, 'unpacked', 'vivid_img.bin'), 0x400000, 0x42b2a8, 0x820000, 0x847fc0)


def norm(image, insns, start):
    """Instruction texts with addresses replaced: code inside the routine by its offset (L+x), other code by 'CODE',
    data by 'DATA'. Returns (texts, list of (kind, value) per instruction)."""
    out, refs = [], []
    for ins in insns:
        t = ins.mnemonic + ' ' + ins.op_str
        r = []

        def sub(m):
            v = int(m.group(0), 16)
            if image.base <= v < image.code_end:
                r.append(('code', v))
                return 'CODE'
            if image.data <= v < image.data_end:
                r.append(('data', v))
                return 'DATA'
            return m.group(0)
        t = re.sub(r'0x[0-9a-f]+', sub, t)
        out.append(t)
        refs.append(r)
    return out, refs
