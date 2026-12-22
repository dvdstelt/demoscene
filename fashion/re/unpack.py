"""Unpack FASHION.EXE (Logic Design, 1996): the program's 32-bit segment and the 16 files of its overlay.

FASHION.EXE is a chain of MZ programs in one file, followed by the demo's data (details in NOTES.md, "File layout"):

  file 0x0000..0x06cf   MZ 1: a small program runner, packed with WWPACK. It runs the MZ programs that follow it in the
                        same file one after the other (it hooks int 21h, so a program's exit starts the next one)
  file 0x06cf..0x252b   MZ 2: a program that runs before the demo (an anti-debug loader around a small check)
  file 0x252b..0xbfbf   MZ 3: the demo, packed with WWPACK: Tran's PMODE kernel (16 bit) and the 32-bit program
  file 0xbfbf..end      the overlay: 16 files one after the other, then their directory (16 times file offset and
                        size), then the number of files (a dword at the end of the file)

The offsets are those of the release; the Symposium beta has the same layout with other sizes. `wwpack` is a Python
transcription of WWPACK's decompressor. Its output was compared with the memory the program's own loader left when the
chain ran in an emulator: the same bytes.

Outputs (in --outdir, default ./unpacked):
  fashion_img.bin  the 32-bit segment: offset 0 = PMODE's code32 base (load segment + 0xea paragraphs), so an offset in
                   this file is a near pointer of the program
  kernel.bin       the 16-bit kernel before it (0xea0 bytes, relocated for load segment 0)
  mz2.bin          MZ 2 as it is in the file
  files/NN.bin     the overlay's files (NN = 00..15, their number in the directory)

usage (inside the toolbox):  python3 unpack.py ../original/FASHION.EXE [--outdir unpacked]
"""
import argparse
import hashlib
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
KERNEL = 0xea0           # size of the 16-bit kernel before the 32-bit segment


def mz_header(d, off):
    sig, cblp, cp, nrel, hdr, mina, maxa, ss, sp, ck, ip, cs, lfarlc, ov = struct.unpack_from('<14H', d, off)
    assert sig == 0x5a4d
    size = (cp - 1) * 512 + cblp if cblp else cp * 512
    return dict(size=size, nrel=nrel, hdr=hdr * 16, ss=ss, sp=sp, ip=ip, cs=cs, lfarlc=lfarlc)


def wwpack(src, p):
    """WWPACK's decompressor (in the release at file 0x528..0x6ad for MZ 1 and in MZ 3's stub, the same code).

    src[p:] is the compressed data. Bits come from 16-bit little-endian words, most significant bit first; the next word
    is read as soon as the 16th bit of the current one is taken, so words and literal bytes are interleaved in the
    stream. Returns (output, end offset).
    """
    out = bytearray()
    word = src[p] | src[p + 1] << 8
    p += 2
    left = 16

    def bits(n):
        nonlocal word, left, p
        v = 0
        for _ in range(n):
            v = v << 1 | word >> 15
            word = word << 1 & 0xffff
            left -= 1
            if not left:
                word = src[p] | src[p + 1] << 8
                p += 2
                left = 16
        return v

    first = True                                            # the first byte is a literal without a bit
    while True:
        if first or not bits(1):                            # 0: a literal byte
            first = False
            out.append(src[p])
            p += 1
            continue
        c = bits(2)
        if c == 2:                                          # 1 10 nnnn: the (n + 1)th distinct byte, going back
            n = bits(4)
            seen = set()
            i = len(out)
            while True:
                i -= 1
                if out[i] in seen:
                    continue
                seen.add(out[i])
                n -= 1
                if n < 0:
                    break
            out.append(out[i])
            continue
        if c == 3:                                          # 1 11: two bytes from nearby
            k = bits(2)
            if k < 2:
                off = bits(5 + k) + (1 << 5 + k) - 31
            else:
                off = bits(6 + k) + (1 << 6 + k) - 159
                if off - ((1 << 6 + k) - 159) == 0x1ff:     # the end code: 1 11 11 111111111, then one more bit
                    if not bits(1):
                        return bytes(out), p
                    continue                                # 1: only the pointers' segments are renormalised
            n = 2
        else:                                               # 1 0c: three bytes (c = 1) or more (c = 0)
            k = bits(3)
            if k < 3:
                w = k + 5
            elif k == 3:
                w = 8 + bits(1)
            elif k == 4:
                w = 10 + bits(1)
            elif k < 7:
                w = k + 7
            else:
                w = 0
            off = bits(15) + 0x3fe1 if not w else bits(w) + (1 << w) - 31
            if c == 1:
                n = 3
            elif not bits(1):
                n = 4 + bits(1)
            else:
                n = bits(3)
                if n:
                    n += 5
                else:
                    n = bits(4)
                    if n:
                        n += 12
                    elif bits(1):
                        n = bits(5) + 28
                    elif bits(1):
                        n = bits(6) + 60
                    elif bits(1):
                        n = bits(7) + 124
                    else:
                        n = bits(14)
        for _ in range(n):
            out.append(out[-off])


