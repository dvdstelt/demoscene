"""List the picture files of Hyper.dat with their format as the demo's loader (0x416114) sees them: PNG IHDR
(size, bit depth, colour type, interlace), the chunks before IDAT, the PLTE length and the beBITMAP type the
decoder 0x41693c gives; BMP headers (size, bits, compression).

usage: python3 imgformats.py
"""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import files  # noqa: E402

CT = {(0, 1): 0, (0, 8): 3, (2, 8): 7, (3, 8): 2, (3, 4): 1, (6, 8): 8}
TYPES = {0: '1-bit', 1: '4-bit palette', 2: '8-bit palette', 3: '8-bit grey', 7: '24-bit BGR', 8: '32-bit BGRA'}
d = open(files.DAT, 'rb').read()
for name, off, size in files.entries(d):
    b = d[off:off + size]
    if b[:8] == b'\x89PNG\r\n\x1a\n':
        w, h, depth, ct, comp, filt, inter = struct.unpack_from('>IIBBBBB', b, 16)
        p, chunks, plte = 8, [], None
        while p < len(b):
            n, = struct.unpack_from('>I', b, p)
            t = b[p + 4:p + 8].decode('latin1')
            chunks.append(t)
            if t == 'PLTE':
                plte = n
            if t == 'IEND':
                break
            p += n + 12
        first = chunks[:chunks.index('IDAT')] if 'IDAT' in chunks else chunks
        typ = CT.get((ct, depth))
        print('%-14s PNG %4dx%-4d depth %d ct %d interlace %d -> %s plte %s chunks %s' % (
            name, w, h, depth, ct, inter, TYPES.get(typ, 'UNSUPPORTED'), plte, ','.join(first)))
    elif b[:2] == b'BM':
        w, h, planes, bits, compr = struct.unpack_from('<iiHHI', b, 18)
        print('%-14s BMP %4dx%-4d bits %d compression %d' % (name, w, h, bits, compr))
    elif b[:1] == b'\x0a':
        print('%-14s PCX' % name)
