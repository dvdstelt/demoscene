"""Shared pieces of the fx2d models: textures, the 8x8 grid mapper 0x417db4, the shade tables 0x417bd4 / 0x4179e0,
the combiners 0x417fb2 (one layer) and 0x4181ef (two layers added), float32 arithmetic with the program's FPU
control word (0x1c7f: 24-bit precision, round toward zero), the capture reader.

Run from anywhere inside the toolbox; it finds hyper/re by itself.
"""
import io
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
RE = HERE
while not os.path.exists(os.path.join(RE, 'unpacked', 'hyper_img.bin')):
    RE = os.path.dirname(RE)
sys.path.insert(0, RE)
import files  # noqa: E402
import rep    # noqa: E402
from sheet import open_frames, rgb, read_ticks  # noqa: E402,F401

M32 = 0xffffffff


def texture(name):
    """(indices 256x256 uint8, palette 256x4 uint8 in memory order B, G, R, 0) as 0x416114 stores them."""
    im = Image.open(io.BytesIO(files.read(name)))
    assert im.mode == 'P' and im.size == (256, 256), (name, im.mode, im.size)
    idx = np.array(im, dtype=np.uint8)
    p = np.array(im.getpalette()[:768] + [0] * (768 - len(im.getpalette()[:768])), dtype=np.uint8).reshape(256, 3)
    pal = np.zeros((256, 4), np.uint8)
    pal[:, 0], pal[:, 1], pal[:, 2] = p[:, 2], p[:, 1], p[:, 0]
    return idx, pal


def table_half(pal):
    """0x417bd4: 64 levels x 256 colours of 32-bit pixels, channel = palette channel * level >> 7."""
    s = np.arange(64, dtype=np.uint32)[:, None, None]
    t = (pal[None, :, :3].astype(np.uint32) * s) >> 7
    out = np.zeros((64, 256, 4), np.uint32)
    out[:, :, :3] = t
    return out[..., 0] | (out[..., 1] << 8) | (out[..., 2] << 16)


def table_full(pal):
    """0x4179e0: 128 levels. 0..63: channel * level >> 6; 64 + s: channel + ((255 - R) * s >> 6), clamped to 255
    (the added amount comes from the red channel (palette byte 2) for all three channels)."""
    s = np.arange(64, dtype=np.uint32)[:, None]
    p = pal[None, :, :3].astype(np.uint32)
    lo = (p * s[:, :, None]) >> 6
    add = ((255 - p[:, :, 2]) * s) >> 6
    hi = np.minimum(p + add[:, :, None], 255)
    t = np.concatenate([lo, hi])
    return t[..., 0] | (t[..., 1] << 8) | (t[..., 2] << 16)


def _edges(G):
    """Per block and line: the left and right edge values of the 8x8 interpolation (both edges stepped before the
    line is drawn, so line j uses (j + 1) / 8 of the way down). G: (26, 41) uint32. Returns L, R: (25, 8, 40)."""
    G = G.astype(np.int64)
    top, bot = G[:-1], G[1:]
    step = (((bot - top) & M32) ^ 0x80000000) - 0x80000000          # int32 difference
    step = step >> 3                                                 # sar 3
    j = np.arange(1, 9)[None, :, None]
    E = (top[:, None, :] + j * step[:, None, :]) & M32               # (25, 8, 41)
    return E[:, :, :-1], E[:, :, 1:]


def _span(L, R):
    """16-bit start and per-pixel step of a span: start = L >> 16 (logical), step = int32(R - L) >> 19.
    Returns the 8-bit integer part (bits 8..15) for pixels 0..7: (25, 8, 40, 8)."""
    start = L >> 16
    d = (((R - L) & M32) ^ 0x80000000) - 0x80000000
    d = d >> 19
    i = np.arange(8)
    val = (start[..., None] + i * d[..., None]) & M32
    return (val >> 8) & 0xff


