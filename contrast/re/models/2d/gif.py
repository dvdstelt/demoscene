"""Minimal GIF 87a/89a decoder for the scope's pictures: returns the raw colour indices (no remapping) and the
global palette (8-bit components), as the original's loader 0x11340 stores them.

usage: import gif; w, h, idx, pal = gif.load('final')   # idx: numpy uint8 (h, w), pal: bytes(768)
"""
import os
import struct

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FILES = os.path.join(HERE, '..', '..', 'unpacked', 'files')


def decode(d):
    assert d[:3] == b'GIF'
    w, h, flags, bg, aspect = struct.unpack_from('<HHBBB', d, 6)
    p = 13
    pal = bytes(768)
    if flags & 0x80:
        n = 2 << (flags & 7)
        pal = d[p:p + 3 * n] + bytes(768 - 3 * n)
        p += 3 * n
    while d[p] == 0x21:                     # extensions
        p += 2
        while d[p]:
            p += d[p] + 1
        p += 1
    assert d[p] == 0x2c
    x0, y0, iw, ih, iflags = struct.unpack_from('<HHHHB', d, p + 1)
    p += 10
    if iflags & 0x80:
        n = 2 << (iflags & 7)
        pal = d[p:p + 3 * n] + bytes(768 - 3 * n)
        p += 3 * n
    mincode = d[p]
    p += 1
    data = bytearray()
    while d[p]:
        data += d[p + 1:p + 1 + d[p]]
        p += d[p] + 1
    # LZW
    clear = 1 << mincode
    end = clear + 1
    out = bytearray()
    bits = 0
    nbits = 0
    q = 0
    size = mincode + 1
    table = [bytes([i]) for i in range(clear)] + [b'', b'']
    prev = None
    while True:
        while nbits < size:
            if q >= len(data):
                break
            bits |= data[q] << nbits
            q += 1
            nbits += 8
        if nbits < size:
            break
        code = bits & ((1 << size) - 1)
        bits >>= size
        nbits -= size
        if code == clear:
            size = mincode + 1
            table = table[:clear + 2]
            prev = None
            continue
        if code == end:
            break
        if prev is None:
            entry = table[code]
        elif code < len(table):
            entry = table[code]
            table.append(prev + entry[:1])
        else:
            entry = prev + prev[:1]
            table.append(entry)
        out += entry
        prev = entry
        if len(table) == (1 << size) and size < 12:
            size += 1
    img = np.frombuffer(bytes(out[:iw * ih]).ljust(iw * ih, b'\0'), np.uint8).reshape(ih, iw)
    if iflags & 0x40:                       # interlaced
        rows = list(range(0, ih, 8)) + list(range(4, ih, 8)) + list(range(2, ih, 4)) + list(range(1, ih, 2))
        img2 = np.zeros_like(img)
        for k, r in enumerate(rows):
            img2[r] = img[k]
        img = img2
    return iw, ih, img, pal


def load(name):
    if '.' not in name:
        name += '.gif'
    return decode(open(os.path.join(FILES, name), 'rb').read())


def pal6(pal):
    """The palette as the DAC shows it (0x10ee0 writes each 8-bit component >> 2)."""
    return np.frombuffer(pal, np.uint8).reshape(256, 3) >> 2


def rgb(idx, pal6v):
    """indices -> RGB (8-bit, v6 * 255 / 63)."""
    return (pal6v[idx].astype(np.float32) * 255 / 63 + 0.5).astype(np.uint8)


if __name__ == '__main__':
    import sys
    for n in sys.argv[1:]:
        w, h, idx, pal = load(n)
        cnt = np.bincount(idx.ravel(), minlength=256)
        print(n, w, h, 'indices used', int((cnt > 0).sum()), 'min', idx.min(), 'max', idx.max())