def parse(d):
    chain = []
    off = 0
    while d[off:off + 2] == b'MZ' and len(chain) < 3:
        h = mz_header(d, off)
        chain.append((off, h))
        off += h['size']
    n = struct.unpack_from('<I', d, len(d) - 4)[0]
    files = [struct.unpack_from('<II', d, len(d) - 4 - 8 * (n - i)) for i in range(n)]
    assert files[0][0] == off, 'the overlay does not follow the third program'
    for (a, s), (b, _) in zip(files, files[1:] + [(len(d) - 4 - 8 * n, 0)]):
        assert a + s == b
    return chain, files


def relocate(img, src, load):
    """The program's relocation loader (at 1 in the unpacked image's entry segment): add `load` to 18 words.

    src: the loader's constants: 'di' the first word's offset, 'n' the number of words, 'si' where the list of distances
    starts in 'code' (a byte; 0: a word follows; 1: 64 KB further).
    """
    img = bytearray(img)
    di, n, si, t = src['di'], src['n'], src['si'], src['code']
    seg = 0
    sites = []
    while True:
        a = seg * 16 + di
        sites.append(a)
        struct.pack_into('<H', img, a, (struct.unpack_from('<H', img, a)[0] + load) & 0xffff)
        n -= 1
        if not n:
            break
        while True:
            b = t[si]
            si += 1
            if b != 1:
                break
            seg += 0x1000
        if b == 0:
            di += struct.unpack_from('<H', t, si)[0]
            si += 2
        else:
            di += b
        if di > 0xffff:
            di &= 0xffff
            seg += 0x1000
    return bytes(img), sites


def program(d, load=0):
    """MZ 3 unpacked, relocated for load segment `load`: (16-bit kernel, 32-bit segment, relocation sites)."""
    chain, _ = parse(d)
    off, h = chain[2]
    src = d[off + h['hdr']:off + h['size']]
    img, end = wwpack(src, 0x41)
    # MZ 3's stub: at 9 `add cx, <segment of the entry code>`; the entry code ends the unpacked data
    entry = struct.unpack_from('<H', src, 0xc)[0] * 16
    code = img[entry:]
    assert code[1] == 0xbe and code[4] == 0xbf and code[7] == 0xb9
    r = dict(si=struct.unpack_from('<H', code, 2)[0], di=struct.unpack_from('<H', code, 5)[0],
             n=struct.unpack_from('<H', code, 8)[0], code=code)
    img, sites = relocate(img[:entry], r, load)
    return img[:KERNEL], img[KERNEL:], sites


XOR = 0xab               # every byte of the overlay's files is XORed with this


def lzw(f):
    """An overlay file (already without its XOR): 'LZ', the unpacked size (dword), then LZW codes (0x1db9e).

    The codes are 9 to 12 bits, least significant bit first; 0x100 clears the table, 0x101 ends the data; the width
    grows when the table's next free code reaches a power of two (after the entry is added).
    """
    assert f[:2] == b'LZ'
    size = struct.unpack_from('<I', f, 2)[0]
    raw = f[6:] + b'\0\0\0\0'
    out = bytearray()
    pos, width, nxt = 0, 9, 0x102
    table = {}
    prev = None

    def code():
        nonlocal pos
        i = pos >> 3
        v = (raw[i] | raw[i + 1] << 8 | raw[i + 2] << 16 | raw[i + 3] << 24) >> (pos & 7)
        pos += width
        return v & ((1 << width) - 1)
    while True:
        c = code()
        if c == 0x101:
            break
        if c == 0x100:
            width, nxt, table = 9, 0x102, {}
            c = code()
            prev = bytes([c & 0xff])
            out += prev
            continue
        cur = bytes([c]) if c < 0x100 else table[c] if c in table else prev + prev[:1]
        out += cur
        table[nxt] = prev + cur[:1]
        nxt += 1
        prev = cur
        if nxt >= 1 << width and width < 12:
            width += 1
    assert len(out) == size, (len(out), size)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe')
    ap.add_argument('--outdir', default=os.path.join(HERE, 'unpacked'))
    a = ap.parse_args()
    d = open(a.exe, 'rb').read()
    chain, files = parse(d)
    kernel, seg, sites = program(d)
    os.makedirs(os.path.join(a.outdir, 'files'), exist_ok=True)

    def put(name, data):
        open(os.path.join(a.outdir, name), 'wb').write(data)
        print('%-18s %7d  %s' % (name, len(data), hashlib.sha256(data).hexdigest()))
    print('programs: ' + ', '.join('%#x + %#x' % (o, h['size']) for o, h in chain))
    print('relocations: ' + ' '.join('%#x' % s for s in sites))
    put('kernel.bin', kernel)
    put('fashion_img.bin', seg)
    o, h = chain[1]
    put('mz2.bin', d[o:o + h['size']])
    for i, (o, s) in enumerate(files):
        put('files/%02d.bin' % i, lzw(bytes(b ^ XOR for b in d[o:o + s])))


if __name__ == '__main__':
    main()
