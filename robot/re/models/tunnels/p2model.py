"""Model of part 2 (0x5e143, the twisting tunnel with captions), compared with the capture record by record.

usage: python3 p2model.py [--from K] [--to K] [--png DIR] [--pos runs/p2run.lp | --pos ticks]

From snaps/part_5e143.snap: the set-up (0x5e143..0x5e234), then per callback n (0x5eaa9) the state recurrences and
per drawn frame (main loop 0x5e239..0x5ea9e) palette, tables, the four planes, the caption and the flip. The music
position each callback sees comes from a logpoint run of run_robot.py (runs/p2run.lp, lines '5eaa9 ...') or, with
--pos ticks, from full.ticks (the position at the end of the callback's refresh).
Record k shows frame n = k - 4170 (the state after n callbacks); its DAC holds frame n + 1's palette, because the
main loop writes the palette right after the retrace, a refresh before the frame is shown.
"""
import argparse
import os

import numpy as np

from common import Snap, Capture, Printer, cos_table, page_image, read_ticks, cstring, HERE, RE

K0 = 4170          # record that shows frame 0
VARS = {k: 0x5bd9c + 4 * i for i, k in enumerate(
    'bright str white fade ac b0 b4 b8 bc c0 c4 c8 cc d0 d4 d8 dc e0 e4 e8 ec f0 f4 f8 fc'.split())}


