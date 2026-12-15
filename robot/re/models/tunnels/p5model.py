"""Model of part 5 (0x675a5, the tunnel lit through the radial spot map, captions fading per pattern), compared with
the capture record by record.

usage: python3 p5model.py [--from K] [--to K] [--log runs/p5.lp] [--png DIR]

From snaps/part_675a5.snap: the set-up (0x675a5..0x676b9), then per callback (0x67e4c) the state recurrences and
per drawn frame (main loop 0x676be..0x67e41) palette, tables, the four planes, the caption and the flip. Which
callbacks precede each drawn frame, the frame's caption and the music position each callback sees come from a
logpoint run of run_robot.py (runs/p5.lp: lines 67e4c callback, 676cc frame start, 67dcd caption, 67de3 flip).
"""
import argparse
import os

import numpy as np

from common import Snap, Capture, Printer, cos_table, page_image, read_ticks, cstring, HERE, RE

NAMES = ('bright white t9c ta0 ta4 ta8 tac tb0 b4 b8 bc c0 c4 c8 cc d0 d4 d8 dc '
         'e0 e4 e8 ec f0 f4 rnd').split()
VARS = {k: 0x63494 + 4 * i for i, k in enumerate(NAMES)}


class Part5:
    def __init__(self, snap):
        self.snap = s = snap
        self.v = {k: s.s32(a) for k, a in VARS.items()}
        self.rot = s.u8(0x6725e)                 # dh of the draw (byte, -2 per callback)
        self.last = s.u16(0x64518)               # last row that changed the caption
        self.str = s.u32(0x64514)                # caption offset in the list at 0x67260
        self.cnt = s.u32(0x6450c)
        pal = s.b(0x6665c, 768).copy().reshape(256, 3)
        pal[128:] = pal[127::-1]                 # set-up mirrors entries 127..0 into 128..255
        self.base = pal.astype(np.int64)
        self.dac0 = pal.tobytes()                # the set-up writes this unscaled palette to the DAC
        c = cos_table(s.s32(0x63500), s.s32(0x63504), 1024)
        self.T = np.array([((x >> 16) * 0x64) >> 8 for x in c], np.int64)      # 100 cos(2 pi n / 1023.7)
        tb = s.lin(s.u32(0xbbc4), 0x1f400).reshape(4, 16000, 2)                 # byte 0 already halved by part 2
        self.d = tb[:, :, 0].astype(np.int64)
        self.a = tb[:, :, 1].astype(np.int64)
        self.M = s.lin(s.u32(0xbbc8), 0x10000).astype(np.uint8)                # main's radial map (0x3a0e7)
        self.rowtab = s.b(0x6661c, 64).astype(np.int64)                        # caption brightness per row
        self.strings = s.b(0x67260, 0x130)
        self.printer = Printer(s)
        self.planes = s.planes.copy()
        self.pages = [0, 0x4b00, 0x9600]

    def callback(self, order, row):
        v, T, m = self.v, self.T, 0x3ff
        v['ta0'] = (v['ta0'] - 1) & m
        v['ta8'] = (v['ta8'] + 3) & m
        v['tb0'] = (v['tb0'] + 2) & m
        v['t9c'] += (T[v['ta0']] >> 5) + 1
        v['ta4'] += (T[v['ta8']] >> 5) - 2
        v['tac'] += (T[v['tb0']] >> 5) + 3
        v['white'] = int(self.rowtab[row & 63])
        if v['bright'] < 0x100:
            v['bright'] += 4
        for k in ('t9c', 'ta4', 'tac'):
            v[k] &= m
        x = (v['rnd'] + 0x60f) & 0xffffffff                                     # unused random generator
        v['rnd'] = ((x >> 1) | (x << 31)) & 0xffffffff ^ 0x2cfb
        v['c4'] = (v['c4'] + 2) & m
        v['c8'] = (v['c8'] + 1) & m
        v['cc'] = (v['cc'] - 3) & m
        v['d0'] = (v['d0'] - 2) & m
        self.rot = (self.rot - 2) & 0xff
        v['b4'] = (v['b4'] - 1) & m
        v['b8'] = (v['b8'] + 2) & m
        v['bc'] = (v['bc'] - 2) & m
        v['c0'] = (v['c0'] + 1) & m
        v['e0'] = (v['e0'] + 3) & m
        v['e8'] = (v['e8'] - 1) & m
        v['e4'] = (v['e4'] + 4) & m
        v['ec'] = (v['ec'] - 2) & m
        v['f4'] = (v['f4'] + 2) & m
        v['f0'] = (v['f0'] - 1) & m
        self.cnt += 1
        if row != self.last and (row & 0x1f) == 0:
            self.last = row
            ebx = self.str
            st = self.strings
            while True:
                al = st[ebx]
                ebx += 1
                if al == 1:
                    if st[ebx] == 2:
                        ebx = 0
                    break
                if al == 2:
                    ebx = 0
                    break
            self.str = ebx

    def palette(self):
        v, T = self.v, self.T
        g = []
        for i1, i2 in (('e0', 'ec'), ('e4', 'f0'), ('e8', 'f4')):
            x = T[v[i1]] + T[v[i2]] + 0x2c8
            x = (x * 0x15) >> 4
            x = (x * v['bright']) >> 8
            g.append(x)
        out = np.clip((self.base * np.array(g)) >> 10, 0, 63)
        for j, k in enumerate((0x15, 0x2a, 0x3f)):
            b = (k * v['white']) >> 8
            out[64 * (j + 1):64 * (j + 2)] = (out[:64] * (0x40 - b) + 0x3f * b) >> 6
        return (out & 0xff).astype(np.uint8).tobytes()

    def tables(self):
        v, T = self.v, self.T
        i = np.arange(256)
        t0 = ((T[(v['t9c'] + 8 * i) & 0x3ff] + T[(v['ta4'] + 4 * i) & 0x3ff] + T[(v['tac'] + 4 * i) & 0x3ff]) >> 1) + 0x80
        t1 = ((T[(v['t9c'] + 4 * i) & 0x3ff] + T[(v['ta4'] + 8 * i) & 0x3ff] + T[(v['tac'] + 4 * i) & 0x3ff]) >> 1) + 0x80
        dl = (T[(v['c8'] + v['d0']) & 0x3ff] >> 1) & 0xff
        return t0 & 0xff, t1 & 0xff, dl

    def indices(self, dh=None):
        t0, t1, dl = self.tables()
        dh = self.rot if dh is None else dh
        d1 = (self.d - dh) & 0xff
        u = t0[(d1 + self.a) & 0xff]
        w = t1[(d1 - self.a + dl) & 0xff]
        return self.M[((2 * u) & 0xff) * 256 + w]

    def draw(self, idx, caption_off):
        page = self.pages[0]
        self.planes[:, page + 0x640:page + 0x640 + 16000] = idx
        s = cstring(self.snap, 0x67260 + caption_off)      # printer starts at [0xae8] + 1 = 0x67260 + [0x64514]
        Printer.blit(self.planes, self.printer.layout(s), page + 0x3e80)
        self.pages = [self.pages[2], self.pages[0], self.pages[1]]
        return page


