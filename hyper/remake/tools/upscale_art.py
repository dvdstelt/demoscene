"""Upscales Hyperventilation's textures and maps 4x and writes art/tex_NAME.jpg or .png (see art/README.md).

    python tools/upscale_art.py MODEL.pth [NAME ..]      (all of TEXTURES below when no name is given)
    python tools/upscale_art.py --sheet OUT.jpg [NAME ..]  (the originals next to their upscales, a crop of each)

These pictures are not drawn as they are: the 3D engine maps them on its objects (as textures and environment maps),
the flare system stamps its sprites, and the 2D effects read maps as offsets, heights or levels. A redraw would move
their pixels; an upscaler keeps every pixel where it is (output pixel 4x + k comes from the input around pixel x), so
the remake can still compute everything from the original's pixels and add only the upscale's detail. Each picture
is decoded in the colours it is stored with (a palette picture through its own palette), padded with its own wrapped
(tiling textures), mirrored (maps that do not tile) or repeated edges (sprites), upscaled and cropped back. Colour
pictures are written as JPEG (quality 95, no chroma subsampling), or as PNG with alpha when the picture has one;
level maps as 16-bit grey PNG, 65535 * level / 255.

The model is Real-ESRGAN's realesr-general-x4v3 (BSD-3-Clause, https://github.com/xinntao/Real-ESRGAN):
https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth
(sha256 8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292). It runs on the CPU in about a second per
256 x 256 texture. Needs PyTorch, spandrel, numpy and PIL, for example in a virtual environment in the toolbox:
python3 -m venv --system-site-packages VENV; VENV/bin/pip install torch torchvision --index-url
https://download.pytorch.org/whl/cpu; VENV/bin/pip install spandrel. The original files must be in hyper/original.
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

# name: the Hyper.dat file (any case), how it is decoded (colour: as stored; level: its indices or grey as levels
# 0..255) and the padding (wrap: it tiles; reflect: it does not; edge: a sprite on black)
TEXTURES = {}
# the 3D scenes' textures and environment maps (the materials of the .3DS files; notes-engine.md), wrapping
for n in ['0FLOOR', '0IKKUNA', '0REUNA', '6', 'Ball', 'Ballmid', 'Doom', 'ENVGREEN', 'ENVI2', 'ENVPLANE', 'HISSI',
          'KUVIO', 'laatta', 'LATTIA', 'MARMORI2', 'MORENV', 'MORMAP', 'MOYKYENV', 'MOYKYMAP', 'Orionmos', 'PLATE',
          'PYLVAS', 'RAKO', 'RUOHO', 'SEINA', 'SEINA2']:
    TEXTURES[n.lower()] = dict(file=n + '.png', kind='colour', pad='wrap')
# the flare system's sprites (notes-engine.md); the particle is a 16 x 16 cone, a straight ramp of about 45 levels
# per texel to a 2-texel top, which the model turns into a flat disc with steps, so it is interpolated (bicubic)
TEXTURES['glow'] = dict(file='Glow.png', kind='colour', pad='edge')
TEXTURES['particle'] = dict(file='Particle.png', kind='colour', pad='edge', method='cubic')
# the 2D parts' textures, read through their palettes at wrapping texel coordinates (notes-fx2d.md section 8);
# MEFIS.PNG is the same file as forcemap.png, so mefis uses forcemap's upscale
for n in ['forcemap', 'FORCEMAO', 'holemap0', 'holemap1', 'mulju00a', 'mulju00b']:
    TEXTURES[n.lower()] = dict(file=n + '.png', kind='colour', pad='wrap')
# the metaballs' textures and environment maps (meta1, metamap) and the field warps' textures (fil, blob), wrapping
# (notes-scenes-a.md, notes-scenes-b.md, notes-fx2d.md section 6)
for n in ['isomap', 'metamap0', 'metaenv0', 'FIL', 'blob']:
    TEXTURES[n.lower()] = dict(file=n + '.png', kind='colour', pad='wrap')
# the bump map, read as heights (blob's object and metamap's metaballs); Bump.png is the same file as MORBUMP.PNG, so
# metamap uses this upscale
TEXTURES['morbump'] = dict(file='MORBUMP.PNG', kind='level', pad='wrap')
# the lens elements' mask (a BMP named lens.png; the flare system, notes-engine.md section 11)
TEXTURES['lens'] = dict(file='lens.png', kind='colour', pad='edge')


def archive_file(name):
    return files.read(name)


def decode(t):
    """the picture to upscale, (h, w, 3) in 0..1, and its alpha (h, w) or None"""
    im = Image.open(io.BytesIO(archive_file(t['file'])))
    if t['kind'] == 'level':
        g = np.array(im if im.mode in ('P', 'L') else im.convert('L')).astype(np.float32) / 255.0
        return np.repeat(g[..., None], 3, axis=2), None
    rgba = np.array(im.convert('RGBA')).astype(np.float32) / 255.0
    alpha = rgba[..., 3] if (rgba[..., 3] < 1).any() else None
    return rgba[..., :3], alpha


def upscale(model, scale, img, pad):
    import torch
    x = np.pad(img, ((PAD, PAD), (PAD, PAD), (0, 0)), mode=pad)
    t = torch.from_numpy(np.ascontiguousarray(x.transpose(2, 0, 1)))[None]
    with torch.inference_mode():
        y = model(t)[0].clamp(0, 1).numpy().transpose(1, 2, 0)
    return y[PAD * scale:-PAD * scale, PAD * scale:-PAD * scale]


def interpolate(scale, img, pad):
    """a smooth 4x upscale (bicubic) with the same padding and pixel alignment as the model's"""
    x = np.pad(img, ((PAD, PAD), (PAD, PAD), (0, 0)), mode=pad)
    h, w = x.shape[:2]
    y = np.stack([np.array(Image.fromarray(x[..., k].astype(np.float32), 'F').resize((w * scale, h * scale),
                                                                                    Image.BICUBIC))
                  for k in range(x.shape[2])], axis=2)
    return np.clip(y, 0, 1)[PAD * scale:-PAD * scale, PAD * scale:-PAD * scale]


