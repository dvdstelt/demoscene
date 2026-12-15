"""Part 2 (0x127f0): the bump table, the perspective bump drawer (0x12f58, 0x13047) and the name overlay, as an exact
integer model.

usage (inside the toolbox, from contrast/re):
  python3 models/intro/bump.py tables           check the tables and buffers against runs/p2hooks/init2.npz
  python3 models/intro/bump.py frames [N]       redraw every frame logged in runs/p2hooks/state2.txt from its logged
                                                state and compare with runs/p2hooks/back2.bin (after bump and name)
  python3 models/intro/bump.py capture [A0]     the whole main loop from the refresh count alone (stage changes and
                                                name hides from the sync writes), compared with full.frames: pixels
                                                and DAC of every record (A0: the angle part 1 leaves, 13114)
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import trig, gif, binpal, fade_table, RUNS   # noqa: E402

M32 = (1 << 32) - 1
NAMES = ('oxbab', 'spiral', 'mon', 'clawz')


def lum_table(pal):
    """[0x4c858]: 256 dwords, R*R + G*G + B*B of bump2.gif's palette (8-bit components)"""
    p = pal.astype(np.int64)
    return (p * p).sum(1)


def tdiv(a, b):
    """idiv: quotient truncated toward zero (numpy arrays or ints)"""
    q = np.abs(a) // abs(b)
    return np.where((np.asarray(a) < 0) != (b < 0), -q, q)


def gen_bumptab(bump, pal):
    """[0x4c82c]: 256 x 256 words, byte 0 from the vertical, byte 1 from the horizontal height difference
    (0x12b0b .. 0x12c48)."""
    C, S = trig()
    lum = lum_table(pal)
    b = bump.ravel().astype(np.int64)
    p = np.arange(65536)
    h0 = lum[b[p]]
    h1 = lum[b[(p + 0x400) & 0xffff]]          # 4 rows down
    h2 = lum[b[(p + 4) & 0xffff]]              # 4 columns right
    y = p >> 8
    x = p & 0xff
    a1 = ((y + 1) * 0x40) & 0xfff              # the row's angle is stepped before its first pixel
    a2 = (x * 0x40) & 0xfff
    dy = tdiv(h0 - h1, 0x300)
    dx = tdiv(h0 - h2, 0x300)
    b0 = (((dy * (S[a1] * 2)) >> 15) + 0xb0) & 0xff
    b1 = (((dx * (S[a2] * 2)) >> 15) + 0xb0) & 0xff
    return b0 | (b1 << 8)


def params(A, Q, P, B1, B2):
    """0x12f58: the drawer's inputs from the per-refresh state."""
    C, S = trig()
    a = A & 0xfff
    kc = int(C[a]) * 11520                     # [0x4c780]
    ks = int(S[a]) * 11520                     # [0x4c7a8]
    b1 = B1 & 0xfff
    b2 = B2 & 0xfff
    lx = ((int(C[b1]) * 2 + int(C[b2]) * 2) << 5) + 0x400000     # [0x30114]
    ly = ((int(S[b1]) * 2 + int(S[b2]) * 2) << 5) + 0x600000     # [0x30118]
    return kc, ks, Q, P, lx, ly


def draw(back, tab, bump, light, cpal, kc, ks, yacc, xacc, lx, ly):
    """0x13047: 200 rows from the bottom up, x 32..287, two pixels per texel step."""
    zacc = 0x780000                            # [0x4c850]
    lrow = (ly >> 8) & 0xff00                  # [0x4c83c]
    pair = np.arange(128, dtype=np.int64)
    bump = bump.ravel()
    light = light.ravel()
    cpal = cpal.ravel()
    for k in range(200):
        z = zacc >> 16
        t = int(kc / z)
        xstep = t >> 6
        xs = xacc - t
        yacc_old = yacc
        yacc += int(t / z)
        u = int(ks / z)
        ystep = u >> 6
        ys = yacc_old - u
        xacc -= int(u / z)
        lw0 = (lrow + (lx >> 16)) & 0xffff     # [0x30150]
        acc = ((xs & M32) << 16) & M32 | (((ys & M32) >> 8) & 0xffff)
        al = ((xs & M32) >> 16) & 0xff
        imm = ((xstep & M32) << 16) & M32 | (((ystep & M32) >> 8) & 0xffff)
        i8 = ((xstep & M32) >> 16) & 0xff
        w = ((al << 32) | acc) + pair * ((i8 << 32) | imm)
        w &= (1 << 40) - 1
        p = (((w >> 8) & 0xff) << 8) | ((w >> 32) & 0xff)
        lw = (lw0 + 2 * pair) & 0xffff
        e = (lw + tab[p]) & 0xffff
        l1 = light[e].astype(np.int64)
        l2 = light[(e + 1) & 0xffff].astype(np.int64)
        ti = bump[p].astype(np.int64)
        y = 199 - k
        back[y, 286 - 2 * pair] = cpal[(l1 << 8) | ti]
        back[y, 287 - 2 * pair] = cpal[(l2 << 8) | ti]
        lrow += 0x100
        zacc -= 0x7530