class Part2:
    def __init__(self, snap):
        self.snap = snap
        s = snap
        self.v = {k: s.s32(a) for k, a in VARS.items()}
        self.rot = s.u8(0x5db18)             # dh of the draw
        self.dl = s.u8(0x5db16)              # dl of the draw (0, never written)
        self.last = s.u16(0x5ce14)           # last row that changed the caption
        # set-up: the base palette 0x5ce16 (64 entries used), mirrored 127..0 to 128..255 (unused)
        pal = s.b(0x5ce16, 768).copy().reshape(256, 3)
        pal[128:] = pal[127::-1]
        self.base = pal.astype(np.int64)
        # cosine table 0x5be04: 1024 dwords, c0 = 2^24, c1 = 2^24 - 316, then T = ((c >> 16) * 76) >> 8
        c = cos_table(s.s32(0x5be04), s.s32(0x5be08), 1024)
        self.T = np.array([((x >> 16) * 0x4c) >> 8 for x in c], np.int64)
        # the tunnel table [0xbbc4]: 4 planes x 16000 words (byte 0 depth, byte 1 angle); the set-up halves byte 0
        tb = s.lin(s.u32(0xbbc4), 0x1f400).reshape(4, 16000, 2)
        self.d = (tb[:, :, 0] >> 1).astype(np.int64)
        self.a = tb[:, :, 1].astype(np.int64)
        self.P = s.b(0x5da16, 256).astype(np.uint8)          # triangle 0..63, 63..0, 0..63, 63..0
        self.events = s.b(0x5db1a, 64)
        self.strings = s.b(0x5dbda, 0x400)
        self.printer = Printer(s)
        self.planes = s.planes.copy()
        self.pages = [s.u32(0xbbb0), s.u32(0xbbb4), s.u32(0xbbb8)]
        self.T_ = lambda i: self.T[i & 0x3ff]

    # ---- the retrace callback 0x5eaa9 ------------------------------------------------------------------------------
    def callback(self, order, row):
        v, T = self.v, self.T
        m = 0x3ff
        v['b0'] = (v['b0'] - 1) & m
        v['b8'] = (v['b8'] + 3) & m
        v['c0'] = (v['c0'] + 2) & m
        v['ac'] = (v['ac'] + (T[v['b0']] >> 5) + 1) & m
        v['b4'] = (v['b4'] + (T[v['b8']] >> 5) - 2) & m
        v['bc'] = (v['bc'] + (T[v['c0']] >> 5) + 3) & m
        v['d4'] = (v['d4'] + 7) & m
        v['d8'] = (v['d8'] - 13) & m
        self.rot = (self.rot - 1) & 0xff
        v['c4'] = (v['c4'] - 1) & m
        v['c8'] = (v['c8'] + 2) & m
        v['cc'] = (v['cc'] - 2) & m
        v['d0'] = (v['d0'] + 1) & m
        v['e8'] = (v['e8'] + 3) & m
        v['f0'] = (v['f0'] - 1) & m
        v['ec'] = (v['ec'] + 4) & m
        v['f4'] = (v['f4'] - 2) & m
        v['fc'] = (v['fc'] + 2) & m
        v['f8'] = (v['f8'] - 1) & m
        if v['bright'] > 0x100:
            v['bright'] -= 4
        if order > 0x12 and row != self.last and self.events[row & 63]:
            self.last = row
            ebx = v['str']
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
            v['str'] = ebx
            if self.events[(row + 1) & 63] == 2 and order > 0x16:     # never: the table has no 2
                v['bright'] = 0x182
        if order < 0x1a:
            if v['fade'] < 0x100:
                v['fade'] += 1
                v['white'] += 1
        else:
            if v['fade'] > 0:
                v['fade'] -= 1
                v['white'] -= 1

    # ---- one drawn frame -------------------------------------------------------------------------------------------
    def palette(self):
        v, T = self.v, self.T
        out = np.zeros((256, 3), np.int64)
        gains = []
        for i1, i2 in (('e8', 'f4'), ('ec', 'f8'), ('f0', 'fc')):
            g = T[v[i1]] + T[v[i2]] + 0x2c8
            g = (g * 0x1e) >> 4
            g = (g * v['bright']) >> 8
            g = (g * v['fade']) >> 8
            gains.append(g)
        out[:64] = np.clip((self.base[:64] * np.array(gains)) >> 10, 0, 63)
        for j, k in enumerate((0x15, 0x2a, 0x3f)):
            b = (k * v['white']) >> 8
            out[64 * (j + 1):64 * (j + 2)] = (out[:64] * (0x40 - b) + 0x3f * b) >> 6
        return (out & 0xff).astype(np.uint8).tobytes()

    def tables(self):
        v, T = self.v, self.T
        i = np.arange(256)
        B0 = (T[(v['ac'] + 0x40 * i) & 0x3ff] + T[(v['b4'] + 0x20 * i) & 0x3ff] + T[(v['bc'] + 0x20 * i) & 0x3ff]) >> 4
        B1 = (T[(v['ac'] + 0x20 * i) & 0x3ff] + T[(v['b4'] + 0x10 * i) & 0x3ff] + T[(v['bc'] + 0x20 * i) & 0x3ff]) >> 4
        A = (T[(v['c4'] + 4 * i) & 0x3ff] + T[(v['c8'] - 4 * i) & 0x3ff] + T[(v['cc'] + 4 * i) & 0x3ff]
             + T[(v['d0'] - 4 * i) & 0x3ff]) >> 3
        return B0 & 0xff, B1 & 0xff, A & 0xff

    def indices(self):
        """the 4 x 16000 plane bytes of rows 20..219"""
        B0, B1, A = self.tables()
        d1 = (self.d - self.rot) & 0xff
        s = (A[self.a] + B0[(d1 + self.a) & 0xff] + B1[(d1 - self.a + self.dl) & 0xff]) & 0xff
        return self.P[s]

    def draw(self):
        page = self.pages[0]
        self.planes[:, page + 0x640:page + 0x640 + 16000] = self.indices()
        self.planes[:, page + 0x44c0:page + 0x44c0 + 1600] = 0                      # rows 220..239
        s = cstring(self.snap, 0x5dbda + self.v['str'])     # the printer starts at [0xae8] + 1 = 0x5dbda + [0x5bda0]
        buf = self.printer.layout(s)
        Printer.blit(self.planes, buf, page + 0x3e80)                               # rows 200..219
        shown = page
        self.pages = [self.pages[2], self.pages[0], self.pages[1]]                  # 0xbbb0 <- 0xbbb8 <- 0xbbb4 <- 0xbbb0
        return shown

    def caption(self):
        return cstring(self.snap, 0x5dbda + self.v['str'])


def load_frames(path):
    """from a logpoint run: per drawn frame a dict: start (record, line) of the frame (0x5e239), callbacks before it
    (n), before the planes read dh (n_dh, 0x5e5c2), before the caption is printed (n_cap, 0x5e9cb), page"""
    out = []
    n = 0
    for line in open(path):
        f = line.split()
        if f[0] == '5eaa9':
            n += 1
        elif f[0] == '5e239':
            page = int.from_bytes(bytes.fromhex(f[9]), "little")
            out.append(dict(rec=int(f[1]), line=float(f[3]), n=n, n_dh=n, n_cap=n, page=page))
        elif f[0] == '5e5c2' and out:
            out[-1]['n_dh'] = n
        elif f[0] == '5e9cb' and out:
            out[-1]['n_cap'] = n
    return out


