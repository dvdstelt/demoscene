"""Model of the shared text printer 0x3a304 and a check of every printed text layer in full.frames.

render(ptr) lays out the string at ptr + 1 .. (up to the byte 0x01) like 0x3a304: width = sum of the glyph table's
widths (8 for a byte not in the table), x0 = (320 - width) >> 1, glyph k = font cell k (32 columns per cell, 20
rows, values 0..3) OR'ed into a 320 x 20 line; returns the levels 0..3 (the printer's bytes >> 6).

For every record of the parts that print, the text layer of the capture (index >> 6 in the part's text rows) is
compared with the rendered candidates: part 0x5b4bc rows 180..199 of 200, parts 0x5e143 / 0x675a5 rows 200..219
of 240, parts 0x61640 / 0x6a942 the whole screen (eight lines at rows 16 + 21 j). Writes printer.txt (per record:
the string shown) and prints the runs of equal strings with their records and music positions.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from capture import Frames, ticks

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
img = open(os.path.join(RE, 'unpacked', 'religion.bin'), 'rb').read()
B = 0xec0
FONT = np.frombuffer(img[B + 0x23fa:B + 0x23fa + 20 * 1760], np.uint8).reshape(20, 1760)
TAB = {}
a = 0xbb3a
k = 0
while img[B + a]:
    TAB[img[B + a]] = (k, img[B + a + 1])
    a += 2
    k += 1


def text_at(ptr):
    s = bytearray()
    p = ptr + 1
    while img[B + p] != 1:
        s.append(img[B + p])
        p += 1
    return bytes(s)


def width(s):
    return sum(TAB[c][1] if c in TAB else 8 for c in s)


def render(s):
    """levels (20, 320) of the line buffer for the bytes s"""
    buf = np.zeros(20 * 320 + 2000, np.uint8)
    x = (320 - width(s)) >> 1
    for c in s:
        if c not in TAB:
            x += 8
            continue
        k, w = TAB[c]
        for r in range(20):
            o = 320 * r + x
            buf[o:o + w] |= FONT[r, k * 32:k * 32 + w]
        x += w
    return buf[:6400].reshape(20, 320), (320 - width(s)) >> 1


def page(ptr):
    """the pages of parts 0x61640 / 0x6a942 (0x61538 / 0x6a83a): lines at rows 16 + 21 j until 01 02"""
    out = np.zeros((200, 320), np.uint8)
    lines = []
    off = 0
    base = ptr
    y = 16
    while True:
        s = text_at(base + off)
        lev, x0 = render(s)
        out[y:y + 20] |= lev
        lines.append((y, x0, width(s), s))
        e = base + 1 + off
        i = off
        while img[B + base + 1 + i] != 1:
            i += 1
        i += 1
        if img[B + base + 1 + i + 1] == 2:
            break
        off = i
        y += 21
    return out, lines


def strings_from(ptr, double):
    """the list of a word list (parts 0x5e143 with double separators, 0x675a5): offsets the callback steps through"""
    out = []
    off = 0
    edi = ptr + 1
    while True:
        out.append((off, text_at(ptr + off)))
        i = off
        while True:
            c = img[B + edi + i]
            i += 1
            if c == 2:
                return out
            if c == 1:
                if img[B + edi + i] == 2:
                    return out
                break
        off = i


if __name__ == '__main__':
    F = Frames()
    T = ticks()
    rep = open(os.path.join(HERE, 'printer.txt'), 'w')
    rep.write('# record part order row  shown-string (or - for none)  exact\n')
    allruns = []
    # part 1
    cands1 = {0x4b22b: text_at(0x4b22b), 0x4b234: text_at(0x4b234)}
    lists = {'5e143': strings_from(0x5dbd9, True), '675a5': strings_from(0x6725f, False)}
    pages = {'61640': [page(0x61246), page(0x612bf)], '6a942': [page(0x6a5da)]}
    for name, L in lists.items():
        print('list of %s: %d entries' % (name, len(L)))
        for off, s in L:
            print('   +%-4d %-28r width %d x0 %d' % (off, s.decode('latin1'), width(s), (320 - width(s)) >> 1))
    for name, P in pages.items():
        for pg, lines in P:
            print('page of %s:' % name)
            for y, x0, w, s in lines:
                print('   row %3d x %3d width %3d %r' % (y, x0, w, s.decode('latin1')))
    rend = {}
    def R(s):
        if s not in rend:
            rend[s] = render(s)[0]
        return rend[s]
    stats = {}
    for k in range(F.n):
        part = T[k]['part']
        if part not in ('5b4bc', '5e143', '675a5', '61640', '6a942'):
            continue
        w, h, fl, _ = F.header(k)
        if not fl:
            continue
        a = F.idx(k) >> 6
        shown, exact = '-', ''
        if part == '5b4bc':
            if h != 200:
                continue
            lay = a[180:200]
            for p, s in cands1.items():
                if np.array_equal(lay, R(s)):
                    shown, exact = s.decode('latin1'), 'exact'
                    break
            else:
                if lay.any():
                    shown, exact = '?', 'MISMATCH'
        elif part in lists:
            if h != 240:
                continue
            lay = a[200:220]
            if lay.any() or a.any():
                for off, s in lists[part]:
                    if s and np.array_equal(lay, R(s)) and not a[:200].any() and not a[220:].any():
                        shown, exact = '%d:%s' % (off, s.decode('latin1')), 'exact'
                        break
                else:
                    if lay.any():
                        shown, exact = '?', 'MISMATCH'
        else:
            if h != 200:
                continue
            for i, (pg, lines) in enumerate(pages[part]):
                if np.array_equal(a, pg):
                    shown, exact = 'page%d' % (i + 1), 'exact'
                    break
            else:
                if a.any():
                    shown, exact = '?', 'MISMATCH'
        stats[(part, exact or 'none')] = stats.get((part, exact or 'none'), 0) + 1
        rep.write('%d %s %d %d %s %s\n' % (k, part, T[k]['order'], T[k]['row'], shown.replace(' ', '_'), exact))
        if allruns and allruns[-1][0] == part and allruns[-1][1] == shown:
            allruns[-1][3] = k
        else:
            allruns.append([part, shown, k, k])
    rep.close()
    print('records per part and result:', stats)
    for part, shown, k0, k1 in allruns:
        print('%s records %5d..%5d (%4d)  %02d:%02d .. %02d:%02d  %s' % (
            part, k0, k1, k1 - k0 + 1, T[k0]['order'], T[k0]['row'], T[k1]['order'], T[k1]['row'], shown))
