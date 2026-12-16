"""List the XM effects in Hypermmx.xm by order:row, to find the music sync commands (which reach the demo's
sync handler 0x4007af through MIDAS's sync callback 0x400d2c)."""
import struct, sys, os, collections
HERE = os.path.dirname(os.path.abspath(__file__))
path = os.path.join(HERE, '..', '..', '..', 'original', 'Hypermmx.xm')
d = open(path, 'rb').read()
hdr = 60
hsize = struct.unpack('<I', d[hdr:hdr + 4])[0]
songlen, restart, nch, npat, nins, flags, tempo, bpm = struct.unpack('<HHHHHHHH', d[hdr + 4:hdr + 20])
order = list(d[hdr + 20:hdr + 20 + songlen])
p = hdr + hsize
pats = []
for i in range(npat):
    plen, ptype, nrows, psize = struct.unpack('<IBHH', d[p:p + 9])
    data = d[p + plen:p + plen + psize]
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
                    if b & (1 << bit): vals.append(data[q]); q += 1
                    else: vals.append(0)
            else:
                vals = list(data[q:q + 5]); q += 5
            row.append(tuple(vals))
        rows.append(row)
    pats.append(rows)

if __name__ == '__main__':
    print(f'song length {songlen}, channels {nch}, patterns {npat}, tempo {tempo}, bpm {bpm}')
    cnt = collections.Counter()
    for o, pi in enumerate(order):
        for r, row in enumerate(pats[pi]):
            for c, (note, ins, vol, eff, par) in enumerate(row):
                if eff or par: cnt[eff] += 1
                if eff == int(sys.argv[1] if len(sys.argv) > 1 else '32'):
                    print(f'{o:2d}:{r:02d} ch{c:2d} pat{pi:2d} eff {eff} par {par} (0x{par:02x})')
    print(dict(sorted(cnt.items())))
