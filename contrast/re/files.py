"""List or extract the files in CONTRAST.BIN.

CONTRAST.BIN is a table of 24-byte entries, `char name[16]; uint32 offset; uint32 size` (offsets from the start of
the file), followed by the files. The table ends where the first file starts (an entry with an empty name may pad
it). The program looks files up by name (notes-core.md).

usage: python3 files.py [--extract DIR] [../original/CONTRAST.BIN]
In Python: import files; files.entries(data) -> [(name, offset, size)].
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, '..', 'original', 'CONTRAST.BIN')


def entries(d):
    out = []
    first = len(d)
    p = 0
    while p + 24 <= first:
        name = d[p:p + 16].split(b'\0')[0].decode('latin1')
        off, size = struct.unpack_from('<II', d, p + 16)
        p += 24
        if not name:
            continue
        out.append((name, off, size))
        first = min(first, off)
    return out


def main():
    args = sys.argv[1:]
    out = None
    if args[:1] == ['--extract']:
        out = args[1]
        args = args[2:]
    d = open(args[0] if args else BIN, 'rb').read()
    ents = entries(d)
    for name, off, size in ents:
        print(f'{off:#9x} {size:8d}  {name}')
        if out:
            os.makedirs(out, exist_ok=True)
            open(os.path.join(out, name), 'wb').write(d[off:off + size])
    end = max(off + size for _, off, size in ents)
    print(f'{len(ents)} files, table {min(o for _, o, _ in ents):#x} bytes, data ends at {end:#x} of {len(d):#x}')


if __name__ == '__main__':
    main()
