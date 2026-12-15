"""Compare engine3d.py renders with the reference capture (full.frames): each captured screen of a 3D part is
matched against the model's render of animation frames near it (the part shows a buffer drawn one loop earlier).

usage: python3 check_capture.py <3dm> <gif> <cpl, - or mem:SNAPSHOT> <sort mode> <first refresh> <last refresh> <first anim frame>
       [--step N] [--win W] [--distort]
For each refresh k in the range, the model renders anim frames (k - first + anim0 - W .. + W, W = 3) and reports
the best match (pixels equal), so the mapping refresh -> animation frame is found at the same time.
--distort (parts 3 and 5 at the end): the rendered frame goes through engine3d.distort with p0 = 2F & 255,
p1 = F & 255 (notes-scenes.md section 4) and the amplitude 0..63 that matches best.
"""
import math
import os
import pickle
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import engine3d as E
from sheet import open_frames, indexed


def main():
    a = sys.argv[1:]
    model, gif, cplname, mode, k0, k1, anim0 = a[0], a[1], a[2], int(a[3]), int(a[4]), int(a[5]), int(a[6])
    W = int(a[a.index("--win") + 1]) if "--win" in a else 3
    step = int(a[a.index('--step') + 1]) if '--step' in a else 1
    import unicorn  # noqa
    m = pickle.load(open(os.path.join(HERE, '..', '..', 'snaps', 'f3398.snap'), 'rb'))['mem']
    E.set_trig([struct.unpack_from('<i', m, 0x3ae0c + 4 * i)[0] for i in range(4096)],
               [struct.unpack_from('<i', m, 0x40e0c + 4 * i)[0] for i in range(4096)])
    _, pal, _ = E.load_gif(gif)
    if cplname.startswith('mem:'):            # the table and the memory after it, from a snapshot of the part
        sm = pickle.load(open(cplname[4:], 'rb'))['mem']
        p = struct.unpack_from('<I', sm, 0x4c7f4)[0]
        cpl = bytes(sm[p:p + 65536])
    else:
        cpl = open(os.path.join(E.FILES, cplname), 'rb').read() if cplname != '-' else None
    sc = E.load3dm(open(os.path.join(E.FILES, model), 'rb').read(), pal)
    raw, n = open_frames(os.path.join(HERE, '..', '..', 'full.frames'))
    dist = '--distort' in a
    A = bytes(100 - abs(i - 100) for i in range(200))
    B = [160 - abs(i - 160) for i in range(320)]
    S = [int(math.sin(k * 3.141592654 * 0.00390625 * 2) * 256) for k in range(1024)]
    cache = {}
    for k in range(k0, min(k1, n), step):
        px, _ = indexed(raw, k)
        cap = px.tobytes()
        best = None
        c = k - k0 + anim0
        for f in range(max(0, c - W), c + W + 1):
            if f not in cache:
                out = bytearray(64000)
                E.render_frame(sc, f, out, cpl, mode)
                cache[f] = bytes(out)
            amps = range(64) if dist else [None]
            for amp in amps:
                img = cache[f]
                if amp is not None:
                    out = bytearray(64000)
                    E.distort(img, out, (2 * f) & 255, f & 255, amp, A, B, S)
                    img = out
                eq = sum(1 for i in range(64000) if img[i] == cap[i])
                if best is None or eq > best[1]:
                    best = (f, eq, amp)
                if eq == 64000:
                    break
            if best[1] == 64000:
                break
        print('refresh %d: best anim frame %d%s, %d of 64000 pixels equal' % (
            k, best[0], '' if best[2] is None else ' amp %d' % best[2], best[1]), flush=True)


if __name__ == '__main__':
    main()
