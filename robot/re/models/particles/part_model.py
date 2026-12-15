"""Model of the first part 0x5b4bc (IFS particles over the blurred logo) and its retrace callback 0x5ba32.

Everything static is read from snaps/part_5b4bc.snap (the code32 image there equals unpacked/religion.bin apart from
what main and the set-ups wrote: the shifted font, the set-up's point table 0x4000c and background [0xbbd4]).

usage: python3 part_model.py runs/run1.plog [--check FRAMES] [--first K] [--last K]
  PLOG    the state log of models/particles/run_robot.py (--plog): the callbacks with the music position they saw
  --check compare every modelled record with a .frames capture (full.frames, or the copy run's frames)
"""
import argparse
import os
import struct
import sys

import numpy as np

import snapmem as S

sys.path.insert(0, S.RE)

NPART = 0x15e0                       # 5600 particles
M32 = 0xffffffff


def w32(v):
    """wrap to signed 32 bits (numpy int64 arrays or ints)"""
    return ((v + 0x80000000) & M32) - 0x80000000


class Static:
    def __init__(self, snap='part_5b4bc'):
        m = S.Mem(snap)
        self.m = m
        self.sine = m.arr(0x39e92, 256, np.int16).astype(np.int64)        # 256 words, sin * 32767
        self.phase0 = m.arr(0x3fec8, 24, np.int32).astype(np.int64)        # 24 coefficient phases
        self.speed = m.arr(0x3ff28, 24, np.int32).astype(np.int64)         # their steps per callback
        self.k1phase0 = m.u16(0x3fea0)                                      # 0x8300 (word)
        self.angle0 = m.u32(0x3febc)                                        # 0x3e80
        self.k2mul = m.s32(0x3fec0)                                         # 7
        self.points = m.arr(0x4000c, 2 * NPART, np.int32).reshape(-1, 2).astype(np.int64)
        self.bg = m.arr(m.u32(0xbbd4), 64000).reshape(200, 320)
        self.palsrc = m.arr(0x5ac6f, 0x301)                                 # start index byte + 768 bytes
        self.font = m.arr(0x23fa, 20 * 0x6e0).reshape(20, 0x6e0)
        g = m.b(0xbb3a, 0x100)
        self.glyphs = {}
        i = 0
        while g[2 * i]:
            self.glyphs.setdefault(g[2 * i], (i, g[2 * i + 1]))
            i += 1
        self.mem_strings = {a: m.b(a, 40) for a in (0x4b22b, 0x4b234)}

    # 0x5b1dc: the sine, 16-bit phase (high byte = entry, low byte = linear interpolation)
    def sin16(self, p):
        p = np.asarray(p, np.int64) & 0xffff
        hi, lo = p >> 8, p & 0xff
        a = self.sine[hi]
        b = self.sine[(hi + 1) & 0xff]
        return (((b - a) * lo) >> 8) + a


def line_buffer(st, addr):
    """the shared printer 0x3a304 with [0xaf0] = 1 (centred), [0xaf4] = 0: the 320x20 line buffer at 0xafa"""
    s = st.mem_strings[addr]
    text = s[1:s.index(1, 1)]
    width = sum(st.glyphs[c][1] if c in st.glyphs else 8 for c in text)
    x = (0x140 - width) >> 1
    buf = np.zeros((20, 320), np.uint8)
    for c in text:
        if c not in st.glyphs:
            x += 8
            continue
        g, w = st.glyphs[c]
        buf[:, x:x + w] |= st.font[:, g * 32:g * 32 + w]
        x += w
    return buf, text


