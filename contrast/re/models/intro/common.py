"""Shared helpers for the intro scope's models: the trigonometric tables, the archive's files, palettes and fades.

The two 4096-entry tables built by 0x107ac (read from a snapshot, cached in dump/sincos.npy):
  C[a] = [0x3ae0c + 4a] = trunc(32768 cos(2 pi a / 4096))
  S[a] = [0x40e0c + 4a] = trunc(32768 sin(2 pi a / 4096))
(checked: both equal the truncated formula exactly; 0x3ae0c holds the cosine, 0x40e0c the sine).
"""
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.normpath(os.path.join(HERE, '..', '..'))
FILES = os.path.join(RE, 'unpacked', 'files')
DUMP = os.path.join(HERE, 'dump')
RUNS = os.path.join(HERE, 'runs')


def trig():
    """(C, S) as int64 arrays, computed with the formula (equal to the snapshot's tables)."""
    a = np.arange(4096)
    c = np.trunc(np.cos(2 * np.pi * a / 4096) * 32768).astype(np.int64)
    s = np.trunc(np.sin(2 * np.pi * a / 4096) * 32768).astype(np.int64)
    p = os.path.join(DUMP, 'sincos.npy')
    if os.path.exists(p):
        t = np.load(p).astype(np.int64)
        assert (t[0] == c).all() and (t[1] == s).all()
    return c, s


def gif(name):
    """(pixels (h, w) uint8, palette (256, 3) uint8 8-bit) of an archive GIF"""
    im = Image.open(os.path.join(FILES, name))
    pal = np.zeros((256, 3), np.uint8)
    p = np.array(im.getpalette()[:768], np.uint8).reshape(-1, 3)
    pal[:len(p)] = p
    return np.array(im), pal


def binpal(name):
    """a 768-byte .bin palette (8 bits per component)"""
    return np.fromfile(os.path.join(FILES, name), np.uint8).reshape(256, 3)


def fade_table(frm, to):
    """0x10f64(from, to, out): 64 palettes (64, 256, 3) uint8, 8-bit components.
    cur = from << 8 (0 if from is NULL), step = (to - from) * 4 (to = 0 if NULL); out[k] = cur >> 8, cur += step.
    So out[k] = floor(from + k (to - from) / 64): k = 0 is `from`, k = 63 is 63/64 of the way."""
    f = np.zeros((256, 3), np.int64) if frm is None else frm.astype(np.int64)
    t = np.zeros((256, 3), np.int64) if to is None else to.astype(np.int64)
    k = np.arange(64)[:, None, None]
    return ((f * 256 + k * (t - f) * 4) >> 8).astype(np.uint8)


def dac(pal8):
    """0x10ee0: the DAC gets each 8-bit component >> 2 (6 bits)"""
    return (np.asarray(pal8) >> 2).astype(np.uint8)
