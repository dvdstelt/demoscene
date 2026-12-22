"""Disassembly helper for the unpacked FASHION.EXE (Tran's PMODE; unpacked/fashion_img.bin from unpack.py).

Addresses are near pointers of the 32-bit program (code32 offsets), which are also offsets in the image file. In the
headless run (run_fashion.py) code32's base is 0x10000, so the linear address is the near pointer + 0x10000.

usage (inside the toolbox, capstone needed):
  python3 rep.py func 0x1049        recursive-descent listing of one function (follows jumps, stops at ret)
  python3 rep.py dis 0x1049 60      linear listing
  python3 rep.py calls 0x1049       call sites of a function
  python3 rep.py xref 0x45ee        places that contain this 32-bit value
  python3 rep.py funcs              all call targets with caller counts
  python3 rep.py ints | ports       software interrupts / port instructions (linear sweep, so with false hits in data)
  python3 rep.py str                strings
FASHION_IMG=<file> uses another image (the Symposium beta's: unpacked/beta/fashion_img.bin).
"""
import os
import re
import struct
import sys

import capstone

HERE = os.path.dirname(os.path.abspath(__file__))
SEG = open(os.environ.get('FASHION_IMG') or os.path.join(HERE, 'unpacked', 'fashion_img.bin'), 'rb').read()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def rd(a, n): return SEG[a:a + n]
def rd16(a): return struct.unpack_from('<H', SEG, a)[0]
def rd32(a): return struct.unpack_from('<I', SEG, a)[0]
def rdf(a): return struct.unpack_from('<f', SEG, a)[0]
def rdd(a): return struct.unpack_from('<d', SEG, a)[0]


def cstr(a, n=60):
    e = a
    while e < len(SEG) and e - a < n and 32 <= SEG[e] < 127: e += 1
    return SEG[a:e].decode('latin1')


def annotate(ins):
    txt = f'{ins.address:06x}: {ins.mnemonic:6s} {ins.op_str}'
    for m in re.finditer(r'0x([0-9a-f]{3,6})\b', ins.op_str):
        v = int(m.group(1), 16)
        if v < len(SEG) - 8:
            s = cstr(v)
            if len(s) >= 5: txt += f'   ; "{s}"'
            if ins.mnemonic.startswith('f') and 'dword ptr [0x' in ins.op_str: txt += f'   ; ={rdf(v):.6g} / {rd32(v)}'
            if ins.mnemonic.startswith('f') and 'qword ptr [0x' in ins.op_str: txt += f'   ; ={rdd(v):.9g}'
    return txt


def dis(start, n=60):
    out = []
    a = start
    while len(out) < n and a < len(SEG):
        ins = next(md.disasm(SEG[a:a + 15], a), None)
        if ins is None:
            out.append(f'{a:06x}: db     {SEG[a]:#x}')
            a += 1
            continue
        out.append(annotate(ins))
        a += ins.size
    return '\n'.join(out)


def func(start, limit=20000):
    seen, todo, out = set(), [start], {}
    while todo and len(out) < limit:
        a = todo.pop()
        while a not in seen and 0 <= a < len(SEG):
            seen.add(a)
            ins = next(md.disasm(SEG[a:a + 15], a), None)
            if ins is None: break
            out[a] = ins
            m = ins.mnemonic
            if m.startswith('j') or m.startswith('loop'):
                try: todo.append(int(ins.op_str, 16))
                except ValueError: pass
                if m == 'jmp': break
            if m in ('ret', 'retf', 'iretd', 'iret'): break
            a += ins.size
    return '\n'.join(annotate(out[a]) for a in sorted(out))


def call_targets():
    t = {}
    for i in range(len(SEG) - 5):
        if SEG[i] == 0xE8:
            dst = i + 5 + struct.unpack_from('<i', SEG, i + 1)[0]
            if 0 <= dst < len(SEG): t.setdefault(dst, []).append(i)
    return t


def xref(v):
    pat = struct.pack('<I', v)
    return [m.start() for m in re.finditer(re.escape(pat), SEG, re.S)]


if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'func': print(func(int(sys.argv[2], 16)))
    elif cmd == 'dis': print(dis(int(sys.argv[2], 16), int(sys.argv[3]) if len(sys.argv) > 3 else 60))
    elif cmd == 'calls': print(' '.join(hex(x) for x in call_targets().get(int(sys.argv[2], 16), [])))
    elif cmd == 'xref': print(' '.join(hex(x) for x in xref(int(sys.argv[2], 16))))
    elif cmd == 'funcs':
        t = call_targets()
        for dst in sorted(t):
            if len(t[dst]) >= 2 or SEG[dst] in (0x55, 0x60, 0x53, 0x56, 0x57):
                print(f'{dst:06x} callers={len(t[dst])}')
    elif cmd in ('ints', 'ports'):
        a = 0
        want = ('int',) if cmd == 'ints' else ('in', 'out', 'outsb', 'insb')
        while a < len(SEG):
            ins = next(md.disasm(SEG[a:a + 15], a), None)
            if ins is None:
                a += 1
                continue
            if ins.mnemonic in want: print(annotate(ins))
            a += ins.size
    elif cmd == 'str':
        for m in re.finditer(rb'[\x20-\x7e]{6,}', SEG):
            print(f'{m.start():06x} {m.group().decode()}')
