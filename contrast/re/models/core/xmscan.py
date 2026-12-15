"""Scan CONTRAST.XM's song: order table and the effects used (count per effect), and list every row with an
effect of the given numbers (default: those that are not plain FT2 effects 0..0x21).

usage: python3 xmscan.py [effect ...]     effects in hex, e.g. 20 for W
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
XM = os.path.join(HERE, '..', '..', '..', 'original', 'CONTRAST.XM')


def load(path=XM):
    d = open(path, 'rb').read()
    assert d[:17] == b'Extended Module: '
    hsize = struct.unpack_from('<I', d, 60)[0]
    songlen, restart, nch, npat, nins, flags, tempo, bpm = struct.unpack_from('<HHHHHHHH', d, 64)
    orders = list(d[80:80 + songlen])
    p = 60 + hsize
    pats = []
    for _ in range(npat):
        hl, pack, rows, size = struct.unpack_from('<IBHH', d, p)
        data = d[p + hl:p + hl + size]
        p += hl + size
        cells = []
        q = 0
        for r in range(rows):
            row = []
            for c in range(nch):
                if size == 0:
                    row.append((0, 0, 0, 0, 0))
                    continue
                b = data[q]
                if b & 0x80:
                    q += 1
                    v = []
                    for bit in range(5):
                        if b & (1 << bit):
                            v.append(data[q]); q += 1
                        else:
                            v.append(0)
                    row.append(tuple(v))
                else:
                    row.append(tuple(data[q:q + 5])); q += 5
            cells.append(row)
        pats.append(cells)
    return dict(orders=orders, restart=restart, nch=nch, npat=npat, nins=nins, tempo=tempo, bpm=bpm, pats=pats)


def main():
    m = load()
    want = {int(x, 16) for x in sys.argv[1:]}
    print('song length', len(m['orders']), 'restart', m['restart'], 'channels', m['nch'], 'patterns', m['npat'],
          'speed', m['tempo'], 'bpm', m['bpm'])
    print('orders', m['orders'])
    count = {}
    for pi, pat in enumerate(m['pats']):
        for r, row in enumerate(pat):
            for c, (n, i, v, fx, par) in enumerate(row):
                if fx or par:
                    count[fx] = count.get(fx, 0) + 1
    print('effects used:', ', '.join('%x:%d' % kv for kv in sorted(count.items())))
    if not want:
        want = {fx for fx in count if fx > 0x21}
    for o, pi in enumerate(m['orders']):
        for r, row in enumerate(m['pats'][pi]):
            for c, (n, i, v, fx, par) in enumerate(row):
                if fx in want and (fx or par):
                    print('order %3d pattern %2d row %2d ch %2d effect %x %02x' % (o, pi, r, c, fx, par))


if __name__ == '__main__':
    main()
