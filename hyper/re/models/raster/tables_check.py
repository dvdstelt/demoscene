"""Checks the raster tables in a memory dump against the formulas of notes-raster.md section 2:

    python3 tables_check.py runs/fc3083

T1 0x498a18, T2 0x49ca18, T8 0x4a0a18, 0x4a9218, the reciprocals 0x4b9218 (built by 0x40e834) and the fog tables
0x4b9718 / 0x4bd718 / 0x4c1718 (0x40d714, from the raster object's densities [R+0x24], [R+0x28] and, for the
colour, the clear colour [R+0x38], which room3 sets to the same fog colour).  Arithmetic as x87.py."""
import sys
import struct
import numpy as np
from memview import Mem
from x87 import add, sub, mul, div, fist


def main():
    m = Mem(sys.argv[1] + '.mem')
    tab = lambda a, rows: np.frombuffer(m.b, np.uint8, rows * 256, a).reshape(rows, 256).astype(int)
    k, c = np.mgrid[0:64, 0:256]
    print('T1 0x498a18', (tab(0x498a18, 64) == np.minimum(k * c >> 6, 255)).all())
    print('T2 0x49ca18', (tab(0x49ca18, 64) == np.minimum(k * c >> 5, 255)).all())
    k8, c8 = np.mgrid[0:8, 0:256]
    print('T8 0x4a0a18', (tab(0x4a0a18, 8) == (k8 * c8 >> 3)).all())
    a8, b8 = np.mgrid[0:256, 0:256]
    print('0x4a9218', (tab(0x4a9218, 256) == (a8 * b8 >> 8)).all())
    rec = np.frombuffer(m.b, np.float32, 320, 0x4b9218)
    print('0x4b9218 (1/n, chopped)', all(float(rec[n]) == div(1.0, float(n)) for n in range(1, 320)), rec[0])
    R = m.u32(0x4988b8)
    a, b = m.f32(R + 0x24), m.f32(R + 0x28)
    col = m.u32(R + 0x38)
    k63 = struct.unpack('<f', m.b[0x45155f:0x451563])[0]
    bad = 0
    for ch, base in ((16, 0x4b9718), (8, 0x4bd718), (0, 0x4c1718)):
        f = (col >> ch) & 255
        t_ = tab(base, 64)
        for lev in range(64):
            t = add(mul(mul(float(lev), sub(b, a)), k63), a)
            for cc in range(256):
                bad += (fist(add(mul(float(f - cc), t), float(cc))) & 255) != t_[lev, cc]
    print('fog tables: a %r b %r colour %06x: %d entries differ' % (a, b, col, bad))


if __name__ == '__main__':
    main()
