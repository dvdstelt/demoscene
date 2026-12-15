"""Upscales Contrast's textures, maps and ball sprites 4x and writes art/tex_NAME.jpg or .png (see art/README.md).

    python tools/upscale_art.py MODEL.pth [NAME ..]      (all of TEXTURES below when no name is given)
    python tools/upscale_art.py --sheet OUT.jpg [NAME ..]  (the originals next to their upscales, a crop of each)

These pictures are not drawn as they are: the parts wrap them round the twirl and the 3D objects, read them as
height, light and order maps, look them up through shade tables and stamp them as sprites. A redraw would move their
pixels; an upscaler keeps every pixel where it is (output pixel 4x + k comes from the input around pixel x), so the
remake can still read the original's indices and tables and add only the upscale's detail. Each picture is decoded in
the colours the demo shows it with, padded with its own wrapped (tiling textures), mirrored (maps that do not tile) or
repeated edges (sprites), upscaled and cropped back. Colour pictures are written as JPEG (quality 95, no chroma
subsampling); level maps as 16-bit grey PNG, 65535 * level / 255 in the file's own units.

The model is Real-ESRGAN's realesr-general-x4v3 (BSD-3-Clause, https://github.com/xinntao/Real-ESRGAN):
https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth
(sha256 8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292). It runs on the CPU in about a second per
256 x 256 texture. Needs PyTorch, spandrel, numpy and PIL, for example in a virtual environment in the toolbox:
python3 -m venv --system-site-packages VENV; VENV/bin/pip install torch torchvision --index-url
https://download.pytorch.org/whl/cpu; VENV/bin/pip install spandrel. The original files must be in contrast/original.
"""
import argparse
import io
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 're'))
import files  # noqa: E402

ART = os.path.join(HERE, '..', 'art')
PAD = 16
SPRITES, SPRITE_BYTES, TILE = 8, 2048, 32   # bobz.bin (notes-2d.md 5.5; src/scenes/bobs.cpp)

# name: the CONTRAST.BIN file, how it is decoded (colour: its indices through `pal`, a GIF's own palette or a .bin
# palette, with entry 0 black if black0; level: its grey or index levels, 0..levels; sprites: bobz.bin through
# `pal`), and the padding (wrap: it tiles; reflect: it does not)
TEXTURES = {}
# part 1 (notes-intro.md 3): the twirl's texture through each stage's palette, entry 0 black (twirl.cpp)
for p in ['textdeb5.gif', 'textdeb.bin', 'textdeb2.bin', 'textdeb3.bin', 'textdeb4.bin', 'textdeb6.bin',
          'textdeb7.bin']:
    name = 'textdeb5' if p == 'textdeb5.gif' else 'textdeb5_' + p[:-4]
    TEXTURES[name] = dict(file='textdeb5.gif', kind='colour', pal=p, black0=True, pad='wrap')
# part 2 (notes-intro.md 4): the water in its own 8-bit colours (the remake takes the height and the detail from
# them), the light cone's levels 0..63
TEXTURES['bump2'] = dict(file='bump2.gif', kind='colour', pal='bump2.gif', eight=True, pad='wrap')
TEXTURES['bumpecla'] = dict(file='bumpecla.gif', kind='level', levels=63, pad='wrap')
# the 3D parts (notes-scenes.md 9): the materials' textures in their own palettes (the part's), wrapping at 256
for n in ['scene2', 'scene3', 'sc14b', 'ref01', 'ref02', 'ref03', 'ref05', 'decor', 'centre', 'fond', 'torti',
          'centref', 'meduse', 'reflec']:
    TEXTURES[n] = dict(file=n + '.gif', kind='colour', pal=n + '.gif', pad='wrap')
# parts 4 and 6 (notes-2d.md 2, 3): the dissolves' order maps
for n in ['fond3', 'fond7', 'rip3']:
    TEXTURES[n] = dict(file=n + '.gif', kind='level', levels=255, pad='reflect')
# part 6 (notes-2d.md 5.5): the ball sprites through boite21's palette, one 32 x 32 tile each, stacked
TEXTURES['bobz'] = dict(file='bobz.bin', kind='sprites', pal='boite21.gif', pad='edge')

_bin = None


def archive_file(name):
    global _bin
    if _bin is None:
        _bin = {n: (o, s) for n, o, s in files.entries(open(files.BIN, 'rb').read())}
        _bin['_data'] = open(files.BIN, 'rb').read()
    o, s = _bin[name]
    return _bin['_data'][o:o + s]


def palette(name, eight=False):
    """(256, 3) in 0..1: as the DAC shows it (8-bit >> 2, / 63), or the 8-bit values / 255"""
    if name.endswith('.gif'):
        p = np.zeros(768)
        q = Image.open(io.BytesIO(archive_file(name))).getpalette()[:768]
        p[:len(q)] = q
    else:
        p = np.frombuffer(archive_file(name), np.uint8)[:768].astype(np.float64)
    p = p.reshape(256, 3)
    return (p / 255.0 if eight else np.floor(p / 4) / 63.0).astype(np.float32)


def indices(name):
    im = Image.open(io.BytesIO(archive_file(name)))
    return np.array(im)