class Callback:
    """the state the callback 0x5ba32 steps (only what the drawing reads)"""

    def __init__(self, st):
        self.n = 0
        self.f = 0          # [0x3fec4] caption brightness 0..256
        self.F = 0          # [0x3fea4] fade 0..1024
        self.text = 0x4b22b  # [0xae8]
        self.vol = 0        # [0x3d99c] master volume

    def step(self, order, row):
        """one callback; order = [0x3d986] (the player's copy of the order, 1 in order 0), row = [0x3d983]"""
        self.n += 1
        if self.n % 8 == 0 and self.vol != 0x3f:
            self.vol += 1
        if order < 0x12 and self.F < 0x400:
            self.F += 2
        if order >= 0x12 and self.F > 0:
            self.F -= 4
        if 0xb <= order < 0xd and self.f < 0x100:
            self.f += 1
        if 0xd <= order < 0xf and self.f > 0:
            self.f -= 2
        if order == 0xf:
            self.text = 0x4b234
        if 0xf <= order < 0x11 and self.f < 0x100:
            self.f += 1
        if order >= 0x11 and self.f > 0:
            self.f -= 2


def palette(st, f, F):
    """0x5b570..0x5b659: three blends of the first 0xc0 bytes towards 63, then the DAC scaled by F / 1024"""
    mem = st.palsrc.astype(np.int64).copy()
    base = mem[:0xc0].copy()
    for k in (1, 2, 3):
        b = (0x15 * k * f) >> 8
        mem[0xc0 * k:0xc0 * (k + 1)] = (base * (0x40 - b) + 0x3f * b) >> 6
    return ((mem[1:0x301] * F) >> 10).astype(np.uint8)          # DAC index mem[0] = 0, then 768 bytes


def ifs_coefficients(st, n):
    """the 24 patched immediates for callback counts n (array): S(phase) >> 7, phase advanced 254 + n steps"""
    n = np.asarray(n, np.int64)
    ph = st.phase0[None, :] + st.speed[None, :] * (0xfe + n[:, None])
    return st.sin16(ph) >> 7                                         # [frames, 24]


def map_sequence():
    """the generator [0x40008] restarted from 0 every frame: map 0..3 per particle"""
    x, seq = 0, np.zeros(NPART, np.int64)
    for i in range(NPART):
        x = (((((x + 0x9d) & M32) >> 13) | (((x + 0x9d) & M32) << 19)) & M32) ^ 0x13e4c
        d = x & 0xff
        seq[i] = 0 if d < 0x1a else 1 if d < 0xdc else 2 if d < 0xf6 else 3
    return seq


def project(st, n):
    """screen positions (X, Y) [frames, NPART] of the particles for callback counts n, and the clip mask"""
    n = np.asarray(n, np.int64)
    c = ifs_coefficients(st, n)                                       # [F, 24]
    k1 = (st.sin16((st.k1phase0 + 0x14 * n) & 0xffff) >> 7) + 0x100
    k2 = (0x202 - k1) * st.k2mul
    ang = st.angle0 + 0x13 * n
    sn = st.sin16(ang & 0xffff) >> 5
    cs = st.sin16((ang + 0x4000) & 0xffff) >> 5
    seq = map_sequence()
    Fn = len(n)
    x = np.zeros(Fn, np.int64)
    y = np.zeros(Fn, np.int64)
    X = np.zeros((Fn, NPART), np.int64)
    Y = np.zeros((Fn, NPART), np.int64)
    px, py = st.points[:, 0], st.points[:, 1]
    for i in range(NPART):
        k = 6 * seq[i]
        a, b, cc, d, e, f = (c[:, k + j] for j in range(6))
        nx = w32(w32(w32(a * x) + w32(b * y)) >> 8)
        ny = w32(w32(w32(cc * x) + w32(d * y)) >> 8)
        x = w32(nx + e)
        y = w32(ny + f)
        X[:, i] = x
        Y[:, i] = y
    x0 = w32(w32(X * k2[:, None]) >> 5)
    y0 = w32(w32(Y * k2[:, None]) >> 6)
    x0 = w32(w32(x0 + w32(px[None, :] * k1[:, None])) >> 9)
    y0 = w32(w32(y0 + w32(py[None, :] * k1[:, None])) >> 9)
    sx = w32(w32(x0 * cs[:, None]) - w32(sn[:, None] * y0)) >> 10
    sy = w32(w32(w32(y0 * cs[:, None]) + w32(sn[:, None] * x0)) * 3) >> 12
    sx = sx + 0xa0
    sy = sy + 0x64
    ok = (sy >= 0) & (sy <= 0xc4) & (sx >= 0) & (sx <= 0x13c)
    return sx, sy, ok, dict(k1=k1, k2=k2, sin=sn, cos=cs, raw_x=X, raw_y=Y)


