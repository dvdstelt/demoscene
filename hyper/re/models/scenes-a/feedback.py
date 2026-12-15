"""Model of piikit2's feedback blit (B at 0x45dc40 drawn by 0x425738 / span 0x436c15), checked against a dump made
with hooks_feedback.py. In x < 160, y < 100: texel steps du = trunc(319.5 * 65536 / 160), dv = trunc(199.5 * 65536 / 100)
(the source extent is width - 0.5 by height - 0.5), sx(x) = (x * du) >> 16, sy(y) = (y * dv) >> 16; the pixel is
skipped when src[sy][sx(x)] is 0, else every channel gets + ((c * 32) >> 6), saturating, where c is the channel of
the NEXT texel src[sy][sx(x + 1)] (the span loop reads the colour after stepping). Nothing else changes.

usage: python3 feedback.py runs/piikit_fb.feedback.pkl"""
import pickle, sys

import numpy as np


def model(before, src):
    out = before.astype(np.int32).copy()
    du, dv = int(319.5 * 65536 / 160), int(199.5 * 65536 / 100)
    sx = (np.arange(161) * du) >> 16                      # 0 .. 319
    sy = (np.arange(100) * dv) >> 16
    rows = src[sy].astype(np.int32)                       # 100 x 320 x 4
    test = rows[:, sx[:160]]
    col = rows[:, sx[1:161]]
    keep = (test[..., 0] | test[..., 1] | test[..., 2] | test[..., 3]) != 0
    add = (col[..., :3] * 32) >> 6
    q = out[0:100, 0:160, :3]
    q[keep] = np.minimum(255, q[keep] + add[keep])
    return out.astype(np.uint8)


def main():
    recs = pickle.load(open(sys.argv[1], 'rb'))
    for r in recs:
        b = np.frombuffer(r['before'], np.uint8).reshape(200, 320, 4)
        s = np.frombuffer(r['src'], np.uint8).reshape(200, 320, 4)
        a = np.frombuffer(r['after'], np.uint8).reshape(200, 320, 4)
        m = model(b, s)
        diff = np.abs(m[..., :3].astype(int) - a[..., :3].astype(int))
        print(f"frame {r['frame']}: pixels that differ {int((diff.max(axis=2) > 0).sum())}, largest difference {int(diff.max())}, "
              f"changed by the blit {int((np.abs(a.astype(int) - b.astype(int)).max(axis=2) > 0).sum())}")


if __name__ == '__main__':
    main()