def sprites(data):
    """bobz.bin's sprites as (indices (rows, w), the sprite's own pixels mask), extended past the ball's edge with the
    nearest pixel's index as bobs.cpp does"""
    out = []
    for s in range(SPRITES):
        f = data[s * SPRITE_BYTES:(s + 1) * SPRITE_BYTES]
        rows = f[2]
        runs, p, w = [], 4, 0
        for _ in range(rows):
            cnt, x0 = f[p], f[p + 1] // 2
            words = [f[p + 2 + 2 * j] | f[p + 3 + 2 * j] << 8 for j in range(cnt)]
            p += 2 + 2 * cnt
            runs.append((x0, words))
            w = max(w, x0 + cnt)
        if w == 0:
            out.append(None)
            continue
        idx = np.zeros((rows, w), np.uint8)
        own = np.zeros((rows, w), bool)
        for y, (x0, words) in enumerate(runs):
            for j, word in enumerate(words):
                idx[y, x0 + j] = word & 0xff
                own[y, x0 + j] = True
        ys, xs = np.nonzero(own)
        for y in range(rows):
            for x in range(w):
                if not own[y, x]:
                    d = (xs - x) ** 2 + (ys - y) ** 2
                    k = int(np.argmin(d))   # the first of the nearest, in row order, as bobs.cpp picks
                    idx[y, x] = idx[ys[k], xs[k]]
        out.append(idx)
    return out


def upscale(model, scale, img, pad):
    import torch
    x = np.pad(img, ((PAD, PAD), (PAD, PAD), (0, 0)), mode=pad)
    t = torch.from_numpy(np.ascontiguousarray(x.transpose(2, 0, 1)))[None]
    with torch.inference_mode():
        y = model(t)[0].clamp(0, 1).numpy().transpose(1, 2, 0)
    return y[PAD * scale:-PAD * scale, PAD * scale:-PAD * scale]


def decode(t):
    """the picture to upscale, (h, w, 3) in 0..1"""
    if t['kind'] == 'level':
        g = np.clip(indices(t['file']).astype(np.float32) / t['levels'], 0, 1)
        return np.repeat(g[..., None], 3, axis=2)
    pal = palette(t['pal'], t.get('eight', False))
    if t.get('black0'):
        pal[0] = 0
    return pal[indices(t['file'])]


def make(model, scale, name):
    t = TEXTURES[name]
    if t['kind'] == 'sprites':
        pal = palette(t['pal'])
        atlas = np.zeros((TILE * SPRITES * scale, TILE * scale, 3), np.float32)
        for s, idx in enumerate(sprites(archive_file(t['file']))):
            if idx is None:
                continue
            y = upscale(model, scale, pal[idx], t['pad'])
            atlas[s * TILE * scale:s * TILE * scale + y.shape[0], :y.shape[1]] = y
        return atlas, None
    src = decode(t)
    y = upscale(model, scale, src, t['pad'])
    if y.shape[:2] != (src.shape[0] * scale, src.shape[1] * scale):
        sys.exit('%s: the upscale is %dx%d' % (name, y.shape[1], y.shape[0]))
    return y, src


def save(name, y, art):
    t = TEXTURES[name]
    if t['kind'] == 'level':
        level = y.mean(axis=2) * t['levels']   # the file's own units
        img = Image.fromarray(np.round(np.clip(level / 255.0, 0, 1) * 65535).astype(np.uint16))
        path = os.path.join(art, 'tex_%s.png' % name)
        img.save(path, optimize=True)
    else:
        img = Image.fromarray(np.round(y * 255).astype(np.uint8), 'RGB')
        path = os.path.join(art, 'tex_%s.jpg' % name)
        img.save(path, quality=95, subsampling=0, optimize=True)
    print('%s: %dx%d -> %s (%.0f kB)' % (name, img.size[0], img.size[1], os.path.relpath(path),
                                         os.path.getsize(path) / 1000), flush=True)


def sheet(out, names, art):
    """for each picture, a 128 x 128 crop of the original (nearest, 4x) next to the same crop of its upscale"""
    tiles = []
    for name in names:
        t = TEXTURES[name]
        if t['kind'] == 'sprites':
            continue
        src = decode(t)
        path = os.path.join(art, 'tex_%s.%s' % (name, 'png' if t['kind'] == 'level' else 'jpg'))
        up = np.array(Image.open(path)).astype(np.float32)
        if t['kind'] == 'level':
            up = np.repeat((up / 65535.0 * 255.0 / t['levels'])[..., None], 3, axis=2)
        else:
            up = up / 255.0
        h, w = src.shape[:2]
        y0, x0 = h // 2 - 32, w // 2 - 32
        a = np.repeat(np.repeat(src[y0:y0 + 64, x0:x0 + 64], 4, 0), 4, 1)
        b = up[4 * y0:4 * y0 + 256, 4 * x0:4 * x0 + 256]
        tiles.append(np.concatenate([a, np.ones((256, 4, 3)), b], axis=1))
    img = np.concatenate([np.concatenate([tl, np.ones((4, tl.shape[1], 3))], 0) for tl in tiles], 0)
    Image.fromarray(np.round(np.clip(img, 0, 1) * 255).astype(np.uint8)).save(out, quality=90)
    print('wrote', out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('model', nargs='?')
    ap.add_argument('names', nargs='*')
    ap.add_argument('--art', default=ART)
    ap.add_argument('--sheet', metavar='OUT.jpg')
    a = ap.parse_args()
    if a.sheet:
        names = ([a.model] if a.model else []) + a.names
        sheet(a.sheet, names or list(TEXTURES), a.art)
        return
    if not a.model:
        sys.exit('give the model file')
    from spandrel import ModelLoader
    desc = ModelLoader().load_from_file(a.model).eval()
    for name in a.names or TEXTURES:
        y, _ = make(desc.model, desc.scale, name)
        save(name, y, a.art)


if __name__ == '__main__':
    main()
