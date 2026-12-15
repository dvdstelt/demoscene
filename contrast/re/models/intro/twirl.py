"""Part 1 (0x11720): the twirl table, the four drawers (0x11fb7, 0x12141, 0x122cd, 0x12459 = 0x1261e), the logo
overlay and the per-refresh stepping, as an exact integer model.

usage (inside the toolbox, from contrast/re):
  python3 models/intro/twirl.py tables          check the table and the buffers against runs/p1hooks/init1.npz
  python3 models/intro/twirl.py frames [N]      redraw every frame logged in runs/p1hooks/state1.txt from its logged
                                                state and compare with runs/p1hooks/back1.bin (the back buffer after
                                                the draw and the logo)
  python3 models/intro/twirl.py capture [BASE]  the whole main loop modelled from the refresh count alone (stage
                                                changes taken from the counter resets in BASE.ticks, default full):
                                                every record's pixels and DAC compared with BASE.frames
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import trig, gif, binpal, fade_table, RUNS   # noqa: E402

M32 = (1 << 32) - 1

# per-stage steps, read from the image at run time by the remake: 6-byte entries at 0x3009c + 6 s:
# int16 dA (added to the angle [0x4c784]), uint16 dU (added to [0x30094]), uint16 dV (subtracted from [0x30096])
STEP_TABLE = 0x3009c
# logo size per stage (stage clamped to 8): uint16 width, uint16 height at 0x300d8 + 4 s
LOGO_TABLE = 0x300d8
# the drawer per stage (0x11d95 .. 0x11de9)
DRAWER = {0: 'plain', 1: 'addcnt', 2: 'noy', 3: 'addcnt', 4: 'plain', 5: 'add_nox', 6: 'addcnt', 7: 'noy',
          8: 'plain', 9: 'plain'}


def image_tables():
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    import rep
    steps = [(rep.rd16(STEP_TABLE + 6 * s) - ((rep.rd16(STEP_TABLE + 6 * s) & 0x8000) << 1), rep.rd16(STEP_TABLE + 6 * s + 2),
              rep.rd16(STEP_TABLE + 6 * s + 4)) for s in range(10)]
    logo = [(rep.rd16(LOGO_TABLE + 4 * s), rep.rd16(LOGO_TABLE + 4 * s + 2)) for s in range(9)]
    return steps, logo


def gen_table():
    """The 256 x 256 word table [0x4c7a0] (0x11864 .. 0x11907). Texels no (r, a) reaches stay 0 (the arena is fresh
    memory in the emulator)."""
    C, S = trig()
    t = np.zeros(65536, np.int64)
    a = np.arange(4096)
    for r in range(180):
        q = 4000 // (r + 10)
        x = ((C * 2 * r) >> 16) + 128
        y = ((S * 2 * r) >> 16) + 128
        ok = (x >= 0) & (x <= 255) & (y >= 0) & (y <= 255)
        w = ((q << 8) + ((((q >> 1) & 0xff) + (a >> 4)) & 0xff)) & 0xffff
        idx = (y * 256 + x)[ok]
        t[idx] = w[ok]                    # numpy keeps the last write for repeated indices: largest a wins, as in
    return t                              # the loop (a runs inside r, so the largest r wins first)


def params(A, U, V):
    """0x11cd9 .. 0x11d90: the draw parameters from the angle A and the offsets U, V (16-bit)."""
    C, S = trig()
    kc = int(C[A & 0xfff]) << 9
    ks = int(S[A & 0xfff]) << 9
    kc = int(kc / 325)                    # idiv: truncation toward zero
    ks = int(ks / 325)
    off = (V & 0xff00) | ((U >> 8) & 0xff)
    xacc = 0x800000 + 100 * ks            # [0x4c798]
    yacc = 0x800000 - 100 * kc            # [0x4c79c]
    return kc, ks, off, xacc, yacc


def draw(back, table, tex, stage, kc, ks, off, xacc, yacc):
    """One frame of the twirl into back (200 x 320 uint8): x 32..287, every computed row written to two screen rows."""
    kind = DRAWER[stage]
    stx = 0 if kind == 'add_nox' else kc   # per-pixel X step (16.16)
    sty = 0 if kind == 'noy' else ks       # per-pixel Y step (16.16, used as 8.8)
    step = (((stx << 16) & M32) | ((sty >> 8) & 0xffff)) & M32
    d = (((stx >> 16) & 0xff) << 32) | step          # al:ecx as one 40-bit accumulator, adc carries into al
    j = np.arange(256, dtype=np.int64)
    for k in range(100):
        ys = (yacc - (ks << 7)) & M32
        xs = (xacc - (kc << 7)) & M32
        xacc -= 2 * ks
        yacc += 2 * kc
        w0 = (((xs >> 16) & 0xff) << 32) | (((xs << 16) & M32) | ((ys >> 8) & 0xffff))
        w = (w0 + j * d) & ((1 << 40) - 1)
        p = (((w >> 8) & 0xff) << 8) | (w >> 32)       # bh = ch (Y integer), bl = al (X integer)
        if kind in ('plain', 'noy'):
            idx = (table[p] + off) & 0xffff
        else:
            idx = (p + table[p] + off) & 0xffff
            if kind == 'addcnt':
                idx = (idx + (((j + 1) & 0xff) << 8)) & 0xffff
        px = tex[idx]
        back[199 - 2 * k, 287 - j] = px
        back[198 - 2 * k, 287 - j] = px


def overlay(back, logo, stage, logo_sizes):
    """0x11dee .. 0x11ee3: the logo (index 0 transparent) at (0, 57), or at stage 9 the side columns cleared."""
    if stage >= 9:
        back[:, :32] = 0
        back[:, 288:] = 0
        return
    w, h = logo_sizes[min(stage, 8)]
    if h <= 0:
        return
    reg = back[57:57 + h, :w]
    lg = logo[:h, :w]
    reg[lg != 0] = lg[lg != 0]


def load_state(path):
    cols = ('frame', 'refresh', 'counter', 'stage', 'A', 'U', 'V', 'kc', 'ks', 'off', 'xacc', 'yacc', 'order', 'row',
            'sync')
    rows = [list(map(int, line.split())) for line in open(path)]
    return [dict(zip(cols, r)) for r in rows]


def check_tables():
    d = np.load(os.path.join(RUNS, 'p1hooks', 'init1.npz'))
    t = gen_table()
    got = d['table'].view(np.uint16).astype(np.int64)
    print('twirl table: %d of 65536 words differ' % (t != got).sum(), '; texels not reached:', (t == 0).sum())
    logo, _ = gif('oxygene.gif')
    tex, texpal = gif('textdeb5.gif')
    print('logo pixels equal:', (d['logo'].reshape(86, 320) == logo).all(),
          'mask = 0xff where logo == 0:', (d['mask'] == np.where(logo.ravel() == 0, 255, 0)).all())
    print('texture equal:', (d['tex'].reshape(256, 256) == tex).all(),
          'its palette equal:', (d['pal_textdeb5'].reshape(256, 3) == texpal).all())
    for n in ('textdeb', 'textdeb2', 'textdeb3', 'textdeb4', 'textdeb6', 'textdeb7'):
        p = binpal(n + '.bin')
        ok1 = (d['pal_' + n].reshape(256, 3) == p).all()
        ok2 = (d['fade_' + n].reshape(64, 256, 3) == fade_table(None, p)).all()
        print('%s: palette equal %s, fade table equal %s' % (n, ok1, ok2))
    print('textdeb5 fade equal:', (d['fade_textdeb5'].reshape(64, 256, 3) == fade_table(None, texpal)).all())


def check_frames(limit=None):
    st = load_state(os.path.join(RUNS, 'p1hooks', 'state1.txt'))
    raw = np.memmap(os.path.join(RUNS, 'p1hooks', 'back1.bin'), np.uint8, 'r')
    n = min(len(st), len(raw) // 64000)
    if limit:
        n = min(n, limit)
    table = gen_table()
    tex = gif('textdeb5.gif')[0].ravel()
    logo = gif('oxygene.gif')[0]
    _, sizes = image_tables()
    bad = 0
    for i in range(n):
        s = st[i]
        got = np.asarray(raw[i * 64000:(i + 1) * 64000]).reshape(200, 320)
        kc, ks, off, xacc, yacc = params(s['A'], s['U'], s['V'])
        # the model draws over the previous frame like the original (the init clears the buffer)
        back = (np.asarray(raw[(i - 1) * 64000:i * 64000]).reshape(200, 320).copy() if i else
                np.zeros((200, 320), np.uint8))
        draw(back, table, tex, s['stage'], kc, ks, off, xacc, yacc)
        overlay(back, logo, s['stage'], sizes)
        diff = (back != got).sum()
        if diff:
            bad += 1
            if bad <= 10:
                print('frame %d (refresh %d, stage %d): %d pixels differ' % (i, s['frame'], s['stage'], diff))
    print('%d of %d frames bit-exact' % (n - bad, n))


# palette per stage (0x11b60 .. 0x11ccf): the fade table of this file; stage 9 runs textdeb6's fade backwards
STAGE_PAL = {0: 'textdeb.bin', 1: 'textdeb2.bin', 2: 'textdeb6.bin', 3: 'textdeb4.bin', 4: 'textdeb5.gif',
             5: 'textdeb3.bin', 6: 'textdeb7.bin', 7: 'textdeb.bin', 8: 'textdeb6.bin', 9: 'textdeb6.bin'}


def stage_palette(name):
    return gif(name)[1] if name.endswith('.gif') else binpal(name)


def schedule(ticks_path):
    """From a .ticks file: the first record of the main loop (the counter is 1 at the first draw) and the records
    where the stage advances (the counter [0x44e20] is reset to 0 in that frame)."""
    from sheet import read_ticks
    t = read_ticks(ticks_path)
    recs = sorted(k for k, v in t.items() if v.part == 1)
    resets = [k for k in recs if t[k].frames == 0 and t[k - 1].frames != 0]
    return resets[0] + 1, resets[1:], recs[-1]          # the init's reset (0x11aec), then one per stage


def model_records(first, changes, last):
    """Yields (record, pixels 200x320, DAC 256x3 6-bit) for every record from first + 1 to last: the whole of
    part 1's main loop from the refresh count alone. Iteration k (one per refresh) sets the palette from its counter,
    copies the frame drawn in iteration k - 1 to the screen (record k shows it), draws a new one and steps the state
    once."""
    steps, sizes = image_tables()
    table = gen_table()
    tex = gif('textdeb5.gif')[0].ravel()
    logo = gif('oxygene.gif')[0]
    fades = {n: fade_table(None, stage_palette(n)) for n in set(STAGE_PAL.values())}
    A = U = V = 0
    stage = 0
    counter = 0
    back = np.zeros((200, 320), np.uint8)
    dacv = np.zeros((256, 3), np.uint8)
    for k in range(first, last + 1):
        counter += 1                                    # the refresh interrupt
        if k in changes:
            stage += 1
            counter = 0
        dacv[0] = 0                                     # 0x10f30: entry 0 black, every frame
        if counter < 127:
            f = fades[STAGE_PAL[stage]]
            dacv = (f[(126 - counter) // 2 if stage == 9 else counter // 2] >> 2).astype(np.uint8)
        shown = back.copy()                             # 0x10450: the frame of iteration k - 1, copied before
        if k > first:                                   # record k's first displayed line
            yield k, shown, dacv.copy()
        kc, ks, off, xacc, yacc = params(A, U, V)
        draw(back, table, tex, stage, kc, ks, off, xacc, yacc)
        overlay(back, logo, stage, sizes)
        dA, dU, dV = steps[stage]
        A += dA
        U = (U + dU) & 0xffff
        V = (V - dV) & 0xffff


def check_capture(frames_path, ticks_path):
    from sheet import open_frames, indexed
    raw, n = open_frames(frames_path)
    first, changes, last = schedule(ticks_path)
    print('main loop from record %d, stage changes at %s, last record %d' % (first, changes, last))
    bad_px = bad_dac = total = 0
    for k, px, dv in model_records(first, changes, last):
        gpx, gdac = indexed(raw, k)
        total += 1
        if (gpx != px).any():
            bad_px += 1
            if bad_px <= 5:
                print('record %d: %d pixels differ' % (k, (gpx != px).sum()))
        if (gdac != dv).any():
            bad_dac += 1
            if bad_dac <= 5:
                print('record %d: %d DAC entries differ' % (k, (gdac != dv).any(1).sum()))
    print('records %d..%d: pixels exact in %d of %d, DAC exact in %d of %d' % (
        first + 1, last, total - bad_px, total, total - bad_dac, total))


def check_params():
    st = load_state(os.path.join(RUNS, 'p1hooks', 'state1.txt'))
    bad = 0
    for s in st:
        kc, ks, off, xacc, yacc = params(s['A'], s['U'], s['V'])
        if (kc, ks, off, xacc, yacc) != (s['kc'], s['ks'], s['off'], s['xacc'], s['yacc']):
            bad += 1
    print('draw parameters from (A, U, V): %d of %d differ' % (bad, len(st)))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'tables'
    if cmd == 'tables':
        check_tables()
    elif cmd == 'frames':
        check_params()
        check_frames(int(sys.argv[2]) if len(sys.argv) > 2 else None)
    elif cmd == 'capture':
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
        base = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..',
                                                                  '..', 'full')
        check_capture(base + '.frames', base + '.ticks')