def load_positions(arg, k_first, n_max):
    """music position (order [0x3d986], row word [0x3d983]) that callback n (1-based) sees"""
    pos = {}
    if arg == 'ticks':
        t = read_ticks()
        for n in range(1, n_max + 1):
            _, order, row, _ = t[K0 - 1 + n]
            pos[n] = (order, row)
        return pos
    n = 0
    for line in open(arg):
        f = line.split()
        if f[0] != '5eaa9':
            continue
        n += 1
        row = int(f[4][2:4] + f[4][0:2], 16)
        order = int(f[5], 16)
        pos[n] = (order, row)
    return pos


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--from', dest='k1', type=int, default=K0)
    ap.add_argument('--to', dest='k2', type=int, default=5932)
    ap.add_argument('--log', default=os.path.join(HERE, 'runs', 'p2.lp'), help='logpoint run (frames drawn)')
    ap.add_argument('--pos', default=None, help='music positions: the logpoint run (default) or "ticks"')
    ap.add_argument('--simple', action='store_true', help='ignore callbacks that come while a frame is drawn')
    ap.add_argument('--png', default=None)
    ap.add_argument('--frames', default=os.path.join(RE, 'full.frames'))
    a = ap.parse_args()
    snap = Snap(os.path.join(RE, 'snaps', 'part_5e143.snap'))
    cap = Capture(a.frames)
    ticks = read_ticks()
    m = Part2(snap)
    drawn = [fr for fr in load_frames(a.log) if fr['rec'] <= a.k2]
    pos = load_positions(a.pos or a.log, K0, max(fr['n_cap'] for fr in drawn) + 1)
    imgs, pals = [], []
    n = 0
    prev_caption = None
    captions = []
    for fr in drawn:
        while n < fr['n']:
            n += 1
            m.callback(*pos[n])
        assert m.pages[0] == fr['page'], (fr, m.pages)
        pals.append(m.palette())
        B0, B1, A = m.tables()
        if not a.simple:
            while n < fr['n_dh']:                      # dh is copied to 0x5db17 once, before plane 0
                n += 1
                m.callback(*pos[n])
        d1 = (m.d - m.rot) & 0xff
        idx = m.P[(A[m.a] + B0[(d1 + m.a) & 0xff] + B1[(d1 - m.a + m.dl) & 0xff]) & 0xff]
        if not a.simple:
            while n < fr['n_cap']:                     # the printer reads [0x5bda0] after the planes
                n += 1
                m.callback(*pos[n])
        page = fr['page']
        m.planes[:, page + 0x640:page + 0x640 + 16000] = idx
        m.planes[:, page + 0x44c0:page + 0x44c0 + 1600] = 0
        cs = m.caption()
        Printer.blit(m.planes, m.printer.layout(cs), page + 0x3e80)
        m.pages = [m.pages[2], m.pages[0], m.pages[1]]
        imgs.append(page_image(m.planes, page))
        if cs != prev_caption:
            captions.append((fr['n_cap'], fr['rec'] + 1, cs.decode('latin1')))
            prev_caption = cs
    for c in captions:
        print('callback %d (about record %d): caption %r' % c)
    skipped = sum(1 for x, y in zip(drawn[1:], drawn) if x['n'] != y['n'] + 1)
    late = sum(1 for fr in drawn if fr['n_cap'] != fr['n'])
    print('drawn frames: %d, refreshes without a new frame: %d, frames with a callback while drawn: %d'
          % (len(drawn), skipped, late))
    nbad_pic = nbad_dac = total = 0
    for k in range(a.k1, a.k2 + 1):
        start = ticks[k][3]
        # the frame shown: the latest one drawn into the latched page that started before this refresh's retrace
        cand = [i for i, fr in enumerate(drawn) if (fr['rec'], fr['line']) < (k, 490.0) and fr['page'] == start]
        i = cand[-1]
        j = [i2 for i2, fr in enumerate(drawn) if fr['rec'] <= k][-1]
        rec, dac = cap.record(k)
        total += 1
        diff = int((imgs[i] != rec).sum())
        if diff:
            nbad_pic += 1
            if nbad_pic <= 10:
                ys, xs = np.nonzero(imgs[i] != rec)
                print('record %d (frame n=%d): %d pixels differ (rows %d..%d)' % (k, drawn[i]['n'], diff, ys.min(),
                                                                                 ys.max()))
        if dac != pals[j]:
            nbad_dac += 1
            if nbad_dac <= 10:
                print('record %d: DAC differs (palette of frame n=%d)' % (k, drawn[j]['n']))
        if a.png and (k % 100 == 0):
            from PIL import Image
            os.makedirs(a.png, exist_ok=True)
            p = np.frombuffer(dac, np.uint8).reshape(256, 3).astype(np.uint16) * 255 // 63
            Image.fromarray(np.hstack([p[imgs[i]], p[rec]]).astype(np.uint8)).save(os.path.join(a.png, 'p2_%d.png' % k))
    print('records %d..%d: %d pictures, %d differ; %d DACs differ' % (a.k1, a.k2, total, nbad_pic, nbad_dac))


if __name__ == '__main__':
    main()
