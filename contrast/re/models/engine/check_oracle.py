"""Compare engine3d.py with the original engine code (oracle.py) over many animation frames of one part.

usage: python3 check_oracle.py <part> <snapshot inside the part's loop> <3dm> <palette gif> <cpl or -> <sort mode>
                               [--frames a:b:step] [--save DIR]
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import engine3d as E
import oracle as O


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('part', type=int)
    ap.add_argument('snap')
    ap.add_argument('model')
    ap.add_argument('gif')
    ap.add_argument('cpl')
    ap.add_argument('mode', type=int)
    ap.add_argument('--frames', default='0:6000:250')
    ap.add_argument('--save', default='')
    ap.add_argument('--stop', action='store_true', help='stop at the first difference')
    a = ap.parse_args()
    orc = O.Oracle(a.snap, a.part)
    m = orc.mem0
    E.set_trig([struct.unpack_from('<i', m, 0x3ae0c + 4 * i)[0] for i in range(4096)],
               [struct.unpack_from('<i', m, 0x40e0c + 4 * i)[0] for i in range(4096)])
    # the palette the part loaded ([0x4c7e8], 8-bit components) is the one the materials were matched against
    pal = list(orc.mem(orc.rd32(0x4c7e8), 768))
    _, gpal, _ = E.load_gif(a.gif)
    if pal != list(gpal):
        print('note: the palette in memory differs from', a.gif)
    cpl = orc.mem(orc.rd32(0x4c7f4), 16384) if a.cpl != '-' else None
    if cpl is not None and a.cpl != 'mem':
        f = open(os.path.join(E.FILES, a.cpl), 'rb').read()
        print('cpl in memory == %s: %s' % (a.cpl, f == cpl))
    sc = E.load3dm(open(os.path.join(E.FILES, a.model), 'rb').read(), pal)
    lo, hi, st = (int(x) for x in a.frames.split(':'))
    tot = 0
    for fr in range(lo, hi, st):
        ref = orc.render(fr)
        out = bytearray(64000)
        lst = E.render_frame(sc, fr, out, cpl, a.mode)
        bad = [i for i in range(64000) if out[i] != ref[i]]
        tot += len(bad)
        print('frame %d: faces %d, covered %d, %d pixels differ%s' % (
            fr, len(lst), sum(1 for b in ref if b), len(bad),
            (' first at x %d y %d' % (bad[0] % 320, bad[0] // 320)) if bad else ''), flush=True)
        if a.save:
            from PIL import Image
            os.makedirs(a.save, exist_ok=True)
            im = Image.new('P', (320, 400))
            im.putdata(list(ref) + list(out))
            im.putpalette(pal)
            im.save(os.path.join(a.save, 'p%d_f%05d.png' % (a.part, fr)))
        if bad and a.stop:
            break
    print('total differing pixels', tot)


if __name__ == '__main__':
    main()
