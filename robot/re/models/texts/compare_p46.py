"""Run the part 4 / part 6 model from its snapshot with the draw schedule and callback states of a run_texts.py
probe log and compare every record of the part with the capture full.frames (indices and DAC).

usage: compare_p46.py p4|p6 PROBE
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
RE = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, RE)
import snap  # noqa: E402
import p4_model  # noqa: E402
from sheet import open_frames  # noqa: E402

ADDR = {'p4': dict(cb='6193d', warp='6185f', cs='618b5', ce='618fc'),
        'p6': dict(cb='6ac37', warp='6ab3e', cs='6ab94', ce='6abdb')}


def parse(path, part):
    A = ADDR[part]
    draws, cs, ce, cbs = [], [], [], []
    for l in open(path):
        f = l.split()
        if f[0] != 'P':
            continue
        a, fr, line = f[1], int(f[2]), float(f[3])
        vals = {k: int(v, 16) for k, v in (x.split('=') for x in f[4:])}
        if a == A['warp']:
            draws.append((fr, line, vals))
        elif a == A['cs']:
            cs.append((fr, line))
        elif a == A['ce']:
            ce.append((fr, line))
        elif a == A['cb']:
            cbs.append((fr, line, vals))
    return draws, cs, ce, cbs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('part')
    ap.add_argument('probe')
    a = ap.parse_args()
    P = p4_model.PARTS[a.part]
    draws, cs, ce, cbs = parse(a.probe, a.part)
    s = snap.load(P['snap'])
    part = p4_model.Part(s['mem'], a.part)
    raw, W, H, rec, hdr, n = open_frames(os.path.join(RE, 'full.frames'))

    def record(k):
        o = hdr + k * rec
        pal = np.frombuffer(bytes(raw[o + 8:o + 776]), np.uint8)
        idx = np.asarray(raw[o + 776:o + 776 + W * H]).reshape(H, W)[:200, :320]
        return idx, pal

    tf, bf = (P['textfade'], P['bgfade'])
    tkey, bkey = '[%x]' % tf, '[%x]' % bf
    pics = []                                  # (refresh the copy ended in, image)
    dacs = []                                  # (refresh of the DAC write, dac)
    for j, (fr, line, v) in enumerate(draws):
        flag = None
        if P['flag'] is not None:
            flag = (v['[60d04]'] >> 8) & 0xff
        img, dac = part.draw(v['ebx'], v[bkey], v[tkey], flag)
        pics.append((ce[j][0], img))
        dacs.append((fr, dac))
    first = pics[0][0]
    last = draws[-1][0]
    ok_i = ok_p = tot = 0
    bad = []
    pi = di = -1
    for k in range(first, last + 1):
        while pi + 1 < len(pics) and pics[pi + 1][0] <= k:
            pi += 1
        while di + 1 < len(dacs) and dacs[di + 1][0] <= k:
            di += 1
        idx, pal = record(k)
        ei = np.array_equal(idx, pics[pi][1])
        ep = np.array_equal(pal, dacs[di][1])
        tot += 1
        ok_i += ei
        ok_p += ep
        if not (ei and ep):
            bad.append((k, int((idx != pics[pi][1]).sum()), int((pal != dacs[di][1]).sum())))
    print('%s: records %d..%d: %d draws; indices equal in %d of %d records, DAC equal in %d of %d' % (
        a.part, first, last, len(draws), ok_i, tot, ok_p, tot))
    if bad:
        print('first differences (record, pixels, dac bytes):', bad[:20])
    print('lines:', part.lines)


if __name__ == '__main__':
    main()