def overlay(back, names, stage, shown):
    """0x12dbf .. 0x12e8a"""
    if not shown:
        back[168:200, 288:320] = 0
        return
    if stage == 4:
        return
    nm = names[stage] if stage in (0, 1, 2) else names[3]  # oxbab, spiral, mon, else clawz
    reg = back[168:200, 160:320]
    reg[nm != 0] = nm[nm != 0]


def load_state(path):
    cols = ('frame', 'refresh', 'counter', 'stage', 'shown', 'A', 'Q', 'P', 'B1', 'B2', 'order', 'row', 'sync')
    return [dict(zip(cols, map(int, line.split()))) for line in open(path)]


def cpalcred():
    return np.fromfile(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'unpacked', 'files',
                                    'cpalcred.bin'), np.uint8)


def schedule(ticks_path):
    """From a .ticks file: the first record of the main loop (the record after the reset that ends the wait for sync
    15) and the iterations where the stage advances (their sync check resets the counter after the record is taken, so
    the next record shows the counter at 1)."""
    from sheet import read_ticks
    t = read_ticks(ticks_path)
    recs = sorted(k for k, v in t.items() if v.part == 2)
    resets = [k for k in recs if k - 1 in t and t[k].frames < t[k - 1].frames]
    return resets[0], [k - 1 for k in resets[1:]], recs[-1]


def schedule_from_state(path):
    """The same from the hooked run's state log (runs/p2hooks/state2.txt), with the iterations that hide the name
    (sync 3 -> 0): the stage and the flag a line shows are those after the previous iteration's sync check."""
    st = load_state(path)
    changes = [st[i]['frame'] for i in range(len(st) - 1) if st[i + 1]['stage'] > st[i]['stage']]
    hides = [st[i]['frame'] for i in range(len(st) - 1) if st[i]['shown'] and not st[i + 1]['shown']]
    return st[0]['frame'], changes, hides, st[-1]['frame']


def model_records(first, changes, hides, last, A0, Q0=0x800000, P0=0x800000):
    """Yields (record, pixels, DAC 6-bit) for the records from first to last: part 2's main loop from the refresh
    count alone. A0, Q0, P0: the angle and the two accumulators part 1 leaves ([0x4c784], [0x3008c], [0x30090])."""
    bump, pal = gif('bump2.gif')
    light, _ = gif('bumpecla.gif')
    tab = gen_bumptab(bump, pal)
    cp = cpalcred()
    names = [gif(x + '.gif')[0] for x in NAMES]
    p3, p4, p5 = (binpal('bump%d.bin' % i) for i in (3, 4, 5))
    fades = {-1: fade_table(None, pal), 1: fade_table(pal, p3), 2: fade_table(p3, p4), 3: fade_table(p4, p5),
             4: fade_table(p5, None)}
    A, Q, P, B1, B2 = A0, Q0, P0, 0, 0
    stage, shown, counter = -1, 0, 0
    back = np.zeros((200, 320), np.uint8)
    dacv = np.zeros((256, 3), np.uint8)
    for k in range(first, last + 1):
        counter += 1
        dacv[0] = 0
        if stage in (-1, 1, 2, 3) and counter < 64:
            dacv = (fades[stage][counter] >> 2).astype(np.uint8)
        elif stage == 4 and counter < 253:
            dacv = (fades[4][counter >> 2] >> 2).astype(np.uint8)
        yield k, back.copy(), dacv.copy()             # copied to the screen before record k's first line
        kc, ks, q, p, lx, ly = params(A, Q, P, B1, B2)
        draw(back, tab, bump, light, cp, kc, ks, q, p, lx, ly)
        if k in changes:                               # sync 2 -> 0: next stage and name
            counter = 0
            shown = 1
            stage += 1
        if k in hides:
            shown = 0
        overlay(back, names, stage, shown)
        A += 3
        Q += 0x8000
        P += 0x4000
        B1 += 14
        B2 += 18


