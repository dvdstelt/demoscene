"""Load CONTRAST.EXE's program as DOS/4GW does and write it as one flat image.

CONTRAST.EXE is a DOS/4GW Professional (1995) bound executable: the extender's MZ stub and kernel, then, at file
offset 0x2beb4, a second MZ stub whose e_lfanew (0x2998) points at the LE header of the Watcom C program at
0x2e84c. The LE's data-page offset counts from that second stub, so the base of every file offset in the LE is
0x2beb4. The program is not compressed. It has two objects:

  object 1  code   loaded at 0x10000, 0x1d2e9 bytes (30 pages)
  object 2  data   loaded at 0x30000, 0x3aac0 bytes (11 pages of initialised data, then BSS and the stack, top
                   0x6aac0)

DOS/4GW loads them at these linear addresses (zero-based flat model), and the fixups (all internal, 32-bit offsets)
point there. This script applies them and writes object 1 at 0x10000 .. object 2's end as unpacked/contrast_img.bin
(the gap between the objects and the BSS are zero), so linear address A is at offset A - 0x10000 of the file.

usage: python3 unpack.py [../original/CONTRAST.EXE]
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = 0x10000


def load(path):
    d = open(path, 'rb').read()
    # The bound program's own MZ stub: the last MZ header whose e_lfanew points at an 'LE' header.
    stub = None
    for i in range(0, len(d) - 0x40):
        if d[i:i + 2] == b'MZ':
            lf = struct.unpack_from('<I', d, i + 0x3c)[0]
            if i + lf + 2 <= len(d) and d[i + lf:i + lf + 2] == b'LE':
                stub = i
    assert stub is not None, 'no bound LE program'
    le = stub + struct.unpack_from('<I', d, stub + 0x3c)[0]
    h = lambda off: struct.unpack_from('<I', d, le + off)[0]
    npages, pgsize, lastpg = h(0x14), h(0x28), h(0x2c)
    eip_obj, eip, esp_obj, esp = h(0x18), h(0x1c), h(0x20), h(0x24)
    objtab, nobj, pgtab = le + h(0x40), h(0x44), le + h(0x48)
    fxpg, fxrec = le + h(0x68), le + h(0x6c)
    datapg = stub + h(0x80)
    objs = []
    for i in range(nobj):
        vsize, base, flags, pidx, pcnt, _ = struct.unpack_from('<6I', d, objtab + i * 24)
        objs.append(dict(vsize=vsize, base=base, flags=flags, pidx=pidx, pcnt=pcnt))
    pages = []
    for i in range(npages):
        b = d[pgtab + i * 4:pgtab + i * 4 + 4]
        pages.append(((b[0] << 16) | (b[1] << 8) | b[2], b[3]))
    assert datapg + (npages - 1) * pgsize + lastpg == len(d), 'pages do not end at the end of the file'
    mem = []
    for o in objs:
        buf = bytearray(max(o['vsize'], o['pcnt'] * pgsize))
        for k in range(o['pcnt']):
            pn, fl = pages[o['pidx'] - 1 + k]
            assert fl == 0, 'only legal physical pages expected'
            src = datapg + (pn - 1) * pgsize
            n = lastpg if pn == npages else pgsize
            buf[k * pgsize:k * pgsize + n] = d[src:src + n]
        mem.append(buf)
    fxoffs = [struct.unpack_from('<I', d, fxpg + 4 * i)[0] for i in range(npages + 1)]
    nfix = 0
    kinds = {}
    for oi, o in enumerate(objs):
        for k in range(o['pcnt']):
            g = o['pidx'] - 1 + k
            p, end = fxrec + fxoffs[g], fxrec + fxoffs[g + 1]
            while p < end:
                src, flg = d[p], d[p + 1]
                p += 2
                if src & 0x20:
                    cnt = d[p]
                    p += 1
                else:
                    so = struct.unpack_from('<h', d, p)[0]
                    p += 2
                assert flg & 3 == 0, f'not an internal fixup: {flg:#x}'
                if flg & 0x40:
                    tobj = struct.unpack_from('<H', d, p)[0]
                    p += 2
                else:
                    tobj = d[p]
                    p += 1
                stype = src & 0x0f
                if stype == 2:
                    toff = 0
                elif flg & 0x10:
                    toff = struct.unpack_from('<I', d, p)[0]
                    p += 4
                else:
                    toff = struct.unpack_from('<H', d, p)[0]
                    p += 2
                if src & 0x20:
                    srcoffs = [struct.unpack_from('<h', d, p + 2 * j)[0] for j in range(cnt)]
                    p += 2 * cnt
                else:
                    srcoffs = [so]
                buf = mem[oi]
                tgt = objs[tobj - 1]['base'] + toff
                for so in srcoffs:
                    at = k * pgsize + so
                    if at < 0 or at + 4 > len(buf):
                        # a fixup that crosses into the next page is listed on both pages; the other one applies it
                        continue
                    kinds[stype] = kinds.get(stype, 0) + 1
                    if stype == 7:
                        struct.pack_into('<I', buf, at, tgt)
                    elif stype == 8:
                        struct.pack_into('<i', buf, at, tgt - (o['base'] + at + 4))
                    elif stype == 2:
                        struct.pack_into('<H', buf, at, tobj)
                    elif stype == 5:
                        struct.pack_into('<H', buf, at, tgt & 0xffff)
                    elif stype == 6:
                        struct.pack_into('<IH', buf, at, tgt, tobj)
                    else:
                        raise ValueError(f'fixup type {stype}')
                    nfix += 1
    info = dict(stub=stub, le=le, datapg=datapg, objs=objs, entry=objs[eip_obj - 1]['base'] + eip,
                stack=objs[esp_obj - 1]['base'] + esp, nfix=nfix, kinds=kinds)
    return info, mem


def image(info, mem):
    end = max(o['base'] + o['vsize'] for o in info['objs'])
    img = bytearray(end - BASE)
    for o, buf in zip(info['objs'], mem):
        img[o['base'] - BASE:o['base'] - BASE + o['vsize']] = buf[:o['vsize']]
    return img


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'original', 'CONTRAST.EXE')
    info, mem = load(path)
    img = image(info, mem)
    print(f"bound program: stub at {info['stub']:#x}, LE header at {info['le']:#x}, pages at {info['datapg']:#x}")
    for i, o in enumerate(info['objs']):
        print(f"object {i + 1}: {o['base']:#x} .. {o['base'] + o['vsize']:#x} ({o['vsize']:#x} bytes, "
              f"{o['pcnt']} pages, flags {o['flags']:#x})")
    print(f"entry {info['entry']:#x}, stack top {info['stack']:#x}, {info['nfix']} fixups applied {info['kinds']}")
    os.makedirs(os.path.join(HERE, 'unpacked'), exist_ok=True)
    out = os.path.join(HERE, 'unpacked', 'contrast_img.bin')
    open(out, 'wb').write(img)
    print(f'{out}: {len(img)} bytes from {BASE:#x}, sha256 {hashlib.sha256(img).hexdigest()}')


if __name__ == '__main__':
    main()