def _to_screen(a):
    """(25, 8, 40, 8) block layout -> (200, 320)."""
    return a.transpose(0, 1, 2, 3).reshape(25, 8, 40, 8).transpose(0, 1, 2, 3).reshape(200, 320)


def grid_map(tex, guv):
    """0x417db4: guv (26, 41, 2) uint32 grid of (u, v), texel = top byte (8.24 fixed point, wrapping). Returns the
    320x200 index buffer."""
    Lu, Ru = _edges(guv[:, :, 0])
    Lv, Rv = _edges(guv[:, :, 1])
    u = _span(Lu, Ru)
    v = _span(Lv, Rv)
    out = tex[v.astype(np.intp), u.astype(np.intp)]
    return out.reshape(25, 8, 40, 8).reshape(200, 320)


def shade_levels(gs):
    """The level each pixel reads from a (26, 41) shade grid (8.24 fixed point): (200, 320) ints."""
    L, R = _edges(gs)
    return _span(L, R).reshape(200, 320)


def combine1(table, buf, gs):
    """0x417d0c / 0x417fb2: pixel = table[level][index] (32-bit 0x00RRGGBB)."""
    lv = shade_levels(gs)
    return table[lv, buf]


def combine2(t0, t1, buf0, buf1, gs):
    """0x417d24 / 0x4181ef: pixel = t0[level][index0] + t1[level][index1] (32-bit add, no clamping)."""
    lv = shade_levels(gs)
    return (t0[lv, buf0] + t1[lv, buf1]) & M32


def to_rgb(px):
    """0x00RRGGBB -> (h, w, 3) uint8."""
    px = px.astype(np.uint32)
    return np.stack([(px >> 16) & 0xff, (px >> 8) & 0xff, px & 0xff], -1).astype(np.uint8)


# float32 arithmetic with the x87 in 24-bit precision and round-toward-zero (control word 0x1c7f)
def f32z(x):
    """Round a float64 (array) to float32 toward zero."""
    x = np.asarray(x, np.float64)
    y = x.astype(np.float32)                                     # nearest
    over = np.abs(y.astype(np.float64)) > np.abs(x)
    y = np.where(over, np.nextafter(y, np.float32(0)), y)
    return y.astype(np.float64)


def trunc_int(x):
    """fistp with round toward zero."""
    return np.trunc(np.asarray(x, np.float64)).astype(np.int64)


def capture(k):
    raw, n = open_frames(os.path.join(RE, 'full.frames'))
    return rgb(raw, k)


def part_start(routine):
    """The record of the script entry that calls `routine` (full.script), or None."""
    for line in open(os.path.join(RE, 'full.script')):
        f = line.split()
        if line.startswith('#') or len(f) < 7:
            continue
        if int(f[6], 16) == routine:
            return int(f[0])
    return None


def compare_records(name, render, start, records, back=4):
    """Compare capture records with render(n). n is the record's counter - 1 when full.ticks has the record;
    otherwise every n from record - start - back .. record - start is tried and the best is reported."""
    ticks = read_ticks(os.path.join(RE, 'full.ticks'))
    for f in records:
        cap = capture(f)[20:220].astype(int)
        cands = [ticks[f].refresh - 1] if f in ticks else range(max(0, f - start - back), f - start + 1)
        best = None
        for n in cands:
            img = render(n)
            diff = np.abs(img.astype(int) - cap).max(-1)
            cnt = int((diff > 0).sum())
            if best is None or cnt < best[0]:
                best = (cnt, n, img, diff)
        cnt, n, img, diff = best
        print(f'record {f}: n {n}: {cnt} pixels differ (of 64000), max diff {diff.max()}')
        Image.fromarray(np.concatenate([img, cap.astype(np.uint8),
                                        (np.minimum(diff, 1) * 255).astype(np.uint8)[..., None].repeat(3, -1)], 0)
                        ).save(os.path.join(HERE, 'runs', f'{name}_{f}.png'))
