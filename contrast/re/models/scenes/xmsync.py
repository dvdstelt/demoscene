"""List the effects in CONTRAST.XM that are not plain FastTracker 2 effects 0..F, with their order / row.

Used to find the MIDAS sync command (GMP command 0x16, 0x24474: [handle + 0x50] = parameter) that the 3D parts wait
for (info block +0x14). usage: python3 xmsync.py
"""
import os
import struct
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
XM = open(os.path.join(HERE, '..', '..', '..', 'original', 'CONTRAST.XM'), 'rb').read()


def patterns():
    hdr = 60
    hsize = struct.unpack_from('<I', XM, hdr)[0]
    songlen, restart, nch, npat, ninst, flags, tempo, bpm = struct.unpack_from('<HHHHHHHH', XM, hdr + 4)
    orders = list(XM[hdr + 20:hdr + 20 + songlen])
    p = hdr + hsize
    pats = []
    for i in range(npat):
        plen, ptype, nrows, psize = struct.unpack_from('<IBHH', XM, p)
        data = XM[p + plen:p + plen + psize]
        p += plen + psize
        rows = []
        q = 0
        for r in range(nrows):
            row = []
            for c in range(nch):
                if psize == 0:
                    row.append((0, 0, 0, 0, 0)); continue
                b = data[q]
                if b & 0x80:
                    q += 1
                    vals = []
                    for bit in range(5):
                        if b & (1 << bit):
                            vals.append(data[q]); q += 1
                        else:
                            vals.append(0)
                    row.append(tuple(vals))
                else:
                    row.append(tuple(data[q:q + 5])); q += 5
            rows.append(row)
        pats.append(rows)
    return orders, pats, nch, tempo, bpm


if __name__ == '__main__':
    orders, pats, nch, tempo, bpm = patterns()
    print('orders', len(orders), 'channels', nch, 'speed', tempo, 'bpm', bpm)
    cnt = Counter()
    for o, pi in enumerate(orders):
        for r, row in enumerate(pats[pi]):
            for c, (note, ins, vol, eff, par) in enumerate(row):
                if eff or par:
                    cnt[eff] += 1
                if eff >= 0x10 or (len(sys.argv) > 1 and eff == int(sys.argv[1], 16)):
                    print(f'order {o:3d} pattern {pi:2d} row {r:2d} ch {c:2d}: effect {eff:#x} param {par:#04x}')
    print({hex(k): v for k, v in sorted(cnt.items())})