def load_log(path):
    """callback positions, and per drawn frame: (record of the frame start, callbacks before it, page, callbacks
    before the caption is printed)"""
    pos = {}
    frames = []
    n = 0
    for line in open(path):
        f = line.split()
        if f[0] == '67e4c':
            n += 1
            pos[n] = (int(f[5], 16), int(f[4][2:4] + f[4][0:2], 16))
        elif f[0] == '676cc':
            frames.append([int(f[1]), n, int.from_bytes(bytes.fromhex(f[9]), 'little'), None, float(f[3])])
        elif f[0] == '67dcd':
            frames[-1][3] = n
    return pos, frames


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--from', dest='k1', type=int, default=None)
    ap.add_argument('--to', dest='k2', type=int, default=11216)
    ap.add_argument('--log', default=os.path.join(HERE, 'runs', 'p5.lp'))
    ap.add_argument('--png', default=None)
    a = ap.parse_args()
    snap = Snap(os.path.join(RE, 'snaps', 'part_675a5.snap'))
    cap = Capture()
    ticks = read_ticks()
    m = Part5(snap)
    pos, drawn = load_log(a.log)
    drawn = [fr for fr in drawn if fr[0] <= a.k2 and fr[3] is not None]
    imgs, pals = [], []
    n = 0
    prev = None
    for r, nf, page, ncap, _ in drawn:
        while n < nf:
            n += 1
            m.callback(*pos[n])
        assert m.pages[0] == page, (r, nf, page, m.pages)
        pals.append(m.palette())
        idx = m.indices()
        # callbacks that come while the frame is drawn change only the caption (tables and dh are read first)
        while n < ncap:
            n += 1
            m.callback(*pos[n])
        shown = m.draw(idx, m.str)
        imgs.append(page_image(m.planes, shown))
        s = cstring(snap, 0x67260 + m.str)
        if s != prev:
            print('frame n=%d (record %d): caption %r' % (nf, r + 1, s.decode('latin1')))
            prev = s
    skipped = sum(1 for x, y in zip(drawn[1:], drawn) if x[1] != y[1] + 1)
    print('drawn frames: %d, refreshes without a new frame: %d' % (len(drawn), skipped))
    k1 = a.k1 if a.k1 is not None else drawn[0][0] + 1
    nbad_pic = nbad_dac = total = 0
    for k in range(k1, a.k2 + 1):
        start = ticks[k][3]
        # the frame shown: the latest one drawn into the latched page that started before this refresh's retrace
        cand = [i for i, (r, nf, page, _, line) in enumerate(drawn) if (r, line) < (k, 490.0) and page == start]
        i = cand[-1]
        js = [i2 for i2, fr in enumerate(drawn) if fr[0] <= k]
        pal = pals[js[-1]] if js else m.dac0
        rec, dac = cap.record(k)
        total += 1
        diff = int((imgs[i] != rec).sum())
        if diff:
            nbad_pic += 1
            if nbad_pic <= 10:
                ys, xs = np.nonzero(imgs[i] != rec)
                print('record %d (frame n=%d): %d pixels differ (rows %d..%d)' % (k, drawn[i][1], diff, ys.min(),
                                                                                 ys.max()))
        if dac != pal:
            nbad_dac += 1
            if nbad_dac <= 10:
                print('record %d: DAC differs' % k)
        if a.png and k % 100 == 0:
            from PIL import Image
            os.makedirs(a.png, exist_ok=True)
            p = np.frombuffer(dac, np.uint8).reshape(256, 3).astype(np.uint16) * 255 // 63
            Image.fromarray(np.hstack([p[imgs[i]], p[rec]]).astype(np.uint8)).save(os.path.join(a.png, 'p5_%d.png' % k))
    print('records %d..%d: %d pictures, %d differ; %d DACs differ' % (k1, a.k2, total, nbad_pic, nbad_dac))


if __name__ == '__main__':
    main()
