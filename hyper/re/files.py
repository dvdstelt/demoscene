"""The files in Hyper.dat, the demo's "(B)ZIP" archive.

Layout (see NOTES.md, "Hyper.dat"): an 8-byte magic "(B)ZIP\\0\\0", a 16-bit version (0x0102), 16 bits of zero, a
32-bit file count, then one 48-byte entry per file: char name[32] (NUL-terminated), uint32 offset (from the start of
the archive), uint32 size, uint32 stored size, uint32 0. Every file of the release is stored, not compressed (both
sizes are equal); the data follow the table.

usage: python3 files.py                       list the files
       python3 files.py --extract DIR         extract them to DIR (names as stored)
In Python: import files; files.entries(data) -> [(name, offset, size)]
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DAT = os.path.join(HERE, '..', 'original', 'Hyper.dat')


def entries(d):
    assert d[:8] == b'(B)ZIP\0\0', 'not a (B)ZIP archive'
    ver, zero, n = struct.unpack_from('<HHI', d, 8)
    out = []
    for k in range(n):
        e = d[0x10 + 48 * k:0x10 + 48 * (k + 1)]
        name = e[:32].split(b'\0')[0].decode('latin1')
        off, size, stored, flags = struct.unpack_from('<4I', e, 32)
        assert size == stored and flags == 0, name
        out.append((name, off, size))
    return out


def read(name, d=None):
    """The file NAME (case ignored, as DOS and the demo's loader do)."""
    d = d or open(DAT, 'rb').read()
    for n, off, size in entries(d):
        if n.lower() == name.lower():
            return d[off:off + size]
    raise KeyError(name)


def main():
    d = open(DAT, 'rb').read()
    es = entries(d)
    if len(sys.argv) > 2 and sys.argv[1] == '--extract':
        os.makedirs(sys.argv[2], exist_ok=True)
        for n, off, size in es:
            open(os.path.join(sys.argv[2], n), 'wb').write(d[off:off + size])
        print('%d files extracted to %s' % (len(es), sys.argv[2]))
        return
    for k, (n, off, size) in enumerate(es):
        print('%3d %-16s %#8x %8d  %r' % (k, n, off, size, d[off:off + 8]))


if __name__ == '__main__':
    main()
