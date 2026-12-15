"""Model of the horizontal box blur 0x426d00 / 0x42cbcd (called by the end of frame 0x40c6fc while the engine's
blur counter [+0x1c] is above 4), checked against a capture of one call (plug_callcap.py on 0x426d00):

    python3 blur_model.py runs/blur432

In place on 32-bit 0x00RRGGBB rows: every output pixel is the mean of the pixels within `radius` to its left and
right that lie inside the row (the window is cut at the row ends and the mean taken over what is left), each
channel truncated.  The sums are integers; the mean is sum * (1/n) in single precision with chop (x87.py), 1/n from
the table at 0x4b9218 (1/n for n = 0..319, built by 0x40e834) at the row ends and 1/(2r+1) in the middle."""
import sys
import numpy as np
import x87
from x87 import add, mul, div, fist
from memview import Mem


def blur_row(px, r, recip):
    """px: list of 0x00RRGGBB ints (one row); returns the blurred row."""
    w = len(px)
    ch = [[(p >> s) & 255 for p in px] for s in (16, 8, 0)]
    k = div(1.0, add(mul(float(r), 2.0), 1.0))
    out = []
    sums = [sum(c[0:r + 1]) for c in ch]
    for i in range(w):
        lo, hi = i - r, i + r
        n = min(hi, w - 1) - max(lo, 0) + 1
        f = k if (lo >= 0 and hi <= w - 1) else recip(n)
        val = [fist(mul(float(sums[c]), f)) & 255 for c in range(3)]
        out.append((val[0] << 16) | (val[1] << 8) | val[2])
        if hi + 1 < w:
            for c in range(3):
                sums[c] += ch[c][hi + 1]
        if lo >= 0:
            for c in range(3):
                sums[c] -= ch[c][lo]
    return out


def main():
    cap = sys.argv[1]
    m = Mem(cap + '.mem')
    regs = [int(x, 16) for x in open(cap + '.regs').read().split()[:8]]
    buf, r, w, rows = regs[0], regs[3], regs[1], regs[2]
    extra = m.u32(regs[7] + 4)
    stride = w * 4 + extra
    recip = lambda n: float(np.frombuffer(m.b, np.float32, 1, 0x4b9218 + 4 * n)[0])
    fbaddr = m.u32(0x56ab9c)
    print('buffer %x (frame buffer %x) radius %d width %d rows %d stride %d' % (buf, fbaddr, r, w, rows, stride))
    after = np.frombuffer(open(cap + '.after', 'rb').read(), np.uint32).reshape(200, 320)
    before = np.frombuffer(m.b, np.uint32, 64000, fbaddr).reshape(200, 320)
    model = before.copy()
    if r > 0:
        for y in range(rows):
            row = list(np.frombuffer(m.b, np.uint32, w, buf + y * stride))
            model[y, :w] = blur_row([int(p) & 0xffffff for p in row], r, recip)
    print('pixels changed %d; model differs at %d (32-bit)' % ((after != before).sum(), (after != model).sum()))


if __name__ == '__main__':
    main()
