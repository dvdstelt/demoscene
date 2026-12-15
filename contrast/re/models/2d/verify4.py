"""Check the part 4 model (part4.py) against a run of the scope's run_contrast.py copy with --grab records
(models/2d/README.md): the ball table, the fond7 / fond3 pixel lists, the ball angles of every frame, the drawn
frames of A (every 8th counter), the buffers of B and C (every 16th counter) with their index k, and the VGA
records of the run (.frames / .ticks): which rows of each record match the model's screen.

usage: python3 verify4.py runs/p4
"""
import bisect
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import gif     # noqa: E402
import grabs   # noqa: E402
import part4   # noqa: E402


def lists(run, tag, order):
    cnt = np.frombuffer(grabs.read(run + '.cnt' + tag, 0x200)[0][2], '<u2')
    st = np.frombuffer(grabs.read(run + '.start' + tag, 0x200)[0][2], '<u2')
    ls = np.frombuffer(grabs.read(run + '.list' + tag, 0x1f400)[0][2], '<u2')
    o = order.ravel()
    mc = np.bincount(o, minlength=256)
    ms = (np.concatenate([[0], np.cumsum(mc)[:-1]]) & 0xffff).astype(np.uint16)
    ml = np.argsort(o, kind='stable').astype(np.uint16)
    return bool((cnt == mc).all() and (st == ms).all() and (ls == ml).all())


def main():
    run = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'runs', 'p4')
    _, _, fond7, _ = gif.load('fond7')
    _, _, fond3, _ = gif.load('fond3')
    _, _, final, _ = gif.load('final')
    f = grabs.read(run + '.field', 0x2400)[0][2]
    print('ball table: %d bytes differ' % int((np.frombuffer(f, np.uint8).reshape(96, 96) != part4.FIELD).sum()))
    print('fond7 lists exact:', lists(run, '7', fond7))
    print('fond3 lists exact:', lists(run, '3', fond3))

    init = part4.bob_params()
    bobs = grabs.read(run + '.bobs', 0x140)
    bad = 0
    for fr, c, b in bobs:
        v = [struct.unpack_from('<8i', b, 32 * i) for i in range(10)]
        want = [[init[i][j] + (c - 1) * init[i][j + 2] for j in (0, 1, 4, 5)] for i in range(10)]
        if [[v[i][j] for j in (0, 1, 4, 5)] for i in range(10)] != want:
            bad += 1
    cs = [c for _, c, _ in bobs]
    print('A: %d frames, counters %d..%d (%d distinct), angles = initial + (counter - 1) steps: %d mismatches' % (
        len(bobs), cs[0], cs[-1], len(set(cs)), bad))
    buf = grabs.read(run + '.bufa', 0xfa00)
    nd = sum(int((np.frombuffer(b, np.uint8).reshape(200, 320) != part4.bob_frame(c - 1)).any()) for _, c, b in buf)
    print('A: %d drawn frames (every 8th counter), %d differ from the model' % (len(buf), nd))

    for tag, phase in (('b', 'B'), ('c', 'C')):
        kk = grabs.read(run + '.k' + tag, 4)
        ks = [(c, struct.unpack('<i', k)[0]) for _, c, k in kk]
        rel = sorted(set(k - c for c, k in ks if phase == 'B' or c > 551))
        print('%s: %d frames, counters %d..%d, k - counter: %s' % (phase, len(ks), ks[0][0], ks[-1][0], rel[:8]))
        buf = grabs.read(run + '.buf' + tag, 0xfa00)
        kf = [fr for fr, _, _ in kk]
        nd = 0
        for fr, c, b in buf:
            k = struct.unpack('<i', kk[bisect.bisect_right(kf, fr) - 1][2])[0]
            if phase == 'B':
                m = np.where(fond7 < k, final, 0)
            else:
                m = np.where(fond3 >= k, final, 0)
            nd += int((np.frombuffer(b, np.uint8).reshape(200, 320) != m).any())
        print('%s: %d buffers (every 16th counter, before the frame\'s draw), %d differ from the model' % (
            phase, len(buf), nd))

    # VGA records of loop A
    from sheet import open_frames, indexed, read_ticks
    if not os.path.exists(run + '.frames'):
        return
    raw, n = open_frames(run + '.frames')
    ticks = read_ticks(run + '.ticks')
    f0 = min(ticks)
    fa, fb = bobs[0][0], bobs[-1][0]                   # the refreshes of loop A
    recs = [k for k in sorted(ticks) if fa + 2 <= k <= fb and k - f0 < n]
    full = part = 0
    tears = []
    dacbad = 0
    for k in recs[10::7]:
        c = ticks[k].frames
        px, pal = indexed(raw, k - f0)
        cur = part4.bob_vga(c)
        prev = part4.bob_vga(c - 1)
        rows_cur = (px == cur).all(1)
        rows_prev = (px == prev).all(1)
        if rows_cur.all():
            full += 1
        else:
            t = int(np.argmin(rows_cur))
            tears.append(t)
            if rows_cur[:t].all() and rows_prev[t + 1:].all():
                part += 1
        if (part4.bob_dac(c) != pal).any():
            dacbad += 1
    print('A: %d VGA records checked: %d whole frames, %d torn (new rows above, previous frame below; tear rows %s), '
          'DAC mismatches %d' % (len(recs[10::7]), full, part, sorted(set(tears))[:10], dacbad))


if __name__ == '__main__':
    main()