def path_of(name):
    t = TEXTURES[name]
    if t['kind'] == 'level':
        return os.path.join(ART, 'tex_%s.png' % name)
    _, alpha = decode(t)
    return os.path.join(ART, 'tex_%s.%s' % (name, 'png' if alpha is not None else 'jpg'))


def make(model, scale, name):
    t = TEXTURES[name]
    src, alpha = decode(t)
    if t.get('method') == 'cubic':
        y = interpolate(scale, src, t['pad'])
        a = None if alpha is None else interpolate(scale, np.repeat(alpha[..., None], 3, axis=2), t['pad']).mean(2)
        return y, a
    y = upscale(model, scale, src, t['pad'])
    if y.shape[:2] != (src.shape[0] * scale, src.shape[1] * scale):
        sys.exit('%s: the upscale is %dx%d' % (name, y.shape[1], y.shape[0]))
    a = None
    if alpha is not None:
        a = upscale(model, scale, np.repeat(alpha[..., None], 3, axis=2), t['pad']).mean(axis=2)
    return y, a


def save(name, y, a):
    t = TEXTURES[name]
    path = path_of(name)
    if t['kind'] == 'level':
        img = Image.fromarray(np.round(np.clip(y.mean(axis=2), 0, 1) * 65535).astype(np.uint16))
        img.save(path, optimize=True)
    elif a is not None:
        rgba = np.concatenate([y, a[..., None]], axis=2)
        img = Image.fromarray(np.round(np.clip(rgba, 0, 1) * 255).astype(np.uint8), 'RGBA')
        img.save(path, optimize=True)
    else:
        img = Image.fromarray(np.round(y * 255).astype(np.uint8), 'RGB')
        img.save(path, quality=95, subsampling=0, optimize=True)
    print('%s: %dx%d -> %s (%.0f kB)' % (name, img.size[0], img.size[1], os.path.relpath(path),
                                         os.path.getsize(path) / 1000), flush=True)


def sheet(out, names):
    """for each picture, a crop of the original (nearest, 4x) next to the same crop of its upscale"""
    tiles = []
    for name in names:
        t = TEXTURES[name]
        src, _ = decode(t)
        up = np.array(Image.open(path_of(name))).astype(np.float32)
        if t['kind'] == 'level':
            up = np.repeat((up / 65535.0)[..., None], 3, axis=2)
        else:
            up = up[..., :3] / 255.0
        h, w = src.shape[:2]
        c = min(64, h, w)
        y0, x0 = h // 2 - c // 2, w // 2 - c // 2
        a = np.repeat(np.repeat(src[y0:y0 + c, x0:x0 + c], 4, 0), 4, 1)
        b = up[4 * y0:4 * y0 + 4 * c, 4 * x0:4 * x0 + 4 * c]
        tile = np.concatenate([a, np.ones((4 * c, 4, 3)), b], axis=1)
        full = np.zeros((256, 516, 3))
        full[:tile.shape[0], :tile.shape[1]] = tile
        tiles.append(full)
    rows = [np.concatenate(tiles[i:i + 3] + [np.zeros((256, 516, 3))] * (3 - len(tiles[i:i + 3])), axis=1)
            for i in range(0, len(tiles), 3)]
    img = np.concatenate([np.concatenate([r, np.ones((4, r.shape[1], 3))], 0) for r in rows], 0)
    Image.fromarray(np.round(np.clip(img, 0, 1) * 255).astype(np.uint8)).save(out, quality=90)
    print('wrote', out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('model', nargs='?')
    ap.add_argument('names', nargs='*')
    ap.add_argument('--sheet')
    a = ap.parse_args()
    if a.sheet:
        names = ([a.model] if a.model else []) + a.names
        sheet(a.sheet, names or list(TEXTURES))
        return
    names = a.names or list(TEXTURES)
    for n in names:
        if n not in TEXTURES:
            sys.exit('unknown texture %s (one of %s)' % (n, ', '.join(TEXTURES)))
    import torch
    from spandrel import ModelLoader
    torch.set_num_threads(os.cpu_count() or 4)
    model = ModelLoader().load_from_file(a.model).model.eval()
    scale = 4
    os.makedirs(ART, exist_ok=True)
    for n in names:
        y, alpha = make(model, scale, n)
        save(n, y, alpha)


if __name__ == '__main__':
    main()
