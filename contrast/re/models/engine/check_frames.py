"""Render the engine's frames with engine3d.py and compare them with the back buffer the original drew.

The dump comes from run_engine.py --dump-at <before>,<after>: records of the back buffer just before the part's
engine calls (after the clear) and just after the draw routine 0x14164 returns. The model draws the same animation
frame ([0x62a58]) onto the 'before' buffer and must give the 'after' buffer.

usage: python3 check_frames.py <dump> <3dm> <palette gif> <cpl> <sort mode> [--snap S] [--save DIR] [--every N]
"""
import argparse
import os
import pickle
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import engine3d as E

REC = 16 + 64000


def records(path, extra):
    d = open(path, 'rb').read()
    n = REC + extra
    for o in range(0, len(d) - n + 1, n):
        fr, addr, cnt, anim = struct.unpack_from('<IIii', d, o)
        yield fr, addr, cnt, anim, d[o + 16:o + 16 + 64000], d[o + REC:o + n]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('dump')
    ap.add_argument('model')
    ap.add_argument('gif')
    ap.add_argument('cpl')
    ap.add_argument('mode', type=int)
    ap.add_argument('--snap', default=os.path.join(HERE, '..', '..', 'snaps', 'f3398.snap'))
    ap.add_argument('--extra', type=int, default=0x0e + 0x70)
    ap.add_argument('--before', default='')
    ap.add_argument('--after', default='')
    ap.add_argument('--save', default='')
    ap.add_argument('--every', type=int, default=1)
    a = ap.parse_args()
    import unicorn  # noqa: F401  (the snapshot pickles unicorn objects)
    m = pickle.load(open(a.snap, 'rb'))['mem']
    E.set_trig([struct.unpack_from('<i', m, 0x3ae0c + 4 * i)[0] for i in range(4096)],
               [struct.unpack_from('<i', m, 0x40e0c + 4 * i)[0] for i in range(4096)])
    _, pal, _ = E.load_gif(a.gif)
    cpl = open(os.path.join(E.FILES, a.cpl), 'rb').read() if a.cpl != '-' else None
    sc = E.load3dm(open(os.path.join(E.FILES, a.model), 'rb').read(), pal)
    recs = list(records(a.dump, a.extra))
    before = int(a.before, 16) if a.before else recs[0][1]
    after = int(a.after, 16) if a.after else recs[1][1]
    prev = None
    k = 0
    tot_bad = 0
    for fr, addr, cnt, anim, buf, extra in recs:
        if addr == before:
            prev = (fr, anim, buf, extra)
            continue
        if addr != after or prev is None:
            continue
        k += 1
        if (k - 1) % a.every:
            continue
        out = bytearray(prev[2])
        lst = E.render_frame(sc, prev[1], out, cpl, a.mode)
        bad = sum(1 for i in range(64000) if out[i] != buf[i])
        tot_bad += bad
        print('refresh %d anim %d faces %d: %d pixels differ' % (prev[0], prev[1], len(lst), bad), flush=True)
        if a.save and bad:
            from PIL import Image
            os.makedirs(a.save, exist_ok=True)
            im = Image.new('L', (320, 600))
            im.putdata(list(out) + list(buf) + [255 if out[i] != buf[i] else 0 for i in range(64000)])
            im.save(os.path.join(a.save, 'diff%d.png' % prev[0]))
    print('total differing pixels', tot_bad)


if __name__ == '__main__':
    main()