def check_capture(frames_path, ticks_path, A0):
    from sheet import open_frames, indexed
    raw, n = open_frames(frames_path)
    first, changes, last = schedule(ticks_path)
    f2, changes2, hides, last2 = schedule_from_state(os.path.join(RUNS, 'p2hooks', 'state2.txt'))
    print('main loop from record %d, stage changes in iterations %s, last record %d' % (first, changes, last))
    print('state log: from %d, changes %s, name hidden in iterations %s, last %d' % (f2, changes2, hides, last2))
    assert (first, changes, last) == (f2, changes2, last2)
    bad_px = bad_dac = total = 0
    for k, px, dv in model_records(first, changes, hides, last, A0):
        gpx, gdac = indexed(raw, k)
        total += 1
        if (gpx != px).any():
            bad_px += 1
            if bad_px <= 5:
                ys, xs = np.nonzero(gpx != px)
                print('record %d: %d pixels differ (rows %d..%d, cols %d..%d)' % (
                    k, (gpx != px).sum(), ys.min(), ys.max(), xs.min(), xs.max()))
        if (gdac != dv).any():
            bad_dac += 1
            if bad_dac <= 5:
                print('record %d: %d DAC entries differ' % (k, (gdac != dv).any(1).sum()))
    print('records %d..%d: pixels exact in %d of %d, DAC exact in %d of %d' % (
        first, last, total - bad_px, total, total - bad_dac, total))


def check_tables():
    d = np.load(os.path.join(RUNS, 'p2hooks', 'init2.npz'))
    bump, pal = gif('bump2.gif')
    light, _ = gif('bumpecla.gif')
    print('bump2 pixels equal:', (d['bump'].reshape(256, 256) == bump).all(),
          'bumpecla equal:', (d['light'].reshape(256, 256) == light).all())
    print('luminance table equal:', (d['lum'].view(np.uint32) == lum_table(pal)).all())
    t = gen_bumptab(bump, pal)
    print('bump table: %d of 65536 words differ' % (d['bumptab'].view(np.uint16) != t).sum())
    cp = np.fromfile(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'unpacked', 'files',
                                  'cpalcred.bin'), np.uint8)
    print('cpalcred equal:', (d['cpal'] == cp).all())
    for n in NAMES:
        print('name %s equal:' % n, (d['name_' + n].reshape(32, 160) == gif(n + '.gif')[0]).all())
    p3, p4, p5 = (binpal('bump%d.bin' % i) for i in (3, 4, 5))
    print('palettes equal:', (d['pal_bump2'].reshape(256, 3) == pal).all(), (d['pal_bump3'].reshape(256, 3) == p3).all(),
          (d['pal_bump4'].reshape(256, 3) == p4).all(), (d['pal_bump5'].reshape(256, 3) == p5).all())
    for n, f in (('in', fade_table(None, pal)), ('2to3', fade_table(pal, p3)), ('3to4', fade_table(p3, p4)),
                 ('4to5', fade_table(p4, p5)), ('out', fade_table(p5, None))):
        print('fade %s equal:' % n, (d['fade_' + n].reshape(64, 256, 3) == f).all())


def check_frames(limit=None):
    st = load_state(os.path.join(RUNS, 'p2hooks', 'state2.txt'))
    raw = np.memmap(os.path.join(RUNS, 'p2hooks', 'back2.bin'), np.uint8, 'r')
    n = min(len(st) - 1, len(raw) // 64000)   # the overlay uses the stage and flag after the frame's sync check,
    if limit:                                   # which the next frame's line shows
        n = min(n, limit)
    bump, pal = gif('bump2.gif')
    light, _ = gif('bumpecla.gif')
    tab = gen_bumptab(bump, pal)
    cp = cpalcred()
    names = [gif(x + '.gif')[0] for x in NAMES]
    bad = 0
    for i in range(n):
        s = st[i]
        got = np.asarray(raw[i * 64000:(i + 1) * 64000]).reshape(200, 320)
        back = (np.asarray(raw[(i - 1) * 64000:i * 64000]).reshape(200, 320).copy() if i else
                np.zeros((200, 320), np.uint8))
        kc, ks, q, p, lx, ly = params(s['A'], s['Q'], s['P'], s['B1'], s['B2'])
        draw(back, tab, bump, light, cp, kc, ks, q, p, lx, ly)
        overlay(back, names, st[i + 1]['stage'], st[i + 1]['shown'])
        diff = (back != got).sum()
        if diff:
            bad += 1
            if bad <= 10:
                ys, xs = np.nonzero(back != got)
                print('frame %d (refresh %d, stage %d): %d pixels differ, rows %d..%d cols %d..%d' % (
                    i, s['frame'], s['stage'], diff, ys.min(), ys.max(), xs.min(), xs.max()))
    print('%d of %d frames bit-exact' % (n - bad, n))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'tables'
    if cmd == 'tables':
        check_tables()
    elif cmd == 'frames':
        check_frames(int(sys.argv[2]) if len(sys.argv) > 2 else None)
    elif cmd == 'capture':
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
        base = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'full')
        check_capture(base + '.frames', base + '.ticks', int(sys.argv[2]) if len(sys.argv) > 2 else 13114)
