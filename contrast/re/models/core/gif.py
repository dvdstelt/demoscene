"""Python port of CONTRAST.EXE's GIF loader 0x11340 (with 0x11070 read16 and 0x110fc getCode), notes-core.md
section "The GIF loader". Run as a script it checks every GIF in CONTRAST.BIN: the header fields the loader skips,
and the decoded indices and palette against PIL's decoder.

In Python: load(data_from_entry_start) -> (ok, pixels bytes, palette 768 bytes (8-bit), width, height)
"""
import io
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.join(HERE, '..', '..')
sys.path.insert(0, RE)
import files  # noqa: E402

MASK = [0, 1, 3, 7, 0xf, 0x1f, 0x3f, 0x7f, 0xff, 0x1ff, 0x3ff, 0x7ff, 0xfff]   # 0x30058


class Reader:
    def __init__(self, d, p):
        self.d, self.p = d, p

    def getc(self):
        if self.p >= len(self.d):
            return -1                            # EOF (fgetc); never reached with the archive's files
        b = self.d[self.p]
        self.p += 1
        return b

    def read(self, n):
        b = self.d[self.p:self.p + n]
        self.p += n
        return b


def load(d, p=0, want_pixels=True):
    """d: CONTRAST.BIN (or a GIF file), p: offset of the file. Mirrors 0x11340 step by step."""
    f = Reader(d, p)
    hdr = f.read(6)
    if hdr[:3] != b'GIF':                        # strncmp(buf, "GIF", 3); the version is not looked at
        return False, None, None, None, None
    f.read(7)                                    # logical screen descriptor: ignored
    pal = bytearray(768)
    for i in range(256):                         # 768 bytes of colour table, always (the flags are not read)
        pal[3 * i] = f.getc(); pal[3 * i + 1] = f.getc(); pal[3 * i + 2] = f.getc()
    f.read(5)                                    # ',' left top: ignored, no extension blocks expected
    w = f.getc() | f.getc() << 8                 # 0x11070
    h = f.getc() | f.getc() << 8
    if not want_pixels:
        return True, None, bytes(pal), w, h
    f.read(1)                                    # image flags: ignored (no local table, no interlace)
    size = f.getc()
    if size < 2 or size > 9:
        return False, None, bytes(pal), w, h
    # LZW (S. Bennett's decoder, 1987)
    st = {'nbits': 0, 'navail': 0, 'buf': b'', 'bp': 0, 'b1': 0}
    curr = size + 1
    top = 1 << curr
    clear = 1 << size
    eoi = clear + 1
    newcodes = clear + 2
    slot = newcodes
    prefix = [0] * 4097                         # 0x46670 (dword), indexed by slot
    suffix = [0] * 4097                         # 0x4a678 (byte)
    out = bytearray()
    stack = []                                  # 0x4b679

    def get_code():
        if st['nbits'] == 0:
            if st['navail'] <= 0:
                n = f.getc()
                st['navail'] = n
                st['buf'] = f.read(n) if n > 0 else b''
                st['bp'] = 0
            st['b1'] = st['buf'][st['bp']] if st['bp'] < len(st['buf']) else 0
            st['bp'] += 1
            st['nbits'] = 8
            st['navail'] -= 1
        ret = st['b1'] >> (8 - st['nbits'])
        while curr > st['nbits']:
            if st['navail'] <= 0:
                n = f.getc()
                st['navail'] = n
                st['buf'] = f.read(n) if n > 0 else b''
                st['bp'] = 0
            st['b1'] = st['buf'][st['bp']] if st['bp'] < len(st['buf']) else 0
            st['bp'] += 1
            ret |= st['b1'] << st['nbits']
            st['nbits'] += 8
            st['navail'] -= 1
        st['nbits'] -= curr
        return ret & MASK[curr]

    oc = fc = 0
    while True:
        c = get_code()
        if c == eoi:
            break
        if c == clear:
            curr = size + 1
            slot = newcodes
            top = 1 << curr
            c = get_code()
            while c == clear:
                c = get_code()
            if c == eoi:
                break
            if c >= slot:
                c = 0
            oc = fc = c
            out.append(c & 0xff)
            continue
        code = c
        if code >= slot:
            stack.append(fc)
            code = oc
        while code >= newcodes:
            stack.append(suffix[code])
            code = prefix[code]
        stack.append(code & 0xff)
        if slot < top:
            fc = code
            suffix[slot] = code & 0xff
            prefix[slot] = oc
            slot += 1
            oc = c
        if slot >= top and curr < 12:
            top <<= 1
            curr += 1
        while stack:
            out.append(stack.pop())
    return True, bytes(out), bytes(pal), w, h


def structure(d, p, size):
    """The fields the loader skips, read properly: version, GCT flag/size, what follows the table, image
    descriptor flags, position, size, LZW code size."""
    g = d[p:p + size]
    ver = g[:6].decode('latin1')
    sw, sh, flags, bg, asp = struct.unpack_from('<HHBBB', g, 6)
    q = 13
    gct = 0
    if flags & 0x80:
        gct = 3 << ((flags & 7) + 1)
    q += gct
    ext = []
    while g[q] == 0x21:                         # extension blocks
        lab = g[q + 1]
        q += 2
        n = 0
        while g[q]:
            n += g[q]
            q += g[q] + 1
        q += 1
        ext.append((lab, n))
    sep = g[q]
    x, y, w, h, iflags = struct.unpack_from('<HHHHB', g, q + 1)
    code = g[q + 10]
    return dict(ver=ver, screen=(sw, sh), gct=gct // 3, ext=ext, sep=sep, pos=(x, y), size=(w, h),
                interlace=bool(iflags & 0x40), lct=bool(iflags & 0x80), code=code, flags=flags)


def main():
    from PIL import Image
    d = open(files.BIN, 'rb').read()
    bad = 0
    for name, off, size in files.entries(d):
        if not name.endswith('.gif'):
            continue
        s = structure(d, off, size)
        ok, px, pal, w, h = load(d, off)
        im = Image.open(io.BytesIO(d[off:off + size]))
        ref = im.tobytes()
        q = off + 13                             # the file's colour table, read directly
        rpal = d[q:q + 3 * s['gct']] + bytes(768 - 3 * s['gct'])
        if im.mode not in ('P', 'L'):
            ref = None
        same = px[:w * h] == ref and pal == rpal
        extra = len(px) - w * h
        print('%-13s %s screen %3dx%-3d gct %3d ext %-14s pos %-7s %3dx%-3d il %d lct %d code %d  '
              'pixels %s (+%d) palette %s  used %d..%d  PIL %s' % (
                  name, s['ver'], s['screen'][0], s['screen'][1], s['gct'], s['ext'], s['pos'], w, h,
                  s['interlace'], s['lct'], s['code'], 'same' if px[:w * h] == ref else 'DIFFERENT', extra,
                  'same' if pal == rpal else 'DIFFERENT', min(px), max(px), im.mode))
        bad += not same or extra != 0
    print('files that differ:', bad)


if __name__ == '__main__':
    main()