BLOB = np.array([[0x07, 0x1f, 0x1f, 0x07],
                 [0x1f, 0x3f, 0x3f, 0x1f],
                 [0x1f, 0x3f, 0x3f, 0x1f],
                 [0x07, 0x1f, 0x1f, 0x07]], np.uint8)


def draw(st, sx, sy, ok):
    """the frame buffer [0xbbcc]: background copy, then the 4x4 blob ORed at every visible particle"""
    pos = np.zeros((203, 323), bool)
    pos[sy[ok], sx[ok]] = True
    blob = np.zeros((203, 323), np.uint8)
    for dy in range(4):
        for dx in range(4):
            sh = np.zeros_like(pos)
            sh[dy:, dx:] = pos[:203 - dy, :323 - dx]
            blob = np.where(sh, np.maximum(blob, BLOB[dy, dx]), blob)   # OR of 0x07 / 0x1f / 0x3f = max
    return st.bg | blob[:200, :320]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('plog')
    ap.add_argument('--check', help='.frames to compare with')
    ap.add_argument('--first', type=int, default=0)
    ap.add_argument('--last', type=int, default=10 ** 9)
    ap.add_argument('--chunk', type=int, default=256)
    ap.add_argument('--dump', default='', help='write modelled records k (comma list) as PNG')
    a = ap.parse_args()
    st = Static()
    # the log: callbacks (with the music position they saw) and drawn frames (palette time)
    cbs, draws = [], []
    for line in open(a.plog):
        if line.startswith('#'):
            continue
        f = line.split()
        kind, frame, n = f[0], int(f[1]), int(f[3])
        if kind == 'cb':
            cbs.append((frame, int(f[4]), int(f[5]), int(f[6]), int(f[7]), int(f[8], 16)))
        elif kind in ('pal', 'k1', 'ifs', 'copy', 'end'):
            draws.append((kind, frame, n, float(f[2]), int(f[6]), int(f[7]), int(f[8], 16)))
    # 1. the callback recurrence against the logged values (the log shows the state before each callback)
    cb = Callback(st)
    state_after = [(0, 0, 0x4b22b)]
    bad = 0
    for i, (frame, order, row, f, F, text) in enumerate(cbs):
        if (cb.f, cb.F, cb.text) != (f, F, text):
            bad += 1
        cb.step(order, row)
        state_after.append((cb.f, cb.F, cb.text))
    print('callbacks: %d, model state differs from the log before %d of them' % (len(cbs), bad))
    # 2. drawn frames: one 'pal' entry per main-loop pass
    passes = []
    cur = None
    for d in draws:
        kind = d[0]
        if kind == 'pal':
            cur = {'pal_frame': d[1], 'n': d[2], 'pal_t': d[3], 'f': d[4], 'F': d[5], 'text': d[6]}
            passes.append(cur)
        elif cur is not None:
            cur[kind + '_frame'] = d[1]
            cur[kind + '_n'] = d[2]
            cur[kind + '_t'] = d[3]
    mixed = sum(1 for p in passes if len({p['n'], p.get('k1_n'), p.get('ifs_n'), p.get('copy_n')}) > 1)
    statebad = sum(1 for p in passes if state_after[p['n']] != (p['f'], p['F'], p['text']))
    print('main-loop passes: %d; passes that see more than one callback count: %d; state mismatch %d' % (
        len(passes), mixed, statebad))
    ns = [p['n'] for p in passes]
    print('callback counts drawn: first %d last %d, skipped: %s' % (
        ns[0], ns[-1], [k for k in range(ns[0], ns[-1]) if k not in set(ns)][:20]))
    np.save('passes.npy', np.array([(p['pal_frame'], p['n'], p.get('copy_frame', -1), p.get('end_frame', -1))
                                    for p in passes]))
    if not a.check:
        return
    from sheet import open_frames
    raw, W, H, rec, hdr, nrec = open_frames(a.check)
    frame0 = 0
    tick = os.path.splitext(a.check)[0] + '.ticks'
    for line in open(tick):
        if not line.startswith('#'):
            frame0 = int(line.split()[0])
            break

    def record(k):
        o = hdr + (k - frame0) * rec
        pal = np.frombuffer(bytes(raw[o + 8:o + 776]), np.uint8)
        idx = np.asarray(raw[o + 776:o + 776 + W * H]).reshape(H, W)[:200, :320]
        return pal, idx
    # what each record should show: pixels of the last pass whose copy ended before the record, the palette of
    # the last pass whose palette was written before it
    trail = np.zeros((200, 320), np.int64)
    lines = {}
    tot = good_px = good_pal = 0
    firstbad = []
    vram = np.zeros((200, 320), np.uint8)
    dac_now = palette(st, 0, 0)
    rec_lo = max(a.first, passes[0]['pal_frame'])
    rec_hi = min(a.last, passes[-1]['pal_frame'])
    by_end = {}
    for p in passes:
        by_end.setdefault(p.get('end_frame', p['pal_frame']), []).append(p)
    by_pal = {}
    for p in passes:
        by_pal.setdefault(p['pal_frame'], []).append(p)
    dumps = {int(x) for x in a.dump.split(',') if x}
    pi = 0
    for c0 in range(0, len(passes), a.chunk):
        chunk = passes[c0:c0 + a.chunk]
        sx, sy, ok, _ = project(st, [p['n'] for p in chunk])
        for j, p in enumerate(chunk):
            cur = draw(st, sx[j], sy[j], ok[j]).astype(np.int64)
            trail = (3 * trail + cur) >> 2
            out = trail.astype(np.uint8)
            if p['text'] not in lines:
                lines[p['text']] = line_buffer(st, p['text'])[0]
            out[180:] |= lines[p['text']]
            p['vram'] = out
            p['dac'] = palette(st, p['f'], p['F'])
        # records covered by this chunk
        last_frame = chunk[-1].get('end_frame', chunk[-1]['pal_frame'])
        for k in range(rec_lo, min(rec_hi, last_frame - 1) + 1):
            # the newest pass whose copy finished before the end of record k, the newest palette written before
            while pi < len(passes) and passes[pi].get('end_frame', 10 ** 9) <= k:
                vram = passes[pi].pop('vram')
                pi += 1
            dacs = [p for p in passes[:pi + 2] if p['pal_frame'] <= k and 'dac' in p]
            if dacs:
                dac_now = dacs[-1]['dac']
            pal, idx = record(k)
            tot += 1
            eqp = np.array_equal(idx, vram)
            eqd = np.array_equal(pal, dac_now)
            good_px += eqp
            good_pal += eqd
            if (not eqp or not eqd) and len(firstbad) < 30:
                firstbad.append((k, int(np.count_nonzero(idx != vram)), int(np.count_nonzero(pal != dac_now))))
            if k in dumps:
                from PIL import Image
                pl = (dac_now.reshape(256, 3).astype(np.uint16) * 255 + 31) // 63
                Image.fromarray(pl[vram].astype(np.uint8)).save('model_%d.png' % k)
                pl2 = (pal.reshape(256, 3).astype(np.uint16) * 255 + 31) // 63
                Image.fromarray(pl2[idx].astype(np.uint8)).save('capture_%d.png' % k)
        rec_lo = max(rec_lo, min(rec_hi, last_frame - 1) + 1)
        for p in chunk:
            p.pop('dac', None) if p['pal_frame'] < rec_lo - 2 else None
        print('records up to %d: %d compared, pixels equal %d, palette equal %d' % (rec_lo - 1, tot, good_px,
                                                                                  good_pal), flush=True)
    print('first differences (record, pixels, palette bytes):', firstbad)


if __name__ == '__main__':
    main()
